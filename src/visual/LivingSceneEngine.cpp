#include "LivingSceneEngine.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace tonal::visual {
namespace {

constexpr float kPi = static_cast<float>(std::numbers::pi);
// Os presets guardam a deriva/queda "de repouso"; estes fatores levam a velocidade
// terminal a algo perceptível (atravessar a cena em ~5-15 s). Antes a aceleração era
// integrada contra um arrasto alto e as partículas ficavam praticamente paradas.
constexpr float kFallScale = 2.6f;
constexpr float kWindScale = 2.2f;

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

int profileRank(QualityProfile p) {
  switch (p) {
  case QualityProfile::Static: return 0;
  case QualityProfile::Eco: return 1;
  case QualityProfile::Balanced: return 2;
  case QualityProfile::High: return 3;
  case QualityProfile::Ultra: return 4;
  default: return 3;
  }
}

QualityProfile rankToProfile(int r) {
  switch (std::clamp(r, 0, 4)) {
  case 0: return QualityProfile::Static;
  case 1: return QualityProfile::Eco;
  case 2: return QualityProfile::Balanced;
  case 3: return QualityProfile::High;
  default: return QualityProfile::Ultra;
  }
}

void profileBudgets(QualityProfile p, int &fps, int &particles, float &scale, bool &blur, bool &glow) {
  switch (p) {
  case QualityProfile::Ultra:
    fps = 60; particles = 260; scale = 1.0f; blur = true; glow = true; break;
  case QualityProfile::High:
    fps = 45; particles = 160; scale = 0.90f; blur = true; glow = true; break;
  case QualityProfile::Balanced:
    fps = 30; particles = 96; scale = 0.75f; blur = true; glow = true; break;
  case QualityProfile::Eco:
    fps = 20; particles = 36; scale = 0.55f; blur = false; glow = false; break;
  case QualityProfile::Static:
  default:
    fps = 0; particles = 0; scale = 1.0f; blur = false; glow = false; break;
  }
}

} // namespace

std::string_view qualityProfileId(QualityProfile profile) {
  switch (profile) {
  case QualityProfile::Ultra: return "ultra";
  case QualityProfile::High: return "high";
  case QualityProfile::Balanced: return "balanced";
  case QualityProfile::Eco: return "eco";
  case QualityProfile::Static: return "static";
  default: return "auto";
  }
}

QualityProfile qualityProfileFromId(std::string_view id) {
  if (id == "ultra") return QualityProfile::Ultra;
  if (id == "high" || id == "alta") return QualityProfile::High;
  if (id == "balanced" || id == "equilibrada") return QualityProfile::Balanced;
  if (id == "eco" || id == "economica") return QualityProfile::Eco;
  if (id == "static" || id == "estatica") return QualityProfile::Static;
  return QualityProfile::Auto;
}

std::string_view directorStateId(DirectorState state) {
  switch (state) {
  case DirectorState::Listening: return "listening";
  case DirectorState::Dancing: return "dancing";
  case DirectorState::Transition: return "transition";
  case DirectorState::ManualSkip: return "manual-skip";
  case DirectorState::Finishing: return "finishing";
  case DirectorState::Paused: return "paused";
  case DirectorState::Buffering: return "buffering";
  default: return "idle";
  }
}

std::string_view santaPoseId(SantaPose pose) {
  switch (pose) {
  case SantaPose::Sway: return "sway";
  case SantaPose::DanceA: return "dance-a";
  case SantaPose::DanceB: return "dance-b";
  case SantaPose::Accent: return "accent";
  case SantaPose::Handoff: return "handoff";
  case SantaPose::SkipTurn: return "skip-turn";
  case SantaPose::Farewell: return "farewell";
  case SantaPose::Paused: return "paused";
  case SantaPose::Buffering: return "buffering";
  case SantaPose::Beer: return "beer";
  case SantaPose::Guitar: return "guitar";
  case SantaPose::Sing: return "sing";
  case SantaPose::Tickle: return "tickle";
  default: return "idle";
  }
}

ThemeVisualPreset presetForTheme(std::string_view themeId) {
  ThemeVisualPreset p;
  if (themeId == "virada") {
    p.style = ParticleStyle::Ember;
    p.fireworks = true;
    p.gravity = -0.040f;
    p.ambientWindX = 0.012f;
    p.drag = 1.9f;
    p.baseScale = 0.67f;
    p.paletteArgb = {0xFFFFD37A, 0xFFFFF5D6, 0xFF70DBFF, 0xFFC2ACFF};
  } else if (themeId == "natal") {
    p.style = ParticleStyle::Snow;
    p.gravity = 0.062f;
    p.ambientWindX = 0.014f;
    p.drag = 2.0f;
    p.maxSpeed = 0.90f;
    p.baseScale = 1.15f;
    p.touchRadius = 0.18f;
    p.paletteArgb = {0xFFFFFFFF, 0xFFFFF4E2, 0xFFFFD47C, 0xFFC7E6FF};
  } else if (themeId == "aurora") {
    p.style = ParticleStyle::Snow;
    p.gravity = 0.032f;
    p.ambientWindX = 0.022f;
    p.drag = 1.9f;
    p.baseScale = 1.0f;
    p.paletteArgb = {0xFF63E6BE, 0xFF8BE9FF, 0xFF2FD6A3, 0xFFE6FFF8};
  } else if (themeId == "solar") {
    p.style = ParticleStyle::Ember;
    p.gravity = -0.042f;
    p.ambientWindX = 0.016f;
    p.drag = 1.7f;
    p.baseScale = 1.05f;
    p.paletteArgb = {0xFFFFC371, 0xFFFF8A4C, 0xFFFF5F6D, 0xFFFFF1E6};
  } else if (themeId == "neon") {
    p.style = ParticleStyle::Spark;
    p.gravity = -0.026f;
    p.ambientWindX = 0.012f;
    p.drag = 1.6f;
    p.baseScale = 1.0f;
    p.paletteArgb = {0xFFFF3CAC, 0xFF2BD2FF, 0xFFC56BFF, 0xFFF7F0FF};
  } else if (themeId == "oceano") {
    p.style = ParticleStyle::Bubble;
    p.gravity = -0.048f;
    p.ambientWindX = 0.010f;
    p.drag = 2.2f;
    p.baseScale = 1.1f;
    p.paletteArgb = {0xFF6CCAFF, 0xFF00C6FF, 0xFF3DB8FF, 0xFFEEF7FF};
  } else if (themeId == "grafite") {
    p.style = ParticleStyle::Bokeh;
    p.gravity = -0.016f;
    p.ambientWindX = 0.008f;
    p.drag = 2.3f;
    p.baseScale = 1.1f;
    p.paletteArgb = {0xFFF5C542, 0xFFF8D36E, 0xFFC0C5CC, 0xFFF4F5F7};
  } else if (themeId == "halloween") {
    p.style = ParticleStyle::Ember;
    p.gravity = -0.045f;
    p.ambientWindX = 0.018f;
    p.drag = 1.8f;
    p.baseScale = 1.1f;
    p.paletteArgb = {0xFFFF954E, 0xFFE82A3C, 0xFFFFB276, 0xFFAD70D6};
  } else {
    // tonal (padrão)
    p.style = ParticleStyle::Spark;
    p.gravity = -0.022f;
    p.ambientWindX = 0.010f;
    p.drag = 2.0f;
    p.baseScale = 1.0f;
    p.paletteArgb = {0xFF63D9D0, 0xFF4AA0CF, 0xFF0D80BF, 0xFFE6F4FF};
  }
  return p;
}

ThemeVisualPreset presetForLyricMode(std::string_view modeName, std::string_view fallbackThemeId) {
  if (modeName == "Sem animação" || modeName == "Sem animacao") {
    ThemeVisualPreset p = presetForTheme(fallbackThemeId);
    p.style = ParticleStyle::None;
    return p;
  }
  if (modeName == "Reflexos de ouro") {
    ThemeVisualPreset p = presetForTheme("virada");
    p.fireworks = false;
    p.readingArea = true;
    p.paletteArgb = {0xFFFFDE82, 0xFFFFEDB8, 0xFFFFB652, 0xFFFFFAE0};
    return p;
  }
  if (modeName == "Virada no Guaíba") {
    ThemeVisualPreset p = presetForTheme("virada");
    p.readingArea = true;
    return p;
  }
  if (modeName == "Natal" || modeName == "Neve")
    return presetForTheme("natal");
  if (modeName == "Lareira") {
    ThemeVisualPreset p = presetForTheme("solar");
    p.gravity = -0.075f;
    p.paletteArgb = {0xFFFFD47C, 0xFFFF8A4C, 0xFFE83A2E, 0xFFFFF4E2};
    return p;
  }
  if (modeName == "Aurora")
    return presetForTheme("aurora");
  if (modeName == "Chuva") {
    ThemeVisualPreset p = presetForTheme("oceano");
    p.style = ParticleStyle::Rain;
    p.gravity = 0.38f;
    p.ambientWindX = -0.06f;
    p.drag = 1.2f;
    p.maxSpeed = 1.4f;
    return p;
  }
  if (modeName == "Estrelas" || modeName == "Orbitas") {
    ThemeVisualPreset p = presetForTheme("tonal");
    p.style = ParticleStyle::Spark;
    p.gravity = 0.008f;
    p.paletteArgb = {0xFFFFFFFF, 0xFFC7E6FF, 0xFFFFE5A3, 0xFF63D9D0};
    return p;
  }
  if (modeName == "Grade")
    return presetForTheme("neon");
  if (modeName == "Halloween" || modeName == "Bruxas" || modeName == "Vampiros")
    return presetForTheme("halloween");
  if (modeName == "Monstros") {
    ThemeVisualPreset p = presetForTheme("halloween");
    p.style = ParticleStyle::Spore;
    p.gravity = -0.025f;
    p.paletteArgb = {0xFF7AE582, 0xFF4AD66D, 0xFFB5E48C, 0xFFAD70D6};
    return p;
  }
  if (modeName == "Ondas" || modeName == "Espectro" || modeName == "Pulso" ||
      modeName == "Capa" || modeName == "Foto") {
    ThemeVisualPreset p = presetForTheme(fallbackThemeId);
    p.style = ParticleStyle::Bokeh;
    p.fireworks = false;
    p.gravity = -0.015f;
    return p;
  }
  return presetForTheme(fallbackThemeId);
}

bool VisualPcmRing::pushInterleaved(const float *samples, size_t floatCount) noexcept {
  if (!samples || floatCount == 0)
    return false;
  const size_t head = m_head.load(std::memory_order_relaxed);
  const size_t tail = m_tail.load(std::memory_order_acquire);
  const size_t used = (head - tail) & (kPcmRingSamples - 1);
  const size_t freeSpace = (kPcmRingSamples - 1) - used;
  if (freeSpace < floatCount)
    return false; // fila cheia: descarta frame visual, áudio nunca espera
  for (size_t i = 0; i < floatCount; ++i)
    m_buf[(head + i) & (kPcmRingSamples - 1)] = samples[i];
  m_head.store((head + floatCount) & (kPcmRingSamples - 1), std::memory_order_release);
  return true;
}

size_t VisualPcmRing::popInterleaved(float *out, size_t maxFloats) noexcept {
  if (!out || maxFloats == 0)
    return 0;
  const size_t tail = m_tail.load(std::memory_order_relaxed);
  const size_t head = m_head.load(std::memory_order_acquire);
  const size_t avail = (head - tail) & (kPcmRingSamples - 1);
  const size_t count = std::min(avail, maxFloats);
  for (size_t i = 0; i < count; ++i)
    out[i] = m_buf[(tail + i) & (kPcmRingSamples - 1)];
  m_tail.store((tail + count) & (kPcmRingSamples - 1), std::memory_order_release);
  return count;
}

void VisualPcmRing::clear() noexcept {
  m_tail.store(m_head.load(std::memory_order_acquire), std::memory_order_release);
}

LivingSceneEngine::LivingSceneEngine(uint32_t seed) : m_rng(seed ? seed : 0x51A7F00Du) {
  for (size_t i = 0; i < kAnalysisWindow; ++i)
    m_hann[i] = 0.5f - 0.5f * std::cos(2.0f * kPi * float(i) / float(kAnalysisWindow - 1));
  m_preset = presetForTheme("tonal");
  reseed(m_rng);
}

uint32_t LivingSceneEngine::nextRand() {
  uint32_t x = m_rng;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  m_rng = x ? x : 0xA341316Cu;
  return m_rng;
}

float LivingSceneEngine::rand01() {
  return float(nextRand() & 0x00FFFFFFu) / float(0x01000000u);
}

void LivingSceneEngine::reseed(uint32_t seed) {
  m_rng = seed ? seed : 0x51A7F00Du;
  for (size_t i = 0; i < kMaxParticles; ++i) {
    m_particles[i].plane = static_cast<uint8_t>(i % 3);
    respawnParticle(m_particles[i], true);
  }
}

void LivingSceneEngine::setTheme(std::string_view themeId) {
  m_preset = presetForTheme(themeId);
}

void LivingSceneEngine::setLyricMode(std::string_view modeName, std::string_view fallbackThemeId) {
  m_preset = presetForLyricMode(modeName, fallbackThemeId);
}

void LivingSceneEngine::setSettings(const LivingSettings &settings) {
  m_settings = settings;
  m_settings.effectScale = std::clamp(m_settings.effectScale, 0.5f, 1.0f);
  m_settings.particleDensity = clamp01(m_settings.particleDensity);
  m_settings.lightIntensity = clamp01(m_settings.lightIntensity);
  m_settings.santaScale = std::clamp(m_settings.santaScale, 0.20f, 0.46f);
  m_settings.visualOffsetMs = std::clamp(m_settings.visualOffsetMs, -500, 500);
  m_settings.coverScale = std::clamp(m_settings.coverScale, 0.60f, 1.0f);
  if (m_settings.profile != QualityProfile::Auto) {
    if (profileRank(m_effectiveProfile) > profileRank(m_settings.profile))
      m_effectiveProfile = m_settings.profile;
    else if (m_degradeReason.empty())
      m_effectiveProfile = m_settings.profile;
  } else if (m_degradeReason.empty()) {
    m_effectiveProfile = QualityProfile::Balanced;
  }
}

void LivingSceneEngine::respawnParticle(Particle &p, bool randomY) {
  const uint8_t plane = p.plane;
  const float depthMin = plane == 0 ? 0.12f : plane == 1 ? 0.45f : 0.78f;
  const float depthSpan = plane == 0 ? 0.28f : plane == 1 ? 0.28f : 0.22f;
  p.z = depthMin + rand01() * depthSpan;
  p.x = rand01();
  if (randomY) {
    p.y = rand01();
  } else if (m_preset.gravity >= 0.0f) {
    p.y = -0.04f - rand01() * 0.08f;
  } else {
    p.y = 1.04f + rand01() * 0.08f;
  }
  p.drift = 0.75f + 0.55f * rand01();
  const float depthSpeed = (0.45f + 0.85f * p.z) * p.drift;
  p.vx = m_preset.ambientWindX * kWindScale * depthSpeed;
  p.vy = m_preset.gravity * kFallScale * depthSpeed;
  p.baseScale = m_preset.baseScale * (0.45f + 0.95f * p.z) * (0.8f + 0.4f * rand01());
  p.scale = p.baseScale;
  p.rotation = rand01() * 2.0f * kPi;
  p.vrot = (rand01() - 0.5f) * 1.4f;
  p.baseAlpha = (plane == 0 ? 0.55f : plane == 1 ? 0.78f : 0.95f) * (0.80f + 0.20f * rand01());
  p.alpha = p.baseAlpha;
  p.twinkle = rand01() * 2.0f * kPi;
  p.maxLife = 7.0f + rand01() * 8.0f;
  p.life = randomY ? rand01() * p.maxLife : 0.0f;
  p.variant = static_cast<uint8_t>(nextRand() & 3u);
}

void LivingSceneEngine::reportFrameMetric(float frameTimeMs, bool dropped, int64_t nowMonoMs) {
  if (!std::isfinite(frameTimeMs) || frameTimeMs < 0.0f)
    return;
  m_frameWindow[m_frameCursor] = std::min(frameTimeMs, 250.0f);
  m_frameCursor = (m_frameCursor + 1) % m_frameWindow.size();
  if (m_frameSamples < m_frameWindow.size())
    ++m_frameSamples;
  if (dropped)
    ++m_droppedInWindow;
  if (m_lastEvalMonoMs == 0) {
    m_lastEvalMonoMs = nowMonoMs;
    m_stableSinceMonoMs = nowMonoMs;
  }
  if (nowMonoMs - m_lastEvalMonoMs >= 5000)
    updateAdaptiveQuality(nowMonoMs);
}

void LivingSceneEngine::reportSystemConditions(int thermalLevel, bool lowMemory, bool batterySaver,
                                               int audioUnderruns, int64_t lastTrackTransitionMonoMs,
                                               int64_t nowMonoMs) {
  m_thermalLevel = std::clamp(thermalLevel, 0, 3);
  m_lowMemory = lowMemory;
  m_batterySaver = batterySaver;

  // Proteção herdada do ChristmasLights: ignora os 8 s após troca/início de faixa.
  constexpr int64_t kSettleMs = 8000;
  constexpr int64_t kWindowMs = 20000;
  constexpr int64_t kQuietMs = 15000;
  if (m_lastUnderruns >= 0 && audioUnderruns > m_lastUnderruns &&
      nowMonoMs - lastTrackTransitionMonoMs >= kSettleMs) {
    if (nowMonoMs - m_underrunWindowStartMs > kWindowMs) {
      m_underrunWindowStartMs = nowMonoMs;
      m_underrunFailures = 0;
    }
    m_underrunFailures += audioUnderruns - m_lastUnderruns;
    if (m_underrunFailures >= 3) {
      m_underrunFailures = 0;
      m_audioQuietUntilMonoMs = nowMonoMs + kQuietMs;
      m_effectiveProfile = QualityProfile::Static;
      m_degradeReason = "Reduzido automaticamente para proteger a reprodução de áudio.";
      m_stableSinceMonoMs = nowMonoMs;
    }
  }
  m_lastUnderruns = audioUnderruns;

  if (m_lowMemory) {
    m_effectiveProfile = QualityProfile::Static;
    m_degradeReason = "Memória disponível baixa: efeitos decorativos pausados.";
    m_stableSinceMonoMs = nowMonoMs;
  } else if (m_thermalLevel >= 3) {
    m_effectiveProfile = QualityProfile::Static;
    m_degradeReason = "Temperatura elevada: efeitos reduzidos para Estático.";
    m_stableSinceMonoMs = nowMonoMs;
  } else if (m_thermalLevel == 2 && profileRank(m_effectiveProfile) > profileRank(QualityProfile::Eco)) {
    m_effectiveProfile = QualityProfile::Eco;
    m_degradeReason = "Aquecimento moderado: perfil reduzido para Econômico.";
    m_stableSinceMonoMs = nowMonoMs;
  } else if (m_batterySaver && m_settings.batterySaverRespect &&
             profileRank(m_effectiveProfile) > profileRank(QualityProfile::Eco)) {
    m_effectiveProfile = QualityProfile::Eco;
    m_degradeReason = "Economia de bateria ativa.";
    m_stableSinceMonoMs = nowMonoMs;
  }
}

void LivingSceneEngine::updateAdaptiveQuality(int64_t nowMonoMs) {
  m_lastEvalMonoMs = nowMonoMs;
  if (m_frameSamples < 10)
    return;

  if (nowMonoMs < m_audioQuietUntilMonoMs || m_lowMemory || m_thermalLevel >= 3) {
    m_droppedInWindow = 0;
    return;
  }

  std::array<float, 120> sorted = m_frameWindow;
  std::sort(sorted.begin(), sorted.begin() + static_cast<ptrdiff_t>(m_frameSamples));
  const size_t p95Idx = std::min(m_frameSamples - 1, (m_frameSamples * 95) / 100);
  const float p95Ms = sorted[p95Idx];

  int fps = 30, parts = 96;
  float sc = 0.75f;
  bool bl = true, gl = true;
  profileBudgets(m_effectiveProfile, fps, parts, sc, bl, gl);
  const float budgetMs = fps > 0 ? 1000.0f / float(fps) : 67.0f;

  const int capRank = m_settings.profile == QualityProfile::Auto
                          ? profileRank(QualityProfile::High)
                          : profileRank(m_settings.profile);
  const int curRank = profileRank(m_effectiveProfile);

  if (p95Ms > budgetMs * 1.35f || m_droppedInWindow >= 12) {
    if (curRank > 0) {
      m_effectiveProfile = rankToProfile(curRank - 1);
      m_degradeReason = "Ajuste automático pelo tempo de quadro (p95 acima do orçamento).";
    }
    m_stableSinceMonoMs = nowMonoMs;
  } else if (p95Ms <= budgetMs * 0.85f && m_droppedInWindow <= 1 && m_thermalLevel == 0 &&
             !(m_batterySaver && m_settings.batterySaverRespect)) {
    if (nowMonoMs - m_stableSinceMonoMs >= 30000 && curRank < capRank) {
      m_effectiveProfile = rankToProfile(curRank + 1);
      m_stableSinceMonoMs = nowMonoMs;
      if (profileRank(m_effectiveProfile) >= capRank)
        m_degradeReason.clear();
    }
  }
  m_droppedInWindow = 0;
}

void LivingSceneEngine::retryRequestedProfile(int64_t nowMonoMs) {
  m_degradeReason.clear();
  m_audioQuietUntilMonoMs = 0;
  m_stableSinceMonoMs = nowMonoMs;
  m_droppedInWindow = 0;
  if (m_settings.profile == QualityProfile::Auto)
    m_effectiveProfile = QualityProfile::Balanced;
  else
    m_effectiveProfile = m_settings.profile;
}

QualitySnapshot LivingSceneEngine::quality() const {
  QualitySnapshot q;
  q.requested = m_settings.profile;
  q.effective = m_effectiveProfile;
  q.degradeReason = m_degradeReason;
  if (m_settings.decorativePaused || m_settings.reduceMotion || m_preset.style == ParticleStyle::None) {
    q.effective = QualityProfile::Static;
    q.targetFps = 0;
    q.maxParticles = 0;
    q.renderScale = 1.0f;
    q.allowBlur = false;
    q.allowGlow = m_settings.glowAndShadows;
    q.running = false;
    if (m_settings.decorativePaused)
      q.degradeReason = "Animações decorativas pausadas pelo usuário.";
    else if (m_settings.reduceMotion)
      q.degradeReason = "Modo reduzir movimento ativo.";
    return q;
  }

  profileBudgets(q.effective, q.targetFps, q.maxParticles, q.renderScale, q.allowBlur, q.allowGlow);
  if (m_settings.maxFps > 0 && q.targetFps > 0)
    q.targetFps = std::min(q.targetFps, m_settings.maxFps);
  q.renderScale = std::min(q.renderScale, m_settings.effectScale);
  q.allowGlow = q.allowGlow && m_settings.glowAndShadows;
  if (!m_settings.particlesEnabled)
    q.maxParticles = 0;
  else
    q.maxParticles = std::min<int>(int(kMaxParticles), static_cast<int>(std::lround(q.maxParticles * m_settings.particleDensity)));
  q.running = q.targetFps > 0 && q.effective != QualityProfile::Static;
  return q;
}

void LivingSceneEngine::pointerDown(int pointerId, float nx, float ny) {
  if (!m_settings.touchInteraction)
    return;
  PointerSample *slot = nullptr;
  for (auto &p : m_pointers) {
    if (p.id == pointerId) { slot = &p; break; }
    if (!p.active && p.strength <= 0.01f && !slot) slot = &p;
  }
  if (!slot)
    slot = &m_pointers[0];
  slot->id = pointerId;
  slot->x = clamp01(nx);
  slot->y = clamp01(ny);
  slot->vx = 0.0f;
  slot->vy = 0.0f;
  slot->strength = 1.0f;
  slot->active = true;
}

void LivingSceneEngine::pointerMove(int pointerId, float nx, float ny, float dtSec) {
  if (!m_settings.touchInteraction)
    return;
  const float x = clamp01(nx), y = clamp01(ny);
  const float dt = std::clamp(dtSec, 0.004f, 0.1f);
  for (auto &p : m_pointers) {
    if (p.id == pointerId && p.active) {
      const float nvx = std::clamp((x - p.x) / dt, -4.0f, 4.0f);
      const float nvy = std::clamp((y - p.y) / dt, -4.0f, 4.0f);
      p.vx = p.vx * 0.35f + nvx * 0.65f;
      p.vy = p.vy * 0.35f + nvy * 0.65f;
      p.x = x;
      p.y = y;
      p.strength = 1.0f;
      return;
    }
  }
  pointerDown(pointerId, x, y);
}

void LivingSceneEngine::pointerUp(int pointerId) {
  for (auto &p : m_pointers) {
    if (p.id == pointerId) {
      p.active = false;
      return;
    }
  }
}

void LivingSceneEngine::cancelPointers() {
  for (auto &p : m_pointers)
    p.active = false;
}

void LivingSceneEngine::setTilt(float tiltX, float tiltY) {
  if (!m_settings.gyroEnabled) {
    m_tiltX = m_tiltY = 0.0f;
    return;
  }
  m_tiltX = std::clamp(tiltX, -1.0f, 1.0f);
  m_tiltY = std::clamp(tiltY, -1.0f, 1.0f);
}

void LivingSceneEngine::pushAudioSamples(const float *interleavedStereo, size_t floatCount) noexcept {
  if (!m_settings.musicReactiveLights && !m_settings.santaReactive)
    return;
  m_ring.pushInterleaved(interleavedStereo, floatCount);
}

void LivingSceneEngine::resetAudioAnalysis() {
  m_ring.clear();
  m_monoFill = 0;
  std::fill(m_prevMag.begin(), m_prevMag.end(), 0.0f);
  m_fluxCount = 0;
  m_fluxCursor = 0;
  m_onsetCount = 0;
  m_lastOnsetMonoMs = -10000;
  m_lastSoundMonoMs = -10000;
  m_beat = {};
}

const BeatFeatures &LivingSceneEngine::analyzeAudio(int sampleRate, int64_t nowMonoMs, bool sourcePermitted) {
  m_beat.onsetDetected = false;
  m_beat.strongAccent = false;
  if (!sourcePermitted || (!m_settings.musicReactiveLights && !m_settings.santaReactive)) {
    m_beat.reactiveActive = false;
    m_beat.beatConfidence = 0.0f;
    m_beat.bpm = 0.0f;
    m_beat.onsetStrength = 0.0f;
    m_ring.clear();
    return m_beat;
  }

  sampleRate = std::clamp(sampleRate, 8000, 96000);
  std::array<float, 1024> chunk{}; // 512 stereo frames per drain step
  int windowsRun = 0;
  while (windowsRun < 4) {
    const size_t got = m_ring.popInterleaved(chunk.data(), chunk.size());
    if (got < 2)
      break;
    const size_t frames = got / 2;
    for (size_t i = 0; i < frames; ++i) {
      const float l = std::isfinite(chunk[i * 2]) ? chunk[i * 2] : 0.0f;
      const float r = std::isfinite(chunk[i * 2 + 1]) ? chunk[i * 2 + 1] : 0.0f;
      // Soma de potências com sinal dominante evita cancelamento em estéreo anticorrelacionado.
      const float mag = std::sqrt(0.5f * (l * l + r * r));
      const float sgn = (std::abs(l) >= std::abs(r) ? l : r) >= 0.0f ? 1.0f : -1.0f;
      m_monoRing[m_monoFill++] = mag * sgn;
      if (m_monoFill >= kAnalysisWindow) {
        analyzeWindow(sampleRate, nowMonoMs);
        ++windowsRun;
        // Desloca por hop (512 amostras)
        std::copy(m_monoRing.begin() + static_cast<ptrdiff_t>(kAnalysisHop), m_monoRing.end(), m_monoRing.begin());
        m_monoFill = kAnalysisWindow - kAnalysisHop;
      }
    }
  }
  return m_beat;
}

void LivingSceneEngine::analyzeWindow(int sampleRate, int64_t nowMonoMs) {
  double sumSq = 0.0;
  for (size_t i = 0; i < kAnalysisWindow; ++i)
    sumSq += double(m_monoRing[i]) * double(m_monoRing[i]);
  const float rms = static_cast<float>(std::sqrt(sumSq / double(kAnalysisWindow)));
  m_beat.rms = rms;

  // Silêncio real: sem falsos eventos nem BPM fabricado.
  // Mantém estado reativo durante pequenas pausas entre batidas (< 1,5 s).
  if (rms < 0.004f) {
    m_beat.bass *= 0.82f;
    m_beat.mid *= 0.82f;
    m_beat.treble *= 0.82f;
    m_beat.energy *= 0.82f;
    m_beat.onsetStrength *= 0.7f;
    for (float &pm : m_prevMag)
      pm *= 0.6f;
    if (nowMonoMs - m_lastSoundMonoMs > 1500) {
      m_beat.onsetStrength = 0.0f;
      m_beat.beatConfidence *= 0.85f;
      if (m_beat.beatConfidence < 0.05f) {
        m_beat.beatConfidence = 0.0f;
        m_beat.bpm = 0.0f;
      }
      m_beat.reactiveActive = false;
    }
    return;
  }
  m_lastSoundMonoMs = nowMonoMs;

  // 24 bandas log-espaçadas entre 45 Hz e 7600 Hz via Goertzel sem alocação.
  constexpr float kMinHz = 45.0f, kMaxHz = 7600.0f;
  const float effRate = float(sampleRate) * 0.5f; // subamostragem 2x
  const float maxAllowedHz = effRate * 0.46f;
  float bassSum = 0.0f, midSum = 0.0f, trebleSum = 0.0f;
  int bassN = 0, midN = 0, trebleN = 0;
  float flux = 0.0f;

  for (size_t b = 0; b < kBandBins; ++b) {
    const float frac = float(b) / float(kBandBins - 1);
    const float hz = std::min(maxAllowedHz, kMinHz * std::pow(kMaxHz / kMinHz, frac));
    const float omega = 2.0f * kPi * hz / effRate;
    const float coeff = 2.0f * std::cos(omega);
    float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f;
    // Subamostragem 2x nas bandas graves/médias para baixo custo de CPU.
    for (size_t i = 0; i < kAnalysisWindow; i += 2) {
      s0 = m_monoRing[i] * m_hann[i] + coeff * s1 - s2;
      s2 = s1;
      s1 = s0;
    }
    const float power = std::max(0.0f, s1 * s1 + s2 * s2 - coeff * s1 * s2);
    const float mag = std::sqrt(power) / float(kAnalysisWindow / 4);
    const float comp = std::log1p(12.0f * mag);
    const float diff = comp - m_prevMag[b];
    if (diff > 0.0f)
      flux += diff;
    m_prevMag[b] = comp;

    const float bandNorm = clamp01(comp / 1.8f);
    if (hz <= 160.0f) { bassSum += bandNorm; ++bassN; }
    else if (hz <= 2000.0f) { midSum += bandNorm; ++midN; }
    else { trebleSum += bandNorm; ++trebleN; }
  }

  const float rawBass = bassN ? bassSum / float(bassN) : 0.0f;
  const float rawMid = midN ? midSum / float(midN) : 0.0f;
  const float rawTreble = trebleN ? trebleSum / float(trebleN) : 0.0f;
  const float rawEnergy = clamp01(0.45f * rawBass + 0.35f * rawMid + 0.20f * rawTreble);

  // Envelopes ataque rápido / release suave (TH-FX-003).
  auto smoothEnv = [](float cur, float target) {
    const float alpha = target > cur ? 0.38f : 0.14f;
    return cur + alpha * (target - cur);
  };
  m_beat.bass = smoothEnv(m_beat.bass, rawBass);
  m_beat.mid = smoothEnv(m_beat.mid, rawMid);
  m_beat.treble = smoothEnv(m_beat.treble, rawTreble);
  m_beat.energy = smoothEnv(m_beat.energy, rawEnergy);
  m_beat.reactiveActive = true;

  // Histórico de fluxo espectral → mediana + k * MAD.
  m_fluxHistory[m_fluxCursor] = flux;
  m_fluxCursor = (m_fluxCursor + 1) % m_fluxHistory.size();
  if (m_fluxCount < m_fluxHistory.size())
    ++m_fluxCount;

  std::array<float, 43> tmp = m_fluxHistory;
  std::sort(tmp.begin(), tmp.begin() + static_cast<ptrdiff_t>(m_fluxCount));
  const float median = tmp[m_fluxCount / 2];
  std::array<float, 43> dev{};
  for (size_t i = 0; i < m_fluxCount; ++i)
    dev[i] = std::abs(m_fluxHistory[i] - median);
  std::sort(dev.begin(), dev.begin() + static_cast<ptrdiff_t>(m_fluxCount));
  const float mad = std::max(0.05f, dev[m_fluxCount / 2]);
  const float threshold = median + 2.1f * mad + 0.12f;

  constexpr int64_t kRefractoryMs = 150;
  if (m_fluxCount >= 6 && flux > threshold && nowMonoMs - m_lastOnsetMonoMs >= kRefractoryMs) {
    const float strength = clamp01((flux - threshold) / std::max(0.35f, threshold));
    m_lastOnsetMonoMs = nowMonoMs;
    m_beat.onsetDetected = true;
    m_beat.onsetStrength = std::max(0.25f, strength);
    ++m_beat.beatSeq;

    // Guarda timestamps de onsets recentes para estimar BPM e confiança.
    if (m_onsetCount < m_onsetTimes.size()) {
      m_onsetTimes[m_onsetCount++] = nowMonoMs;
    } else {
      std::copy(m_onsetTimes.begin() + 1, m_onsetTimes.end(), m_onsetTimes.begin());
      m_onsetTimes.back() = nowMonoMs;
    }

    // Guarda anti-cintilação: no máximo 3 acentos fortes por segundo.
    if (nowMonoMs - m_flashBucketStartMs >= 1000) {
      m_flashBucketStartMs = nowMonoMs;
      m_flashBucketCount = 0;
    }
    if (strength >= 0.65f && m_flashBucketCount < 3 && nowMonoMs - m_lastFlashMonoMs >= 330) {
      m_beat.strongAccent = true;
      m_lastFlashMonoMs = nowMonoMs;
      ++m_flashBucketCount;
    }

    // Estima BPM pelos intervalos inter-onset estáveis (60..190 BPM).
    if (m_onsetCount >= 4) {
      std::array<float, 31> intervals{};
      size_t nInt = 0;
      for (size_t i = 1; i < m_onsetCount; ++i) {
        const float dt = float(m_onsetTimes[i] - m_onsetTimes[i - 1]);
        if (dt >= 250.0f && dt <= 1250.0f)
          intervals[nInt++] = dt;
      }
      if (nInt >= 3) {
        std::sort(intervals.begin(), intervals.begin() + static_cast<ptrdiff_t>(nInt));
        const float medIoi = intervals[nInt / 2];
        int consistent = 0;
        for (size_t i = 0; i < nInt; ++i)
          if (std::abs(intervals[i] - medIoi) <= medIoi * 0.14f)
            ++consistent;
        const float ratio = float(consistent) / float(nInt);
        if (ratio >= 0.55f) {
          float bpm = 60000.0f / medIoi;
          while (bpm < 60.0f) bpm *= 2.0f;
          while (bpm > 190.0f) bpm *= 0.5f;
          m_beat.bpm = bpm;
          m_beat.beatConfidence = clamp01(ratio);
        } else {
          m_beat.beatConfidence *= 0.8f;
          if (m_beat.beatConfidence < 0.25f)
            m_beat.bpm = 0.0f;
        }
      }
    }
  } else {
    m_beat.onsetStrength *= 0.85f;
    if (nowMonoMs - m_lastOnsetMonoMs > 2500) {
      m_beat.beatConfidence *= 0.90f;
      if (m_beat.beatConfidence < 0.10f)
        m_beat.bpm = 0.0f;
    }
  }
}

void LivingSceneEngine::onPlaybackState(uint64_t sessionEpoch, bool playing, bool buffering, bool stopped,
                                        int64_t nowMonoMs) {
  if (sessionEpoch < m_sessionEpoch)
    return;
  m_sessionEpoch = sessionEpoch;
  m_playing = playing;
  m_buffering = buffering;
  m_stopped = stopped;
  if (stopped) {
    m_mixing = false;
    m_mixProgress = 0.0f;
    resetAudioAnalysis();
    m_director.state = DirectorState::Idle;
    m_director.santaPose = SantaPose::Idle;
    m_eventHoldUntilMs = nowMonoMs;
  } else if (buffering) {
    m_director.state = DirectorState::Buffering;
    m_director.santaPose = SantaPose::Buffering;
  } else if (!playing) {
    m_director.state = DirectorState::Paused;
    m_director.santaPose = SantaPose::Paused;
  }
}

void LivingSceneEngine::onTrackChange(uint64_t sessionEpoch, bool manualSkip, int64_t nowMonoMs) {
  if (sessionEpoch < m_sessionEpoch)
    return;
  m_sessionEpoch = sessionEpoch;
  m_mixing = false;
  m_mixProgress = 0.0f;
  resetAudioAnalysis();
  if (manualSkip) {
    m_director.state = DirectorState::ManualSkip;
    m_director.santaPose = SantaPose::SkipTurn;
    m_eventHoldUntilMs = nowMonoMs + 700;
  } else {
    m_director.state = DirectorState::Listening;
    m_director.santaPose = SantaPose::Handoff;
    m_eventHoldUntilMs = nowMonoMs + 900;
  }
}

void LivingSceneEngine::onNaturalEnd(uint64_t sessionEpoch, int64_t nowMonoMs) {
  if (sessionEpoch < m_sessionEpoch || m_mixing)
    return;
  m_sessionEpoch = sessionEpoch;
  m_director.state = DirectorState::Finishing;
  m_director.santaPose = SantaPose::Farewell;
  m_eventHoldUntilMs = nowMonoMs + 1100;
}

void LivingSceneEngine::onTransitionProgress(uint64_t sessionEpoch, uint64_t transitionId, bool mixing,
                                             float progress, int64_t nowMonoMs) {
  if (sessionEpoch < m_sessionEpoch)
    return;
  m_sessionEpoch = sessionEpoch;
  m_transitionId = transitionId;
  m_mixing = mixing;
  m_mixProgress = clamp01(progress);
  if (mixing) {
    m_director.state = DirectorState::Transition;
    m_director.santaPose = SantaPose::Handoff;
    m_director.transitionProgress = m_mixProgress;
    m_eventHoldUntilMs = nowMonoMs + 250;
  }
}

void LivingSceneEngine::onSeekConfirmed(uint64_t sessionEpoch, int64_t nowMonoMs) {
  if (sessionEpoch < m_sessionEpoch)
    return;
  m_sessionEpoch = sessionEpoch;
  resetAudioAnalysis();
  m_mixing = false;
  m_mixProgress = 0.0f;
  if (m_playing) {
    m_director.state = DirectorState::Listening;
    m_director.santaPose = SantaPose::Sway;
  }
  m_eventHoldUntilMs = nowMonoMs + 200;
}

void LivingSceneEngine::updateDirector(float dtSec, int64_t nowMonoMs) {
  const bool reactive = m_settings.musicReactiveLights && m_beat.reactiveActive && m_playing && !m_buffering;
  m_director.ambientFallback = !reactive;
  m_director.transitionProgress = m_mixing ? m_mixProgress : 0.0f;

  // Estado hierárquico (prioridade: stop > buffering > paused > manualSkip/finishing/transition > dancing > listening).
  if (m_stopped) {
    m_director.state = DirectorState::Idle;
    m_director.santaPose = SantaPose::Idle;
  } else if (m_buffering) {
    m_director.state = DirectorState::Buffering;
    m_director.santaPose = SantaPose::Buffering;
  } else if (!m_playing) {
    m_director.state = DirectorState::Paused;
    m_director.santaPose = SantaPose::Paused;
  } else if (nowMonoMs < m_eventHoldUntilMs &&
             (m_director.state == DirectorState::ManualSkip || m_director.state == DirectorState::Finishing ||
              m_director.state == DirectorState::Transition)) {
    // Mantém evento curto confirmado até vencer o hold.
  } else if (m_mixing) {
    m_director.state = DirectorState::Transition;
    m_director.santaPose = SantaPose::Handoff;
  } else {
    // 0.23.2: dança, guitarra, canto, brinde e aceno seguem uma coreografia com histerese;
    // o estado (luzes) continua refletindo a energia do momento.
    m_director.state = reactive && (m_beat.beatConfidence >= 0.45f || m_beat.energy >= 0.30f)
                           ? DirectorState::Dancing : DirectorState::Listening;
    updateChoreography(reactive, dtSec, nowMonoMs);
  }

  // Luzes dos 4 grupos físicos (sempre respeita intensity e anti-cintilação).
  const float intensity = m_settings.lightIntensity;
  std::array<float, 4> target{};
  if (!m_playing || m_stopped) {
    for (int i = 0; i < 4; ++i)
      target[i] = 0.18f * intensity;
  } else if (reactive) {
    const float beatPulse = m_beat.onsetStrength;
    const float wave = 0.5f + 0.5f * std::sin(m_phase * 2.2f);
    const float alt = (m_beat.beatSeq & 1u) ? 1.0f : 0.35f;
    target[0] = clamp01((0.28f + 0.72f * m_beat.bass + 0.20f * beatPulse) * intensity);
    target[1] = clamp01((0.24f + 0.68f * m_beat.mid + 0.18f * alt) * intensity);
    target[2] = clamp01((0.22f + 0.55f * m_beat.energy + 0.28f * wave) * intensity);
    target[3] = clamp01((0.20f + 0.75f * m_beat.treble + (m_beat.strongAccent ? 0.35f : 0.0f)) * intensity);
  } else {
    // Fallback ambiente honesto.
    for (int i = 0; i < 4; ++i) {
      const float wave = 0.5f + 0.5f * std::sin(m_phase * (1.2f + 0.3f * float(i)) + float(i) * 1.57f);
      target[i] = clamp01((0.25f + 0.55f * wave) * intensity);
    }
  }
  const float attackRate = std::min(1.0f, dtSec / 0.07f);
  const float releaseRate = std::min(1.0f, dtSec / 0.24f);
  for (int i = 0; i < 4; ++i) {
    const float k = target[i] > m_director.lightGroups[i] ? attackRate : releaseRate;
    m_director.lightGroups[i] += k * (target[i] - m_director.lightGroups[i]);
  }
  const float haloTarget = reactive ? clamp01(0.20f + 0.65f * m_beat.bass + 0.15f * m_beat.onsetStrength)
                                    : (m_playing ? 0.25f + 0.12f * std::sin(m_phase * 1.6f) : 0.12f);
  m_director.coverHaloPulse += std::min(1.0f, dtSec * 6.0f) * (haloTarget - m_director.coverHaloPulse);

  // Transformações suaves de coreografia do Noel (blend 150-250 ms sobre o clipe).
  // 0.23.2: a fase acompanha a batida detectada: o pulo termina no ataque (hop = 0).
  const bool beatLocked = reactive && m_beat.bpm > 40.0f;
  const float beatMs = beatLocked ? 60000.0f / m_beat.bpm : 600.0f;
  float beatFrac = 0.0f;
  uint64_t beatParity = 0;
  if (beatLocked) {
    beatFrac = std::fmod(std::max(0.0f, float(nowMonoMs - m_lastOnsetMonoMs)) / beatMs, 1.0f);
    beatParity = m_beat.beatSeq & 1u;
  } else {
    const float beats = m_phase * 1000.0f / beatMs;
    beatFrac = beats - std::floor(beats);
    beatParity = uint64_t(std::floor(beats)) & 1u;
  }
  const float sweep = kPi * (float(beatParity) + beatFrac); // meio ciclo por batida, contínuo
  const float hop = std::sin(kPi * beatFrac);              // 0 no ataque de cada batida
  m_director.santaTempo = beatLocked ? std::clamp(m_beat.bpm / 110.0f, 0.8f, 1.35f) : 1.0f;
  float tx = 0.0f, ty = 0.0f, tilt = 0.0f, bounce = 1.0f;
  if (m_settings.santaEnabled && m_settings.santaReactive && m_playing && !m_settings.reduceMotion) {
    const float rateMul = m_beat.bpm > 40.0f ? std::clamp(m_beat.bpm / 110.0f, 0.85f, 1.20f) : 1.0f;
    const float t = m_phase * 3.1f * rateMul;
    switch (m_director.santaPose) {
    case SantaPose::Sway:
      tilt = 2.5f * std::sin(sweep * 0.5f);
      ty = -0.01f * hop;
      break;
    case SantaPose::DanceA:
      tx = 0.025f * std::sin(sweep);
      ty = -0.028f * hop - 0.02f * m_beat.bass;
      tilt = 5.5f * std::sin(sweep);
      bounce = 1.0f + 0.035f * m_beat.bass;
      break;
    case SantaPose::DanceB:
      tx = 0.032f * std::cos(sweep);
      ty = -0.032f * hop;
      tilt = -6.0f * std::cos(sweep);
      bounce = 1.0f + 0.04f * m_beat.mid;
      break;
    case SantaPose::Guitar:
      tx = 0.012f * std::sin(sweep);
      ty = -0.018f * hop;
      tilt = 3.0f * std::sin(sweep);
      bounce = 1.0f + 0.02f * m_beat.bass;
      break;
    case SantaPose::Sing:
      tilt = 3.5f * std::sin(sweep * 0.5f);
      ty = -0.010f * hop;
      bounce = 1.0f + 0.025f * m_beat.mid;
      break;
    case SantaPose::Beer:
      tilt = 2.0f * std::sin(t * 0.6f);
      ty = -0.008f * std::abs(std::sin(t * 0.6f));
      break;
    case SantaPose::Tickle:
      tx = 0.018f * std::sin(t * 6.0f);
      tilt = 4.0f * std::sin(t * 6.0f);
      bounce = 1.02f;
      break;
    case SantaPose::Accent:
      ty = -0.055f;
      tilt = 7.5f * std::sin(t * 2.0f);
      bounce = 1.055f;
      break;
    case SantaPose::Handoff:
      tx = 0.04f * std::sin(m_mixProgress * kPi);
      tilt = 6.0f * std::sin(m_mixProgress * 2.0f * kPi);
      bounce = 1.03f;
      break;
    case SantaPose::SkipTurn:
      tx = -0.045f;
      tilt = -8.0f;
      bounce = 0.97f;
      break;
    case SantaPose::Farewell:
      tilt = 4.5f * std::sin(t * 1.4f);
      ty = -0.015f;
      break;
    default:
      break;
    }
  }
  const float blend = std::min(1.0f, dtSec / 0.18f);
  m_director.santaOffsetX += blend * (tx - m_director.santaOffsetX);
  m_director.santaOffsetY += blend * (ty - m_director.santaOffsetY);
  m_director.santaTiltDeg += blend * (tilt - m_director.santaTiltDeg);
  m_director.santaBounceScale += blend * (bounce - m_director.santaBounceScale);
}

void LivingSceneEngine::updateChoreography(bool reactive, float dtSec, int64_t nowMonoMs) {
  // Energia suavizada (~1,5 s) decide o perfil; picos isolados não trocam o clipe.
  m_energySmooth += std::min(1.0f, dtSec / 1.5f) * (m_beat.energy - m_energySmooth);
  int profile = 0; // 0 = calmo, 1 = vocal, 2 = animado
  if (reactive) {
    if (m_energySmooth >= 0.45f || (m_beat.beatConfidence >= 0.55f && m_energySmooth >= 0.30f))
      profile = 2;
    else if (m_energySmooth >= 0.18f && m_beat.mid + m_beat.treble > 1.4f * m_beat.bass + 0.10f)
      profile = 1;
  }
  static constexpr SantaPose kSequence[3][4] = {
      {SantaPose::Sway, SantaPose::Beer, SantaPose::Sway, SantaPose::Farewell},
      {SantaPose::Sing, SantaPose::DanceB, SantaPose::Sing, SantaPose::Sway},
      {SantaPose::DanceA, SantaPose::Guitar, SantaPose::DanceB, SantaPose::Sing},
  };
  const float beatMs = reactive && m_beat.bpm > 40.0f ? 60000.0f / m_beat.bpm : 500.0f;
  const int64_t minHold = std::max<int64_t>(kSantaMinClipMs, int64_t(8.0f * beatMs));
  const bool beatEdge = m_beat.beatSeq != m_choreoBeatSeq;
  m_choreoBeatSeq = m_beat.beatSeq;
  const int64_t held = nowMonoMs - m_lastClipSwitchMs;
  const bool fresh = m_choreoPose == SantaPose::Idle;
  if (fresh || (held >= minHold && (beatEdge || !reactive || held >= minHold + 1200))) {
    SantaPose next = kSequence[profile][m_choreoStep % 4];
    if (next == m_choreoPose)
      next = kSequence[profile][++m_choreoStep % 4];
    ++m_choreoStep;
    m_choreoPose = next;
    m_lastClipSwitchMs = nowMonoMs;
  }
  // Sino raro em ataques fortes: no máximo a cada 6 s, segurado por um ciclo do clipe.
  if (reactive && profile == 2 && m_beat.strongAccent && nowMonoMs >= m_accentUntilMs &&
      nowMonoMs - m_lastAccentMs >= kSantaAccentGapMs) {
    m_lastAccentMs = nowMonoMs;
    m_accentUntilMs = nowMonoMs + kSantaAccentHoldMs;
  }
  m_director.santaPose = nowMonoMs < m_accentUntilMs ? SantaPose::Accent : m_choreoPose;
}

void LivingSceneEngine::step(float dtSec, int64_t nowMonoMs) {
  const float clampedDt = std::clamp(std::isfinite(dtSec) ? dtSec : 0.0f, 0.0f, 0.05f);
  const QualitySnapshot q = quality();
  m_activeCount = static_cast<size_t>(std::clamp<int>(q.maxParticles, 0, int(kMaxParticles)));
  if (!q.running || clampedDt <= 0.0f) {
    updateDirector(clampedDt, nowMonoMs);
    return;
  }

  m_phase += clampedDt;
  updateDirector(clampedDt, nowMonoMs);

  // Decaimento do campo de toque após soltar/cancelar (0,5-1,5s).
  for (auto &ptr : m_pointers) {
    if (!ptr.active && ptr.strength > 0.0f) {
      ptr.strength = std::max(0.0f, ptr.strength - clampedDt * 1.15f);
      ptr.vx *= std::exp(-clampedDt * 2.5f);
      ptr.vy *= std::exp(-clampedDt * 2.5f);
    }
  }

  // Reação musical: graves aceleram o fluxo, ataques dão um empurrão curto e
  // acendem as partículas. Sem sinal autorizado fica só o movimento ambiente.
  const bool reactive = m_beat.reactiveActive && m_playing && !m_buffering;
  const float bassLevel = reactive ? m_beat.bass : 0.0f;
  const float onset = reactive ? m_beat.onsetStrength : 0.0f;
  const float energy = reactive ? m_beat.energy : 0.0f;
  const float speedBoost = 1.0f + 0.55f * bassLevel + 0.9f * onset;
  // Em pausa o cenário continua vivo, mas mais calmo.
  const float calm = m_playing ? 1.0f : 0.55f;

  const bool bursts = m_preset.fireworks && m_settings.themeDecorations;
  if (bursts && m_playing && !m_buffering)
    m_fireworkClock = std::fmod(m_fireworkClock + clampedDt, 4.0f);

  // Subpassos limitados para estabilidade de integração.
  const int substeps = clampedDt > 0.025f ? 2 : 1;
  const float dt = clampedDt / float(substeps);
  // Relaxa a velocidade em direção à deriva-alvo (não cai a zero como antes).
  const float relax = 1.0f - std::exp(-m_preset.drag * dt);
  const float radius = m_preset.touchRadius;

  for (int s = 0; s < substeps; ++s) {
    for (size_t i = 0; i < m_activeCount; ++i) {
      Particle &p = m_particles[i];
      if (bursts && (i / 3) % 3 != 2) continue;
      const float depth = (0.45f + 0.85f * p.z) * p.drift;
      const float sway = 0.035f * std::sin(m_phase * 0.9f + p.twinkle * 3.0f + p.y * 5.0f);
      const float targetVx = (m_preset.ambientWindX * kWindScale + sway + m_tiltX * 0.14f) * depth * calm;
      const float targetVy = (m_preset.gravity * kFallScale + m_tiltY * 0.08f) * depth * speedBoost * calm;
      float ax = 0.0f, ay = 0.0f;

      // Campo de vento do ponteiro: a_touch = w * (k_drag*v_pointer + k_push*dir + k_swirl*perp)
      if (m_settings.touchInteraction) {
        for (const auto &ptr : m_pointers) {
          if (ptr.strength <= 0.01f)
            continue;
          const float dx = p.x - ptr.x;
          const float dy = p.y - ptr.y;
          const float distSq = dx * dx + dy * dy;
          if (distSq >= radius * radius)
            continue;
          const float dist = std::sqrt(distSq + 1e-6f);
          const float ratio = 1.0f - dist / radius;
          const float w = ratio * ratio * ptr.strength * (0.55f + 0.65f * p.z);
          const float nx = dx / dist;
          const float ny = dy / dist;
          // Perpendicular para pequenas espirais suaves.
          const float px = -ny;
          const float py = nx;
          const float ptrSpeed = std::sqrt(ptr.vx * ptr.vx + ptr.vy * ptr.vy);
          const float kDrag = 5.5f;
          const float kPush = ptrSpeed < 0.05f ? 0.9f : 1.4f; // toque parado afasta suavemente, sem explosão
          const float kSwirl = std::min(1.6f, 0.45f + ptrSpeed * 0.6f);
          ax += w * (kDrag * ptr.vx + kPush * nx + kSwirl * px);
          ay += w * (kDrag * ptr.vy + kPush * ny + kSwirl * py);
        }
      }

      p.vx += (targetVx - p.vx) * relax + ax * dt;
      p.vy += (targetVy - p.vy) * relax + ay * dt;
      const float speed = std::sqrt(p.vx * p.vx + p.vy * p.vy);
      if (speed > m_preset.maxSpeed) {
        const float k = m_preset.maxSpeed / speed;
        p.vx *= k;
        p.vy *= k;
      }

      p.x += p.vx * dt;
      p.y += p.vy * dt;
      p.rotation += p.vrot * dt * (1.0f + 2.0f * onset);
      p.life += dt;

      if (p.x < -0.08f) p.x += 1.16f;
      else if (p.x > 1.08f) p.x -= 1.16f;

      const bool outVertical = (m_preset.gravity >= 0.0f && p.y > 1.08f) ||
                               (m_preset.gravity < 0.0f && p.y < -0.08f);
      if (outVertical || p.life >= p.maxLife)
        respawnParticle(p, false);
    }
  }

  // Aparência deste quadro: nasce/morre suavemente, cintila e acende com a música.
  for (size_t i = 0; i < m_activeCount; ++i) {
    Particle &p = m_particles[i];
    // Duas explosões alternadas. Mesma reserva, relógio e orçamento do perfil.
    // Cada grupo usa os três planos. A letra preserva livre a coluna central.
    if (bursts && (i / 3) % 3 != 2) {
      const bool right = (i / 3) % 3 == 1;
      const float u = std::fmod(m_fireworkClock + (right ? 2.0f : 0.0f), 4.0f) / 3.0f;
      const float age = clamp01(u);
      const float angle = float(i) * 2.39996323f;
      const float radius = (1.0f - std::exp(-4.1f * age)) * (0.70f + p.z * 0.30f);
      const float dx = m_preset.readingArea ? 0.11f : 0.18f;
      const float dy = m_preset.readingArea ? 0.064f : 0.105f;
      p.x = (right ? 0.855f : 0.145f) + dx * radius * std::cos(angle);
      p.y = (right ? 0.18f : 0.12f) + dy * (radius * std::sin(angle) + 1.25f * age * age);
      p.variant = uint8_t((right ? 2u : 0u) + (i & 1u));
      const float flash = m_settings.musicReactiveLights ? onset * 0.18f * m_settings.lightIntensity : 0.0f;
      const float envelope = clamp01(age * 12.0f) * (1.0f - age * age);
      p.alpha = clamp01(envelope * (m_preset.readingArea ? 0.55f : 0.79f) * (1.0f + flash));
      p.scale = (0.26f + 0.42f * p.z) * (1.0f + flash);
      continue;
    }
    const float fadeIn = clamp01(p.life / 0.8f);
    const float fadeOut = clamp01((p.maxLife - p.life) / 1.2f);
    const float twinkle = 0.78f + 0.22f * std::sin(m_phase * (1.6f + 0.9f * p.drift) + p.twinkle);
    const float glow = 1.0f + 0.45f * energy + 0.6f * onset;
    p.alpha = std::clamp(p.baseAlpha * fadeIn * fadeOut * twinkle * glow, 0.0f, 1.0f);
    p.scale = p.baseScale * (1.0f + 0.30f * bassLevel + 0.25f * onset);
    if (m_preset.fireworks || m_preset.readingArea) {
      if (m_preset.readingArea)
        p.alpha *= 0.35f * clamp01((std::abs(p.x - 0.5f) - 0.31f) * 8.0f);
      else
        p.alpha *= (p.y > 0.53f ? 0.18f : 0.55f);
    }
  }
}

} // namespace tonal::visual
