#pragma once
// TH-DATA-002: Agregação integral do período (RepertoireReportV2), termômetro
// musical explicável com separação entre histórico factual, clima sonoro (só
// DSP/local autorizado) e temas das letras (índice de evidência).
// Substitui o limite fixo de 8 faixas no resumo por agregação de todo o período.

#include "GenreNormalizer.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace tonal::data {

constexpr int kRepertoireReportVersion = 2;

// Critérios conservadores iniciais para publicar destaque (TH-DATA-002 §6.2).
constexpr int kMinDistinctTracksForHighlight = 5;
constexpr double kMinTimeCoverageForHighlight = 0.50;
constexpr int64_t kMinCoveredMsForHighlight = 5LL * 60LL * 1000LL; // 5 min
constexpr double kMixedRepertoireTiePoints = 5.0;

struct SoundEvidence {
  bool available = false; // true SOMENTE para arquivos locais/autorizados com análise DSP real
  double energy = 0.0;    // 0..1 (RMS/dinâmica/espectro)
  double rhythm = 0.0;    // 0..1 (intensidade rítmica / transientes)
  double softness = 0.0;  // 0..1 (suavidade espectral/dinâmica)
  double quality = 0.0;   // fator de qualidade documentado 0..1
};

struct LyricEvidence {
  bool analyzed = false;
  double quality = 0.0; // fator 0..1 baseado no comprimento/cobertura da letra
  // 4 pistas históricas heurísticas (mantidas separadas do áudio).
  double intense = 0.0;
  double contemplative = 0.0;
  double affective = 0.0;
  double festive = 0.0;
  // 8 tópicos locais (TonalMuse Tiny / regras):
  // amor, saudade, perda, rebeldia, esperanca, celebracao, tensao, introspeccao
  std::unordered_map<std::string, double> topics;
};

struct TrackRecord {
  std::string key;
  std::string title;
  std::string artist;
  std::string album;
  std::string rawGenre;
  std::string genreSource;
  bool manualGenre = false;
  SoundEvidence sound;
  LyricEvidence lyrics;
};

struct ListenEvent {
  std::string trackKey;
  int64_t atMs = 0;
  int64_t listenedMs = 0;
  int plays = 0;
  std::string dayKey; // "YYYY-MM-DD" no fuso do aparelho
};

struct WeightedAxis {
  std::string id;
  std::string label;
  bool available = false;
  bool publishable = false; // atende >=5 faixas, >=50% cobertura e >=5 min
  double score01 = 0.0;     // 0..1
  int score100 = -1;        // 0..100 ou -1 se indisponível
  double coverageRatio = 0.0;
  int64_t coveredMs = 0;
  int distinctTracks = 0;
  std::string qualitativeLabel; // "suave", "moderada", "intensa" ou "Sem dados suficientes"
  std::string unavailabilityReason;
};

struct GenreShare {
  std::string id;
  std::string label;
  std::string parentId;
  int64_t ms = 0;
  double sharePercent = 0.0; // soma total (incluindo "Não identificado") == 100% quando totalMs > 0
  int distinctTracks = 0;
  int plays = 0;
  bool unknown = false;
};

struct TrackContribution {
  std::string key;
  std::string title;
  std::string artist;
  std::string genreLabel;
  int64_t ms = 0;
  int plays = 0;
  std::string dominantTheme;
  bool hasSound = false;
  bool hasLyrics = false;
};

struct DayBucket {
  std::string day;
  int64_t ms = 0;
  int plays = 0;
};

struct PeriodComparison {
  bool complete = false;
  int64_t previousMs = 0;
  int previousPlays = 0;
  int64_t deltaMs = 0;
  double deltaPercent = 0.0; // só válida quando previousMs > 0
  bool hasPercent = false;
};

struct RepertoireReportV2 {
  int schemaVersion = kRepertoireReportVersion;
  int days = 7;
  int64_t totalMs = 0;
  int totalPlays = 0;
  int distinctTracks = 0;
  int distinctArtists = 0;
  int distinctAlbums = 0;
  int lyricsAnalyzedTracks = 0;
  int soundAnalyzedTracks = 0;
  int64_t genreCoveredMs = 0;
  double genreCoverageRatio = 0.0;
  int64_t lyricCoveredMs = 0;
  double lyricCoverageRatio = 0.0;
  int64_t soundCoveredMs = 0;
  double soundCoverageRatio = 0.0;

  std::vector<GenreShare> genres;         // ordenados por ms desc, com "Não identificado" se houver
  std::vector<WeightedAxis> soundAxes;    // energia, intensidade rítmica, suavidade (só DSP autorizado)
  std::vector<WeightedAxis> lyricAxes;    // rebeldia/tensão, afeto, introspecção, celebração, esperança/perda
  std::vector<DayBucket> dailyTrend;      // ordenado por dia asc
  std::vector<TrackContribution> examples;// até 8 exemplos que mais contribuíram (NÃO o universo)
  PeriodComparison comparison;

  bool enoughDataForHighlight = false;
  bool mixedRepertoire = false;
  std::string headline;        // ex.: "Repertório misto", "Predomínio de ...", "Ainda aprendendo seu repertório"
  std::string summaryText;     // resumo factual transparente de todo o período
  std::string methodologyNote; // explicação curta para "Como calculamos"
};

// Agrega a totalidade dos eventos do período [cutoffMs, nowMs], mais período anterior
// opcional [prevCutoffMs, cutoffMs) quando days > 0 e prevHistoryComplete == true.
// Independente da ordem de entrada; seguro contra NaN/Inf e valores fora de faixa.
RepertoireReportV2 computeRepertoireReport(
    const std::unordered_map<std::string, TrackRecord> &tracks,
    const std::vector<ListenEvent> &events,
    int days,
    int64_t cutoffMs,
    int64_t nowMs,
    int64_t prevCutoffMs = 0,
    bool prevHistoryComplete = false);

} // namespace tonal::data
