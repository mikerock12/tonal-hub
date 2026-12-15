#pragma once
// Transições entre músicas da fila (Windows e Android).
//
// O mixer fica entre o PCM estéreo float32 do motor e o DSP/saída. Desde a
// 0.17.1 ele trabalha com antecedência:
//  1. Armado alguns segundos antes do fim da faixa A (mescla + pré-rolagem),
//     ele lê o restante de A de uma vez (o motor decodifica mais rápido que o
//     tempo real) e, logo depois, o começo da faixa B, até `prerollFrames`.
//  2. Enquanto isso a saída continua tocando A do próprio buffer, sem depender
//     do ritmo do motor.
//  3. A mescla começa num ponto fixo do fim de A, com B já guardada. Cada
//     bloco é renderizado à frente da saída e passa por um limitador com
//     antecipação, que só atua se a soma A+B passar de 0 dBFS.
//  4. Depois da mescla B segue do FIFO. A pré-rolagem vira um atraso
//     constante entre o motor e o som (latencyFrames), que a UI desconta.
// Desde a 0.17.3 o fim de A vem de um marcador exato do motor (boundary(),
// emitido pelo librespot ao começar cada faixa) em vez da estimativa pela
// posição, e há duas durações: `outro` (fim de A com o efeito) e `intro`
// (quanto do começo de B entra por baixo de A). A região da mescla é a maior
// das duas e termina exatamente no último quadro de A.
// Desde a 0.17.4 a mescla só começa com o começo de B realmente guardado
// (kTransitionReadyMs, ou toda a entrada se ela for menor). Sem B a tempo, A
// continua sem efeito e a região encolhe; se não sobrar o mínimo, a troca é
// normal, sem efeito, com o motivo registrado em trace(). Nunca A com efeito
// sobre silêncio no lugar de B.
// Desde a 0.17.7 a captura tem 6 s extras para a carga de B; a pré-rolagem
// continua 2,5 s e a mescla ainda exige B real, sem aumentar o atraso final.
// Buffers reservados no construtor; push/pull não alocam. Sem rede, banco ou UI.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace tonal::playback {

enum class TransitionEffect : int {
  Fade = 0,     // Fade cruzado com potência constante / adaptativa
  Echo,         // Eco pingue-pongue que se despede de A
  FilterSweep,  // Troca de graves: A fecha o filtro, B abre os graves
  VinylBrake,   // Freio do toca-discos: A desacelera até parar
  ReverbWash,   // Banho de reverb: A se dissolve no ambiente
  BeatRoll,     // Loop acelerado: A repete trechos cada vez menores
  Orbit,  // Órbita estéreo
  Reverse,  // Fita ao contrário
  Radio,  // Rádio de bolso
  Pulse,  // Pulso crescente
  Flanger,  // Jato de guitarra
  Count
};

// TH-AUDIO-011: curvas de crossfade (EqualPower preservada como padrão).
enum class TransitionCurve : int {
  EqualPower = 0,
  Linear,
  Adaptive, // compensa soma de sinais correlacionados sem amplificar cancelamento
  Count
};
std::string_view transitionCurveId(TransitionCurve curve);
TransitionCurve transitionCurveFromId(std::string_view id);

constexpr int kTransitionEffectCount = int(TransitionEffect::Count);
constexpr int kTransitionMinSeconds = 3;
constexpr int kTransitionMaxSeconds = 10;
// Quanto do começo de B fica guardado antes da mescla começar.
constexpr int kTransitionPrerollMs = 2500;
// Antecedência extra para o motor carregar B antes do ponto da mescla.
constexpr int kTransitionLoadMarginMs = 6000;
// Quanto de B precisa estar guardado para a mescla começar.
constexpr int kTransitionReadyMs = 1000;
// Mescla mais curta que isso não vale o efeito: troca normal.
constexpr int kTransitionMinOverlapMs = 1500;

// Fases e motivos registrados em trace(). Valores estáveis (JNI e relatórios).
enum class TransitionPhase : int { Idle = 0, Armed, Mixing, Completed, Aborted };
enum class TransitionReason : int {
  None = 0,
  Busy,              // já havia uma transição armada ou em mescla
  InvalidRequest,    // efeito ou tempos inválidos
  BufferCapacity,    // o fim de A não cabe no buffer
  NoExactBoundary,   // o buffer encheu sem o marcador de começo de B
  NextNotPrepared,   // B não chegou a tempo de uma mescla mínima
  Cancelled,         // seek, pulo, seleção, troca de aparelho ou fim da sessão
};
std::string_view transitionPhaseId(TransitionPhase phase);
std::string_view transitionReasonId(TransitionReason reason);

// O que cada transição realmente fez, em quadros. Sem dados pessoais.
struct TransitionTrace {
  uint64_t id = 0;
  TransitionPhase phase = TransitionPhase::Idle;
  TransitionReason reason = TransitionReason::None;
  int effect = -1;
  int sampleRate = 0;
  bool exactBoundary = false;
  int64_t configuredOutro = 0, configuredIntro = 0;  // pedidos
  int64_t outro = 0, intro = 0, overlap = 0;          // efetivos na mescla
  int64_t boundaryFrame = -1;  // quadros de A lidos até o marcador
  int64_t preparedB = 0;       // B guardada quando a mescla começou
  int64_t waitedFrames = 0;    // A tocada sem efeito esperando B
  int64_t mixedFrames = 0;     // quadros da mescla tocados
  int64_t bFrames = 0;         // quadros da mescla com B
  int64_t missingBFrames = 0;  // quadros em que B deveria soar e faltou
  int64_t trimmedA = 0, trimmedB = 0;  // silêncio digital removido no fim de A / começo de B
  double energyA = 0, energyB = 0;  // soma dos quadrados de A (com efeito) e B (com ganho)
  // Instrumentação TH-AUDIO-011 (aditiva; não guarda PCM protegido).
  int curve = 0;
  float effectIntensity = 1.f;
  float peakPreLimiter = 0.f;
  float peakPostLimiter = 0.f;
  float maxLimiterReductionDb = 0.f;
  float adaptiveMinScale = 1.f;
  // A e B soaram juntas na mescla.
  bool overlapVerified() const { return bFrames > 0 && energyB > 0 && energyA > 0; }
};

std::string_view transitionEffectId(TransitionEffect effect);
// Retorna Count quando o identificador é desconhecido.
TransitionEffect transitionEffectFromId(std::string_view id);
int clampTransitionSeconds(int seconds);

// Escolha do modo Aleatório: sorteio uniforme entre os efeitos, sem repetir
// o anterior. `random` é qualquer inteiro de 32 bits do chamador.
TransitionEffect pickRandomTransition(TransitionEffect previous, uint32_t random);

// Quando armar. `audibleRemainingMs` = quanto falta de A até o fim no som;
// `upcomingMs` = quanto de A o motor ainda não entregou (estimativa).
struct TransitionPlan {
  bool arm = false;
  int64_t upcomingMs = 0;  // restante de A ainda no motor
  int64_t outroMs = 0;     // fim de A com o efeito
  int64_t introMs = 0;     // começo de B injetado na mescla
  int64_t regionMs() const { return outroMs > introMs ? outroMs : introMs; }
};
TransitionPlan planTransition(int outroSeconds, int introSeconds, int64_t durationMs,
                              int64_t audibleRemainingMs, int64_t upcomingMs);
TransitionPlan planSilenceTrim(int64_t durationMs, int64_t audibleRemainingMs, int64_t upcomingMs);

class TransitionMixer {
public:
  enum class State { Idle, Armed, Mixing };
  explicit TransitionMixer(int sampleRate = 44100);
  void setSampleRate(int sampleRate);
  int sampleRate() const { return m_rate; }
  void setCurve(TransitionCurve curve) { m_curve = curve; }
  TransitionCurve curve() const { return m_curve; }
  void setEffectIntensity(float intensity);
  float effectIntensity() const { return m_effectIntensity; }
  // Micro-rampa de de-click após reset/seek descontínuo (5..20 ms; 0 desativa).
  void setDeclickMs(int ms);
  int declickMs() const { return m_declickMs; }
  void triggerDeclick();

  // `upcomingFrames`: estimativa de quanto de A o motor ainda vai entregar. O
  // que já está no FIFO (atraso de uma transição anterior) também é de A.
  // Com `exactBoundary` o fim de A é o próximo boundary() (a estimativa só
  // serve de referência); sem ele, A termina em FIFO + upcomingFrames.
  // Retorna false com o motivo em trace(); `id` identifica o pedido no trace.
  bool arm(TransitionEffect effect, int64_t upcomingFrames, int64_t outroFrames, int64_t introFrames,
           bool exactBoundary = false, uint64_t id = 0, bool trimSilence = false);
  // O motor começou outra faixa: o próximo quadro de push() já é de B.
  void boundary();
  // Seek, troca de faixa pelo usuário, flush ou nova sessão: descarta tudo.
  void reset();
  // O motor terminou A antes do previsto: A acaba no que já foi lido.
  void endCapture();
  // O motor retomou a MESMA faixa depois de um endCapture() (recuperação de
  // buffering, marcador com posição > 0): A continua sendo lida e o fim volta
  // a ser o próximo boundary(). Sem efeito depois que a mescla começou.
  void resumeCapture();
  bool waitingBoundary() const { return m_waitBoundary; }

  State state() const { return m_state; }
  bool capturing() const { return m_state != State::Idle && m_tailCount < m_tailTarget; }
  // Há algo armado, em mesclagem ou guardado no FIFO: use push/pull.
  bool active() const { return m_state != State::Idle || m_fifoCount > 0; }
  bool wantsInput() const;
  // Aceita até `frames` quadros; retorna quantos guardou.
  size_t push(const float *interleaved, size_t frames);
  // Produz até `frames` quadros. Antes da mescla toca A do buffer; a mescla
  // só começa com B guardada. Se o motor atrasar B no meio da mescla, a saída
  // não para (o quadro sai sem B, que continua guardada) e trace() conta a falta.
  size_t pull(float *out, size_t frames);
  const TransitionTrace &trace() const { return m_trace; }
  // Motivo do último arm() recusado (o trace da transição em curso não muda).
  TransitionReason lastRejection() const { return m_rejection; }
  // Áudio já entregue pelo motor e ainda não tocado.
  size_t latencyFrames() const;
  TransitionEffect effect() const { return m_effect; }
  double progress() const;
  int64_t overlapFrames() const { return m_overlap; }  // região da mescla
  int64_t outroFrames() const { return m_outro; }
  int64_t introFrames() const { return m_intro; }
  int64_t mixStartFrame() const { return m_mixStart; }
  float limiterGain() const { return m_gain; }

private:
  struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    std::array<double, 2> z1{}, z2{};
    void lowpass(double rate, double hz, double q);
    void highpass(double rate, double hz, double q);
    float run(int channel, float x);
  };
  struct Comb {
    std::vector<float> line;
    size_t index = 0;
    float store = 0;
  };
  struct AllPass {
    std::vector<float> line;
    size_t index = 0;
  };

  void finishMixing();
  void abort(TransitionReason reason);
  bool bReady() const;
  void placeRegion(int64_t end);
  void renderAhead(int64_t until);
  void mixFrame(float bL, float bR, bool haveB, float &outL, float &outR);
  void tailAt(double position, float &l, float &r) const;
  void clearEffects();
  void fifoPop(float &l, float &r);

  int m_rate = 44100;
  int64_t m_rampFrames = 441;  // 10 ms na entrada de B
  State m_state = State::Idle;
  TransitionTrace m_trace;
  TransitionReason m_rejection = TransitionReason::None;
  TransitionEffect m_effect = TransitionEffect::Fade, m_effectWanted = TransitionEffect::Fade;

  std::vector<float> m_tail;  // A ainda não tocada (FIFO anterior + restante)
  int64_t m_tailTarget = 0, m_tailCount = 0, m_tailPlayed = 0;
  int64_t m_mixStart = 0, m_overlap = 0;
  int64_t m_outro = 0, m_intro = 0, m_outroWanted = 0, m_introWanted = 0;
  bool m_waitBoundary = false, m_brakeStarted = false;
  bool m_trimSilence = false, m_trimOnly = false, m_trimLeadingB = false;
  int64_t m_rendered = 0, m_mixed = 0;  // quadros da mescla renderizados/tocados
  double m_brakeRead = 0;               // leitura fracionária de A no freio

  std::vector<float> m_fifo;  // B (ou A sem transição) ainda não tocada
  size_t m_fifoHead = 0, m_fifoCount = 0, m_fifoCapacity = 0, m_fifoLimit = 0;

  // Mescla renderizada à frente da saída + limitador com antecipação.
  std::vector<float> m_render;
  std::vector<float> m_blockNeed;
  float m_gain = 1, m_limiterSlope = 0;
  TransitionCurve m_curve = TransitionCurve::EqualPower;
  float m_effectIntensity = 1.f;
  int m_declickMs = 10;
  int64_t m_declickTotal = 0, m_declickPos = 0;
  double m_powA = 0, m_powB = 0, m_covAB = 0, m_adaptScale = 1.0;

  // Efeitos
  std::vector<float> m_delayL, m_delayR;
  size_t m_delayIndex = 0, m_delayFrames = 0;
  Biquad m_lowA, m_highB;
  int m_filterCountdown = 0;
  std::array<Comb, 8> m_combs;
  std::array<AllPass, 4> m_allpass;
  int64_t m_rollStart = 0, m_rollLength = 0, m_rollStage = -1, m_rollPhase = 0;
};

} // namespace tonal::playback
