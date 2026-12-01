#pragma once
// TH-AUDIO-010: Snapshot imutável da linha do tempo audível e máquina de estados
// do seek bar (Following / Dragging / Pending / Settling / Unavailable).
// Sem relógio de parede: todas as projeções usam relógio monotônico em ms e
// descontam a latência de saída exatamente uma vez.

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace tonal::playback {

enum class SeekUiState : int {
  Unavailable = 0,
  Following,
  Dragging,
  Pending,
  Settling,
};

enum class PlaybackStateKind : int {
  Stopped = 0,
  Playing,
  Paused,
  Buffering,
};

struct PlaybackTimeline {
  uint64_t sessionEpoch = 0;
  std::string trackId;
  uint64_t sequence = 0;
  int64_t durationMs = 0;              // <= 0 significa indeterminado/sem seek
  int64_t audibleMs = 0;               // posição efetivamente ouvida (latência já descontada 1x)
  int64_t sampledAtMonoMs = 0;         // relógio monotônico da amostra
  double rate = 1.0;                   // 1.0 normal
  PlaybackStateKind state = PlaybackStateKind::Stopped;
  uint64_t pendingSeekId = 0;
  uint64_t transitionId = 0;
  std::string incomingTrackId;
  int64_t incomingAudibleMs = 0;
  int64_t outputLatencyEstimateMs = 0;
  bool latencyEstimated = false;       // true em Bluetooth/rotas sem precisão acústica medida

  bool seekable() const { return durationMs > 0 && !trackId.empty(); }

  // Extrapola a posição audível entre snapshots apenas enquanto tocando,
  // com teto conservador (1,5 s) e sem ultrapassar a duração conhecida.
  int64_t projectAudibleMs(int64_t nowMonoMs) const {
    if (!seekable())
      return 0;
    int64_t base = std::clamp<int64_t>(audibleMs, 0, durationMs);
    if (state != PlaybackStateKind::Playing || nowMonoMs <= sampledAtMonoMs || rate <= 0.0)
      return base;
    const int64_t dt = std::min<int64_t>(1500, nowMonoMs - sampledAtMonoMs);
    const int64_t delta = static_cast<int64_t>(double(dt) * rate);
    return std::clamp<int64_t>(base + delta, 0, durationMs);
  }
};

struct SeekCommand {
  bool emit = false;
  uint64_t seekId = 0;
  uint64_t sessionEpoch = 0;
  std::string trackId;
  int64_t targetMs = 0;
};

class SeekController {
public:
  static constexpr int64_t kPendingTimeoutMs = 3500;
  static constexpr int64_t kSettleWindowMs = 600;
  static constexpr int64_t kAckToleranceMs = 1800;

  SeekUiState state() const { return m_state; }
  const PlaybackTimeline &timeline() const { return m_timeline; }
  uint64_t pendingSeekId() const { return m_pendingSeekId; }
  int64_t pendingTargetMs() const { return m_pendingTargetMs; }

  // Aplica snapshot autoritativo do motor. Rejeita callbacks de epoch/track antigos.
  bool applySnapshot(const PlaybackTimeline &next, int64_t nowMonoMs) {
    if (next.sessionEpoch < m_timeline.sessionEpoch)
      return false;
    const bool trackChanged =
        next.sessionEpoch != m_timeline.sessionEpoch || next.trackId != m_timeline.trackId;
    if (!trackChanged && next.sequence < m_timeline.sequence)
      return false;

    const int64_t previousDisplayed = displayedMs(nowMonoMs);
    m_timeline = next;

    if (!m_timeline.seekable()) {
      cancelPending();
      m_state = SeekUiState::Unavailable;
      return true;
    }

    if (trackChanged) {
      // Handoff para nova faixa (ou faixa B após crossfade): cancela seek antigo e adota
      // a posição realmente ouvida de B (nunca força zero artificialmente).
      cancelPending();
      m_state = SeekUiState::Following;
      return true;
    }

    if (m_state == SeekUiState::Dragging) {
      // Usuário arrastando: relógio não disputa o thumb.
      return true;
    }

    if (m_state == SeekUiState::Pending) {
      const bool ackById = next.pendingSeekId != 0 && next.pendingSeekId == m_pendingSeekId;
      const bool ackByPos = std::abs(next.audibleMs - m_pendingTargetMs) <= kAckToleranceMs;
      const bool timedOut = nowMonoMs - m_pendingAtMonoMs >= kPendingTimeoutMs;
      if (ackById || ackByPos) {
        m_state = SeekUiState::Settling;
        m_settleUntilMonoMs = nowMonoMs + kSettleWindowMs;
        m_pendingSeekId = 0;
      } else if (timedOut) {
        cancelPending();
        m_state = SeekUiState::Following;
      }
      return true;
    }

    if (m_state == SeekUiState::Settling) {
      if (nowMonoMs >= m_settleUntilMonoMs)
        m_state = SeekUiState::Following;
      return true;
    }

    // Em Following normal: ignora pequenos recuos espúrios de poll remoto (<= 1,5 s)
    // enquanto tocando, mas aceita saltos reais (seek externo/MediaSession).
    if (m_timeline.state == PlaybackStateKind::Playing && m_timeline.audibleMs < previousDisplayed &&
        previousDisplayed - m_timeline.audibleMs <= 1500 && next.pendingSeekId == 0) {
      m_timeline.audibleMs = previousDisplayed;
    }
    m_state = SeekUiState::Following;
    return true;
  }

  void beginDrag(double fraction) {
    if (!m_timeline.seekable())
      return;
    m_state = SeekUiState::Dragging;
    m_dragMs = fractionToMs(fraction);
  }

  void updateDrag(double fraction) {
    if (m_state != SeekUiState::Dragging || !m_timeline.seekable())
      return;
    m_dragMs = fractionToMs(fraction);
  }

  void cancelDrag() {
    if (m_state != SeekUiState::Dragging)
      return;
    m_state = m_timeline.seekable() ? (m_pendingSeekId != 0 ? SeekUiState::Pending : SeekUiState::Following)
                                    : SeekUiState::Unavailable;
  }

  // Confirma seek no release ou tecla acessível (latest-wins).
  SeekCommand commitDrag(double fraction, int64_t nowMonoMs) {
    SeekCommand cmd;
    if (!m_timeline.seekable()) {
      m_state = SeekUiState::Unavailable;
      return cmd;
    }
    const int64_t target = fractionToMs(fraction);
    m_pendingSeekId = ++m_nextSeekId;
    m_pendingTargetMs = target;
    m_pendingAtMonoMs = nowMonoMs;
    m_state = SeekUiState::Pending;
    cmd.emit = true;
    cmd.seekId = m_pendingSeekId;
    cmd.sessionEpoch = m_timeline.sessionEpoch;
    cmd.trackId = m_timeline.trackId;
    cmd.targetMs = target;
    return cmd;
  }

  // Seek externo confirmado (MediaSession / teclado / botão voltar ao início).
  void acceptExternalSeek(int64_t positionMs, int64_t nowMonoMs) {
    if (!m_timeline.seekable())
      return;
    cancelPending();
    m_timeline.audibleMs = std::clamp<int64_t>(positionMs, 0, m_timeline.durationMs);
    m_timeline.sampledAtMonoMs = nowMonoMs;
    m_state = SeekUiState::Settling;
    m_settleUntilMonoMs = nowMonoMs + kSettleWindowMs;
  }

  void cancelForTransportAction() {
    cancelPending();
    m_state = m_timeline.seekable() ? SeekUiState::Following : SeekUiState::Unavailable;
  }

  int64_t displayedMs(int64_t nowMonoMs) const {
    if (!m_timeline.seekable())
      return 0;
    if (m_state == SeekUiState::Dragging)
      return std::clamp<int64_t>(m_dragMs, 0, m_timeline.durationMs);
    if (m_state == SeekUiState::Pending) {
      if (nowMonoMs - m_pendingAtMonoMs < kPendingTimeoutMs)
        return std::clamp<int64_t>(m_pendingTargetMs, 0, m_timeline.durationMs);
    }
    return m_timeline.projectAudibleMs(nowMonoMs);
  }

  double displayedFraction(int64_t nowMonoMs) const {
    if (!m_timeline.seekable())
      return 0.0;
    return std::clamp(double(displayedMs(nowMonoMs)) / double(m_timeline.durationMs), 0.0, 1.0);
  }

  // Contrato dos LEDs de progresso (TH-AUDIO-010): exclusivamente governado pela fração exibida.
  static bool bulbReached(int index, int count, double fraction) {
    if (count <= 0 || index < 0 || index >= count)
      return false;
    const double bulbFraction = (double(index) + 0.5) / double(count);
    return fraction >= bulbFraction;
  }

private:
  void cancelPending() {
    m_pendingSeekId = 0;
    m_pendingTargetMs = 0;
    m_pendingAtMonoMs = 0;
    m_settleUntilMonoMs = 0;
  }

  int64_t fractionToMs(double fraction) const {
    const double clamped = std::clamp(fraction, 0.0, 1.0);
    return std::clamp<int64_t>(static_cast<int64_t>(clamped * double(m_timeline.durationMs) + 0.5), 0,
                               m_timeline.durationMs);
  }

  PlaybackTimeline m_timeline;
  SeekUiState m_state = SeekUiState::Unavailable;
  uint64_t m_nextSeekId = 0;
  uint64_t m_pendingSeekId = 0;
  int64_t m_pendingTargetMs = 0;
  int64_t m_pendingAtMonoMs = 0;
  int64_t m_settleUntilMonoMs = 0;
  int64_t m_dragMs = 0;
};

} // namespace tonal::playback
