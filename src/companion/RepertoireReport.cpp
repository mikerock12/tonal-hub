#include "RepertoireReport.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>

namespace tonal::data {
namespace {

double finiteClamp01(double v) {
  if (!std::isfinite(v))
    return 0.0;
  return std::clamp(v, 0.0, 1.0);
}

struct AxisAccumulator {
  std::string id;
  std::string label;
  double num = 0.0;
  double den = 0.0;
  int64_t coveredMs = 0;
  std::set<std::string> tracks;
};

WeightedAxis finalizeAxis(const AxisAccumulator &acc, int64_t totalMs, bool isSound,
                          const std::string &unavailableReason) {
  WeightedAxis out;
  out.id = acc.id;
  out.label = acc.label;
  out.coveredMs = acc.coveredMs;
  out.distinctTracks = static_cast<int>(acc.tracks.size());
  out.coverageRatio = totalMs > 0 ? std::clamp(double(acc.coveredMs) / double(totalMs), 0.0, 1.0) : 0.0;
  if (acc.den > 1e-9 && acc.coveredMs > 0) {
    out.available = true;
    out.score01 = std::clamp(acc.num / acc.den, 0.0, 1.0);
    out.score100 = static_cast<int>(std::llround(out.score01 * 100.0));
    out.publishable = out.distinctTracks >= kMinDistinctTracksForHighlight &&
                      out.coverageRatio >= kMinTimeCoverageForHighlight &&
                      out.coveredMs >= kMinCoveredMsForHighlight;
    if (isSound) {
      if (out.score100 < 35)
        out.qualitativeLabel = "suave";
      else if (out.score100 < 68)
        out.qualitativeLabel = "moderada";
      else
        out.qualitativeLabel = "intensa";
    } else {
      if (out.score100 < 30)
        out.qualitativeLabel = "presença baixa";
      else if (out.score100 < 62)
        out.qualitativeLabel = "presença moderada";
      else
        out.qualitativeLabel = "presença alta";
    }
    if (!out.publishable)
      out.unavailabilityReason = "Evidência parcial (mínimo: 5 faixas, 50% do tempo e 5 min cobertos).";
  } else {
    out.available = false;
    out.publishable = false;
    out.score100 = -1;
    out.qualitativeLabel = isSound ? "Sem dados sonoros suficientes" : "Sem evidência suficiente";
    out.unavailabilityReason = unavailableReason;
  }
  return out;
}

std::string formatMinutesPtBr(int64_t ms) {
  const double minutes = double(ms) / 60000.0;
  std::ostringstream os;
  if (minutes >= 60.0) {
    const int64_t totalMin = static_cast<int64_t>(std::llround(minutes));
    const int64_t h = totalMin / 60;
    const int64_t m = totalMin % 60;
    os << h << " h " << m << " min";
  } else {
    os << std::fixed << std::setprecision(1) << minutes << " min";
  }
  std::string s = os.str();
  std::replace(s.begin(), s.end(), '.', ',');
  return s;
}

} // namespace

RepertoireReportV2 computeRepertoireReport(
    const std::unordered_map<std::string, TrackRecord> &tracks,
    const std::vector<ListenEvent> &events,
    int days,
    int64_t cutoffMs,
    int64_t nowMs,
    int64_t prevCutoffMs,
    bool prevHistoryComplete) {
  RepertoireReportV2 rep;
  rep.days = std::clamp(days, 0, 365000);

  // Deduplica/agrega por faixa dentro do período para ser 100% independente da ordem de entrada.
  struct TrackAgg {
    int64_t ms = 0;
    int plays = 0;
  };
  std::map<std::string, TrackAgg> perTrack;
  std::map<std::string, DayBucket> byDay;
  int64_t prevMs = 0;
  int prevPlays = 0;

  for (const auto &ev : events) {
    if (ev.atMs > nowMs)
      continue;
    const int64_t ms = std::clamp<int64_t>(ev.listenedMs, 0, 86400000LL);
    const int plays = std::max(0, ev.plays);
    if (ms == 0 && plays == 0)
      continue;
    if (tracks.find(ev.trackKey) == tracks.end())
      continue;

    if (ev.atMs >= cutoffMs) {
      auto &agg = perTrack[ev.trackKey];
      agg.ms += ms;
      agg.plays += plays;
      rep.totalMs += ms;
      rep.totalPlays += plays;
      if (!ev.dayKey.empty()) {
        auto &d = byDay[ev.dayKey];
        d.day = ev.dayKey;
        d.ms += ms;
        d.plays += plays;
      }
    } else if (days > 0 && prevHistoryComplete && ev.atMs >= prevCutoffMs && ev.atMs < cutoffMs) {
      prevMs += ms;
      prevPlays += plays;
    }
  }

  for (const auto &kv : byDay)
    rep.dailyTrend.push_back(kv.second);

  if (days > 0 && prevHistoryComplete) {
    rep.comparison.complete = true;
    rep.comparison.previousMs = prevMs;
    rep.comparison.previousPlays = prevPlays;
    rep.comparison.deltaMs = rep.totalMs - prevMs;
    if (prevMs > 0) {
      rep.comparison.hasPercent = true;
      rep.comparison.deltaPercent = 100.0 * double(rep.totalMs - prevMs) / double(prevMs);
    }
  }

  std::set<std::string> artists, albums;
  struct GenreAgg {
    std::string id;
    std::string label;
    std::string parentId;
    double ms = 0.0;
    int plays = 0;
    std::set<std::string> tracks;
    bool unknown = false;
  };
  std::map<std::string, GenreAgg> genreMap;

  AxisAccumulator axEnergy{"sound_energy", "Energia sonora"};
  AxisAccumulator axRhythm{"sound_rhythm", "Intensidade rítmica"};
  AxisAccumulator axSoftness{"sound_softness", "Suavidade sonora"};

  AxisAccumulator axTension{"lyric_tension", "Rebeldia e tensão"};
  AxisAccumulator axAffection{"lyric_affection", "Afeto e vínculos"};
  AxisAccumulator axIntrospection{"lyric_introspection", "Introspecção"};
  AxisAccumulator axCelebration{"lyric_celebration", "Celebração"};
  AxisAccumulator axHopeLoss{"lyric_hope_loss", "Esperança e saudade"};

  std::vector<TrackContribution> allContrib;
  allContrib.reserve(perTrack.size());

  for (const auto &entry : perTrack) {
    const std::string &key = entry.first;
    const TrackAgg &agg = entry.second;
    const auto it = tracks.find(key);
    if (it == tracks.end())
      continue;
    const TrackRecord &tr = it->second;

    if (!tr.artist.empty())
      artists.insert(tr.artist);
    if (!tr.album.empty())
      albums.insert(tr.artist + "|" + tr.album);

    // Gêneros normalizados com divisão fracionada ms / k (sem dupla contagem pai+filho).
    auto parsed = normalizeGenreString(tr.rawGenre, tr.genreSource, tr.manualGenre ? "manual" : "catalog");
    // Remove pai se um filho mais específico já está na lista da mesma faixa.
    std::vector<CanonicalGenre> effectiveGenres;
    for (const auto &g : parsed.genres) {
      bool shadowedByChild = false;
      for (const auto &other : parsed.genres) {
        if (other.id != g.id && genreMatchesTarget(other, g.id)) {
          shadowedByChild = true;
          break;
        }
      }
      if (!shadowedByChild)
        effectiveGenres.push_back(g);
    }

    if (effectiveGenres.empty()) {
      auto &u = genreMap["__unknown__"];
      u.id = "__unknown__";
      u.label = "Não identificado";
      u.unknown = true;
      u.ms += double(agg.ms);
      u.plays += agg.plays;
      u.tracks.insert(key);
    } else {
      rep.genreCoveredMs += agg.ms;
      const double share = double(agg.ms) / double(effectiveGenres.size());
      for (const auto &g : effectiveGenres) {
        auto &ga = genreMap[g.id];
        ga.id = g.id;
        ga.label = g.label;
        ga.parentId = g.parentId;
        ga.ms += share;
        ga.plays += agg.plays;
        ga.tracks.insert(key);
      }
    }

    // Camada B: Clima sonoro (apenas se disponível via DSP autorizado).
    if (tr.sound.available) {
      const double q = finiteClamp01(tr.sound.quality);
      if (q > 0.0 && agg.ms > 0) {
        ++rep.soundAnalyzedTracks;
        rep.soundCoveredMs += agg.ms;
        const double w = double(agg.ms) * q;
        axEnergy.num += w * finiteClamp01(tr.sound.energy);
        axEnergy.den += w;
        axEnergy.coveredMs += agg.ms;
        axEnergy.tracks.insert(key);

        axRhythm.num += w * finiteClamp01(tr.sound.rhythm);
        axRhythm.den += w;
        axRhythm.coveredMs += agg.ms;
        axRhythm.tracks.insert(key);

        axSoftness.num += w * finiteClamp01(tr.sound.softness);
        axSoftness.den += w;
        axSoftness.coveredMs += agg.ms;
        axSoftness.tracks.insert(key);
      }
    }

    // Camada C: Temas das letras (sinais locais existentes, índice de evidência).
    std::string bestTheme;
    if (tr.lyrics.analyzed) {
      ++rep.lyricsAnalyzedTracks;
      const double q = finiteClamp01(tr.lyrics.quality > 0.0 ? tr.lyrics.quality : 0.7);
      if (q > 0.0 && agg.ms > 0) {
        rep.lyricCoveredMs += agg.ms;
        auto topic = [&](const char *name) -> double {
          auto found = tr.lyrics.topics.find(name);
          return found == tr.lyrics.topics.end() ? 0.0 : finiteClamp01(found->second);
        };
        const double vTension = std::max({finiteClamp01(tr.lyrics.intense), topic("rebeldia"), topic("tensao")});
        const double vAffect = std::max({finiteClamp01(tr.lyrics.affective), topic("amor")});
        const double vIntro = std::max({finiteClamp01(tr.lyrics.contemplative), topic("introspeccao")});
        const double vCeleb = std::max({finiteClamp01(tr.lyrics.festive), topic("celebracao")});
        const double vHopeLoss = std::max({topic("esperanca"), topic("saudade"), topic("perda")});

        const double w = double(agg.ms) * q;
        auto feed = [&](AxisAccumulator &ax, double val) {
          ax.num += w * val;
          ax.den += w;
          ax.coveredMs += agg.ms;
          ax.tracks.insert(key);
        };
        feed(axTension, vTension);
        feed(axAffection, vAffect);
        feed(axIntrospection, vIntro);
        feed(axCelebration, vCeleb);
        feed(axHopeLoss, vHopeLoss);

        const std::array<std::pair<const char *, double>, 5> ranked{{
            {"Rebeldia e tensão", vTension},
            {"Afeto e vínculos", vAffect},
            {"Introspecção", vIntro},
            {"Celebração", vCeleb},
            {"Esperança e saudade", vHopeLoss},
        }};
        double topVal = 0.15;
        for (const auto &[label, val] : ranked) {
          if (val > topVal) {
            topVal = val;
            bestTheme = label;
          }
        }
      }
    }

    TrackContribution c;
    c.key = key;
    c.title = tr.title;
    c.artist = tr.artist;
    c.genreLabel = effectiveGenres.empty() ? "Não identificado" : parsed.legacyString;
    c.ms = agg.ms;
    c.plays = agg.plays;
    c.dominantTheme = bestTheme;
    c.hasSound = tr.sound.available;
    c.hasLyrics = tr.lyrics.analyzed;
    allContrib.push_back(std::move(c));
  }

  rep.distinctTracks = static_cast<int>(perTrack.size());
  rep.distinctArtists = static_cast<int>(artists.size());
  rep.distinctAlbums = static_cast<int>(albums.size());
  if (rep.totalMs > 0) {
    rep.genreCoverageRatio = std::clamp(double(rep.genreCoveredMs) / double(rep.totalMs), 0.0, 1.0);
    rep.lyricCoverageRatio = std::clamp(double(rep.lyricCoveredMs) / double(rep.totalMs), 0.0, 1.0);
    rep.soundCoverageRatio = std::clamp(double(rep.soundCoveredMs) / double(rep.totalMs), 0.0, 1.0);
  }

  // Gêneros ordenados deterministicamente (conhecidos por ms desc, tie-break por id; "Não identificado" no fim).
  std::vector<GenreShare> knownGenres;
  GenreShare unknownGenre;
  bool hasUnknown = false;
  for (const auto &kv : genreMap) {
    GenreShare gs;
    gs.id = kv.second.id;
    gs.label = kv.second.label;
    gs.parentId = kv.second.parentId;
    gs.ms = static_cast<int64_t>(std::llround(kv.second.ms));
    gs.sharePercent = rep.totalMs > 0 ? 100.0 * kv.second.ms / double(rep.totalMs) : 0.0;
    gs.distinctTracks = static_cast<int>(kv.second.tracks.size());
    gs.plays = kv.second.plays;
    gs.unknown = kv.second.unknown;
    if (gs.unknown) {
      unknownGenre = std::move(gs);
      hasUnknown = true;
    } else {
      knownGenres.push_back(std::move(gs));
    }
  }
  std::sort(knownGenres.begin(), knownGenres.end(), [](const GenreShare &a, const GenreShare &b) {
    if (a.ms != b.ms)
      return a.ms > b.ms;
    return a.id < b.id;
  });
  rep.genres = std::move(knownGenres);
  if (hasUnknown && unknownGenre.ms > 0)
    rep.genres.push_back(std::move(unknownGenre));

  // Finaliza eixos sonoros e temáticos.
  const std::string soundReason =
      "Clima sonoro indisponível: análise acústica aplica-se somente a arquivos locais ou fontes com análise autorizada.";
  const std::string lyricReason =
      "Letras ainda não analisadas o suficiente neste período para calcular índice de evidência.";
  rep.soundAxes = {
      finalizeAxis(axEnergy, rep.totalMs, true, soundReason),
      finalizeAxis(axRhythm, rep.totalMs, true, soundReason),
      finalizeAxis(axSoftness, rep.totalMs, true, soundReason),
  };
  rep.lyricAxes = {
      finalizeAxis(axTension, rep.totalMs, false, lyricReason),
      finalizeAxis(axAffection, rep.totalMs, false, lyricReason),
      finalizeAxis(axIntrospection, rep.totalMs, false, lyricReason),
      finalizeAxis(axCelebration, rep.totalMs, false, lyricReason),
      finalizeAxis(axHopeLoss, rep.totalMs, false, lyricReason),
  };

  // Top 8 faixas apenas como exemplos de contribuição.
  std::sort(allContrib.begin(), allContrib.end(), [](const TrackContribution &a, const TrackContribution &b) {
    if (a.ms != b.ms)
      return a.ms > b.ms;
    return a.key < b.key;
  });
  if (allContrib.size() > 8)
    allContrib.resize(8);
  rep.examples = std::move(allContrib);

  // Destaque honesto e transparente.
  std::vector<const WeightedAxis *> publishableLyrics;
  for (const auto &ax : rep.lyricAxes)
    if (ax.publishable)
      publishableLyrics.push_back(&ax);
  std::sort(publishableLyrics.begin(), publishableLyrics.end(), [](const WeightedAxis *a, const WeightedAxis *b) {
    if (a->score100 != b->score100)
      return a->score100 > b->score100;
    return a->id < b->id;
  });

  if (rep.distinctTracks < kMinDistinctTracksForHighlight || rep.totalMs < kMinCoveredMsForHighlight) {
    rep.enoughDataForHighlight = false;
    rep.headline = "Ainda aprendendo seu repertório";
  } else if (!publishableLyrics.empty()) {
    rep.enoughDataForHighlight = true;
    const bool closeTie = publishableLyrics.size() >= 2 &&
                          std::abs(publishableLyrics[0]->score100 - publishableLyrics[1]->score100) <
                              int(kMixedRepertoireTiePoints);
    if (closeTie || publishableLyrics[0]->score100 < 20) {
      rep.mixedRepertoire = true;
      rep.headline = "Repertório misto";
    } else {
      rep.headline = "Tema em destaque: " + publishableLyrics[0]->label;
    }
  } else {
    rep.enoughDataForHighlight = false;
    rep.headline = "Cobertura parcial de letras";
  }

  // Texto factual transparente (todo o período, nunca limitado a 8 faixas).
  if (rep.distinctTracks == 0) {
    rep.summaryText = "Não há escutas registradas neste período.";
  } else {
    std::ostringstream s;
    s << formatMinutesPtBr(rep.totalMs) << " em " << rep.totalPlays
      << (rep.totalPlays == 1 ? " escuta" : " escutas") << " (" << rep.distinctTracks
      << (rep.distinctTracks == 1 ? " música" : " músicas") << ", " << rep.distinctArtists
      << (rep.distinctArtists == 1 ? " artista" : " artistas") << ").";
    std::vector<std::string> topG;
    for (const auto &g : rep.genres) {
      if (!g.unknown && topG.size() < 2) {
        std::ostringstream gs;
        gs << g.label << " (" << static_cast<int>(std::llround(g.sharePercent)) << "%)";
        topG.push_back(gs.str());
      }
    }
    if (!topG.empty()) {
      s << " Estilos mais ouvidos no período inteiro: " << topG[0];
      if (topG.size() > 1)
        s << " e " << topG[1];
      s << ".";
    } else {
      s << " Estilos musicais ainda não identificados neste período.";
    }
    s << " Cobertura de letras analisadas: " << rep.lyricsAnalyzedTracks << "/" << rep.distinctTracks
      << " faixas (" << static_cast<int>(std::llround(rep.lyricCoverageRatio * 100.0)) << "% do tempo).";
    rep.summaryText = s.str();
  }

  rep.methodologyNote =
      "Agregação integral de todas as escutas do período (sem recorte em 8 faixas). "
      "Cada gênero válido da faixa divide o tempo igualmente (ms/k) para somar 100% com 'Não identificado'. "
      "Índices de temas são evidências locais de texto ponderadas pelo tempo e qualidade — não são diagnóstico pessoal "
      "nem medem timbre ou BPM. Clima sonoro só é calculado para arquivos locais com análise DSP autorizada.";

  return rep;
}

} // namespace tonal::data
