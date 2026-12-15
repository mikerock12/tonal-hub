#pragma once
// TH-FX-001 / TH-FX-002 / TH-FX-003: Motor compartilhado Living Sound 3D.
// - Partículas em 3 planos de profundidade com campo de vento do ponteiro/toque
//   (pool fixo de 300, zero alocações por frame), aplicado a TODOS os 9 temas e
//   a TODOS os 18 cenários animados das letras (Sem animação fica estático).
// - 6 perfis de qualidade (Auto, Ultra, Alta, Equilibrada, Econômica, Estática)
//   com controlador adaptativo (frame time p95, térmica, RAM, proteção de áudio).
// - Ring buffer SPSC lock-free pós-mix + detector de onsets/batida/bandas +
//   diretor hierárquico de luzes e coreografia (com guarda anti-cintilação <= 3/s).

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace tonal::visual {

constexpr size_t kMaxParticles = 300;
constexpr size_t kMaxPointers = 4;
constexpr size_t kPcmRingSamples = 8192; // potência de 2, estéreo intercalado (4096 quadros)
constexpr size_t kAnalysisWindow = 1024;
constexpr size_t kAnalysisHop = 512;
constexpr size_t kBandBins = 24;
// Coreografia do Papai Noel (0.23.2): tempo mínimo de cada clipe, intervalo e duração do sino.
constexpr int64_t kSantaMinClipMs = 4000;
constexpr int64_t kSantaAccentGapMs = 6000;
constexpr int64_t kSantaAccentHoldMs = 1440; // um ciclo de santa_accent.webp (18 × 80 ms)

enum class QualityProfile : int {
  Auto = 0,
  Ultra,
  High,
  Balanced,
  Eco,
  Static,
};

enum class ParticleStyle : int {
  None = 0,
  Snow,       // Natal, Neve, Aurora (cristais)
  Spark,      // Tonal, Neon, Estrelas, Orbitas, Grade
  Ember,      // Solar, Halloween, Lareira, Vampiros, Bruxas
  Bubble,     // Oceano
  Bokeh,      // Grafite, Capa, Foto, Pulso, Ondas, Espectro
  Rain,       // Chuva
  Spore,      // Monstros
};

enum class DirectorState : int {
  Idle = 0,
  Listening,
  Dancing,
  Transition,
  ManualSkip,
  Finishing,
  Paused,
  Buffering,
};

enum class SantaPose : int {
  Idle = 0,
  Sway,
  DanceA,
  DanceB,
  Accent,
  Handoff,
  SkipTurn,
  Farewell,
  Paused,
  Buffering,
  // 0.23.2: novas poses sempre no fim (o Android usa os inteiros pelo JNI).
  Beer,
  Guitar,
  Sing,
  Tickle,
};

struct LivingSettings {
  QualityProfile profile = QualityProfile::Auto;
  int imageQuality = 2;             // 0=baixa, 1=média, 2=alta, 3=original
  float effectScale = 1.0f;         // 0.5..1.0
  int maxFps = 0;                   // 0=auto, 15, 30, 60
  bool decorativePaused = false;
  bool reduceMotion = false;
  bool particlesEnabled = true;
  float particleDensity = 1.0f;     // 0..1
  bool touchInteraction = true;
  bool parallaxEnabled = true;
  bool gyroEnabled = false;
  bool musicReactiveLights = true;
  float lightIntensity = 0.85f;     // 0..1
  int lightPattern = 0;             // 0=auto, 1=onda, 2=alternado, 3=pulso, 4=calmo
  bool santaEnabled = true;
  float santaScale = 0.28f;         // 0.20..0.46 (padrão 28% da capa)
  bool santaReactive = true;
  bool glowAndShadows = true;
  bool trackTransitions = true;
  bool batterySaverRespect = true;
  int visualOffsetMs = 0;           // -500..+500 ms (calibração Bluetooth)
  bool themeDecorations = true;     // luzes, guirlanda, sangue, aros e teias do tema animados
  float coverScale = 1.0f;          // 0.60..1.00 da área disponível para a capa da música
};

struct QualitySnapshot {
  QualityProfile requested = QualityProfile::Auto;
  QualityProfile effective = QualityProfile::Balanced;
  int targetFps = 30;
  int maxParticles = 100;
  float renderScale = 0.75f;
  bool allowBlur = true;
  bool allowGlow = true;
  bool running = true;
  std::string degradeReason;
};

struct Particle {
  float x = 0, y = 0, z = 0;      // normalizado 0..1 (z=0 longe .. z=1 perto)
  float vx = 0, vy = 0;           // velocidade normalizada/s
  float scale = 1.0f;
  float rotation = 0.0f;
  float vrot = 0.0f;
  float alpha = 1.0f;              // alpha exibido neste quadro (fade + cintilação + batida)
  float baseAlpha = 1.0f;          // alpha de repouso definido no nascimento
  float baseScale = 1.0f;          // escala de repouso (a batida pulsa a partir dela)
  float drift = 1.0f;              // variação individual de velocidade (0.75..1.3)
  float twinkle = 0.0f;            // fase própria de cintilação
  float life = 0.0f;
  float maxLife = 6.0f;
  uint8_t variant = 0;            // 0..3 sprite/cor
  uint8_t plane = 0;              // 0=fundo, 1=meio, 2=frente
};

struct PointerSample {
  int id = -1;
  float x = 0, y = 0;
  float vx = 0, vy = 0;
  float strength = 0;             // 1 enquanto ativo; decai suavemente em ~1s após soltar
  bool active = false;
};

struct BeatFeatures {
  uint64_t beatSeq = 0;
  float rms = 0.0f;
  float bass = 0.0f;              // 40-160 Hz (0..1 suavizado)
  float mid = 0.0f;               // 160-2000 Hz (0..1 suavizado)
  float treble = 0.0f;            // 2-8 kHz (0..1 suavizado)
  float energy = 0.0f;            // energia geral (0..1)
  float onsetStrength = 0.0f;     // força do ataque atual (0..1)
  float beatConfidence = 0.0f;    // confiança 0..1 (0 em silêncio/sem pulsação)
  float bpm = 0.0f;               // 0 quando indeterminado
  bool onsetDetected = false;
  bool strongAccent = false;
  bool reactiveActive = false;    // false = fallback honesto para modo ambiente
};

struct DirectorSnapshot {
  DirectorState state = DirectorState::Idle;
  SantaPose santaPose = SantaPose::Idle;
  std::array<float, 4> lightGroups{0.35f, 0.35f, 0.35f, 0.35f}; // 0..1 (graves, médios, alternado, brilho)
  float coverHaloPulse = 0.0f;
  float transitionProgress = 0.0f; // 0..1 durante crossfade real
  float santaOffsetX = 0.0f;       // fração da largura do Noel (-0.08..0.08)
  float santaOffsetY = 0.0f;       // fração da altura (-0.08..0.04)
  float santaTiltDeg = 0.0f;       // inclinação suave (-9..+9 deg)
  float santaBounceScale = 1.0f;   // 0.96..1.06
  float santaTempo = 1.0f;         // velocidade do clipe de dança pelo BPM (0.8..1.35; 1 sem batida)
  bool ambientFallback = true;
};

struct ThemeVisualPreset {
  ParticleStyle style = ParticleStyle::Spark;
  bool fireworks = false;
  bool readingArea = false;
  float gravity = 0.035f;         // positivo desce, negativo sobe
  float ambientWindX = 0.015f;
  float drag = 1.8f;
  float maxSpeed = 0.85f;
  float baseScale = 1.0f;
  float touchRadius = 0.16f;      // normalizado (~64..120dp)
  std::array<uint32_t, 4> paletteArgb{0xFF63D9D0, 0xFF4AA0CF, 0xFFE6F4FF, 0xFF0D80BF};
};

// Mapeia qualquer um dos 9 temas ou 19 cenários de letras para seu preset visual 3D.
ThemeVisualPreset presetForTheme(std::string_view themeId);
ThemeVisualPreset presetForLyricMode(std::string_view modeName, std::string_view fallbackThemeId = "tonal");
std::string_view qualityProfileId(QualityProfile profile);
QualityProfile qualityProfileFromId(std::string_view id);
std::string_view directorStateId(DirectorState state);
std::string_view santaPoseId(SantaPose pose);

// Fila lock-free SPSC para tap de saída PCM: áudio nunca espera, descarta se cheia.
class VisualPcmRing {
public:
  bool pushInterleaved(const float *samples, size_t floatCount) noexcept;
  size_t popInterleaved(float *out, size_t maxFloats) noexcept;
  void clear() noexcept;

private:
  std::array<float, kPcmRingSamples> m_buf{};
  std::atomic<size_t> m_head{0};
  std::atomic<size_t> m_tail{0};
};

class LivingSceneEngine {
public:
  explicit LivingSceneEngine(uint32_t seed = 0x51A7F00Du);

  void reseed(uint32_t seed);
  void setTheme(std::string_view themeId);
  void setLyricMode(std::string_view modeName, std::string_view fallbackThemeId = "tonal");
  void setSettings(const LivingSettings &settings);
  const LivingSettings &settings() const { return m_settings; }
  const ThemeVisualPreset &preset() const { return m_preset; }

  // Sinais de sistema/ambiente para controlador adaptativo (TH-FX-002).
  void reportFrameMetric(float frameTimeMs, bool dropped, int64_t nowMonoMs);
  void reportSystemConditions(int thermalLevel, bool lowMemory, bool batterySaver, int audioUnderruns,
                              int64_t lastTrackTransitionMonoMs, int64_t nowMonoMs);
  void retryRequestedProfile(int64_t nowMonoMs);
  QualitySnapshot quality() const;

  // Entrada passiva de ponteiro/toque/mouse/inclinação (coordenadas normalizadas 0..1).
  void pointerDown(int pointerId, float nx, float ny);
  void pointerMove(int pointerId, float nx, float ny, float dtSec);
  void pointerUp(int pointerId);
  void cancelPointers();
  void setTilt(float tiltX, float tiltY); // -1..1

  // Tap de áudio lock-free (pode ser chamado da thread de áudio sem lock/alocação).
  void pushAudioSamples(const float *interleavedStereo, size_t floatCount) noexcept;

  // Análise musical fora da thread de áudio (worker ou UI antes do frame).
  const BeatFeatures &analyzeAudio(int sampleRate, int64_t nowMonoMs, bool sourcePermitted);
  void resetAudioAnalysis();

  // Eventos tipados de transporte (com sessionEpoch/transitionId e dedup).
  void onPlaybackState(uint64_t sessionEpoch, bool playing, bool buffering, bool stopped, int64_t nowMonoMs);
  void onTrackChange(uint64_t sessionEpoch, bool manualSkip, int64_t nowMonoMs);
  void onNaturalEnd(uint64_t sessionEpoch, int64_t nowMonoMs);
  void onTransitionProgress(uint64_t sessionEpoch, uint64_t transitionId, bool mixing, float progress,
                            int64_t nowMonoMs);
  void onSeekConfirmed(uint64_t sessionEpoch, int64_t nowMonoMs);

  // Avança física das partículas, luzes e coreografia (dt em segundos).
  void step(float dtSec, int64_t nowMonoMs);

  // Cenas secundárias (mais de uma superfície na mesma janela) reutilizam a análise
  // feita pelo controlador principal em vez de consumir o anel PCM outra vez.
  void adoptBeat(const BeatFeatures &beat) { m_beat = beat; }
  // Superfícies secundárias seguem o perfil efetivo decidido pelo controlador
  // principal (uma única decisão adaptativa por janela).
  void mirrorQuality(QualityProfile effective, const std::string &reason) {
    m_effectiveProfile = effective;
    m_degradeReason = reason;
  }

  const std::array<Particle, kMaxParticles> &particles() const { return m_particles; }
  size_t activeParticleCount() const { return m_activeCount; }
  const BeatFeatures &beat() const { return m_beat; }
  const DirectorSnapshot &director() const { return m_director; }
  float phase() const { return m_phase; }

private:
  uint32_t nextRand();
  float rand01();
  void respawnParticle(Particle &p, bool randomY);
  void updateAdaptiveQuality(int64_t nowMonoMs);
  void updateDirector(float dtSec, int64_t nowMonoMs);
  void analyzeWindow(int sampleRate, int64_t nowMonoMs);

  uint32_t m_rng = 0x51A7F00Du;
  LivingSettings m_settings;
  ThemeVisualPreset m_preset;
  std::array<Particle, kMaxParticles> m_particles{};
  size_t m_activeCount = 0;
  std::array<PointerSample, kMaxPointers> m_pointers{};
  float m_tiltX = 0.0f, m_tiltY = 0.0f;
  float m_phase = 0.0f;
  float m_fireworkClock = 0.0f;

  // Qualidade adaptativa
  QualityProfile m_effectiveProfile = QualityProfile::Balanced;
  std::string m_degradeReason;
  std::array<float, 120> m_frameWindow{};
  size_t m_frameCursor = 0;
  size_t m_frameSamples = 0;
  int m_droppedInWindow = 0;
  int64_t m_lastEvalMonoMs = 0;
  int64_t m_stableSinceMonoMs = 0;
  int64_t m_audioQuietUntilMonoMs = 0;
  int64_t m_underrunWindowStartMs = 0;
  int m_lastUnderruns = -1;
  int m_underrunFailures = 0;
  int m_thermalLevel = 0;
  bool m_lowMemory = false;
  bool m_batterySaver = false;

  // Áudio / batida (sem alocação)
  VisualPcmRing m_ring;
  std::array<float, kAnalysisWindow> m_monoRing{};
  size_t m_monoFill = 0;
  std::array<float, kAnalysisWindow> m_hann{};
  std::array<float, kBandBins> m_prevMag{};
  std::array<float, 43> m_fluxHistory{};
  size_t m_fluxCursor = 0;
  size_t m_fluxCount = 0;
  std::array<int64_t, 32> m_onsetTimes{};
  size_t m_onsetCount = 0;
  int64_t m_lastOnsetMonoMs = -10000;
  int64_t m_lastSoundMonoMs = -10000;
  int64_t m_lastFlashMonoMs = -10000;
  int m_flashBucketCount = 0;
  int64_t m_flashBucketStartMs = 0;
  BeatFeatures m_beat;

  // Diretor visual
  uint64_t m_sessionEpoch = 0;
  uint64_t m_transitionId = 0;
  bool m_playing = false;
  bool m_buffering = false;
  bool m_stopped = true;
  bool m_mixing = false;
  float m_mixProgress = 0.0f;
  int64_t m_eventHoldUntilMs = 0;
  int64_t m_lastClipSwitchMs = 0;
  // Coreografia 0.23.2: troca só no ataque de uma batida, após ~2 compassos (mínimo 4 s).
  void updateChoreography(bool reactive, float dtSec, int64_t nowMonoMs);
  SantaPose m_choreoPose = SantaPose::Idle;
  int m_choreoStep = 0;
  uint64_t m_choreoBeatSeq = 0;
  int64_t m_lastAccentMs = -100000;
  int64_t m_accentUntilMs = 0;
  float m_energySmooth = 0.0f;
  DirectorSnapshot m_director;
};

} // namespace tonal::visual
