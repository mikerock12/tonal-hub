// TH-DATA-001 & TH-DATA-002: Verificações portáveis (C++20 puro, sem Qt)
// de normalização de gêneros e agregação integral do repertório (RepertoireReportV2).
#include "companion/GenreNormalizer.hpp"
#include "companion/RepertoireReport.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

using namespace tonal::data;

namespace {
int failures = 0;
void require(bool ok, const char *what) {
  if (!ok) {
    std::printf("FAIL %s\n", what);
    ++failures;
  }
}

bool near(double a, double b, double eps = 0.05) {
  return std::fabs(a - b) <= eps;
}
} // namespace

int main() {
  // --------------------------------------------------- TH-DATA-001: GenreNormalizer
  {
    const auto num = normalizeGenreString("5646873", "MusicBrainz");
    require(num.genres.empty(), "pure numeric ID 5646873 must be rejected");
    require(num.status == GenreStatus::Invalid, "numeric ID yields Invalid status");

    const auto hex = normalizeGenreString("5b11f4ce-a62d-471e-81fc-a69a8278c7da");
    require(hex.genres.empty(), "UUID rejected as genre");

    const auto url = normalizeGenreString("https://musicbrainz.org/genre/rock");
    require(url.genres.empty(), "URL rejected as genre");

    const auto seen = normalizeGenreString("seen live, favorite, american, 90s");
    require(seen.genres.empty(), "non-musical user tags rejected");

    // Gêneros com dígitos legítimos devem ser preservados!
    CanonicalGenre g;
    require(normalizeSingleGenre("2 tone", g) && g.id == "2-tone", "2 tone preserved");
    require(normalizeSingleGenre("2-step garage", g) && g.id == "2-step-garage", "2-step garage preserved");
    require(normalizeSingleGenre("8-bit", g) && g.id == "8-bit", "8-bit preserved");
    require(normalizeSingleGenre("R&B", g) && g.id == "r-and-b", "R&B preserved without splitting on &");
    require(normalizeSingleGenre("pop-punk", g) && g.id == "pop-punk", "pop-punk canonicalized");
    require(normalizeSingleGenre("alt rock", g) && g.id == "alternative-rock", "alt rock alias -> alternative-rock");

    // Deduplicação por caixa/acento/alias
    const auto dup = normalizeGenreString("rock, Rock, ROCK; alternative rock | Alt-Rock");
    require(dup.genres.size() == 2, "rock/Rock/ROCK deduplicated + alt-rock deduplicated");
    require(dup.genres[0].id == "rock" && dup.genres[1].id == "alternative-rock",
            "canonical order preserved");

    // MusicBrainz: priorizar genres[] sobre tags[], e rejeitar tags não reconhecidas/IDs
    std::vector<MusicBrainzTag> mbGenres = {{"punk rock", 12}, {"power pop", 8}};
    std::vector<MusicBrainzTag> mbTags = {{"5646873", 99}, {"seen live", 50}, {"american", 40}, {"grunge", 4}};
    const auto mb = extractMusicBrainzGenres(mbGenres, mbTags, 4);
    require(mb.genres.size() == 3, "MB genres + recognized musical tag only");
    require(mb.genres[0].id == "punk-rock" && mb.genres[1].id == "power-pop" && mb.genres[2].id == "grunge",
            "MB genres prioritized before recognized tags; 5646873/seen live/american excluded");

    // Hierarquia: grunge pertence a rock
    CanonicalGenre grunge;
    require(normalizeSingleGenre("grunge", grunge) && genreMatchesTarget(grunge, "rock"),
            "grunge matches parent family rock");
  }

  // --------------------------------------------------- TH-DATA-002: RepertoireReportV2
  {
    // 1. Divisão fracionária exata: 60s (rock, electronic) + 40s (jazz) => 30% rock, 30% electronic, 40% jazz
    std::unordered_map<std::string, TrackRecord> tracks;
    TrackRecord t1;
    t1.key = "t1"; t1.title = "Song 1"; t1.artist = "Band A"; t1.rawGenre = "rock, electronic";
    TrackRecord t2;
    t2.key = "t2"; t2.title = "Song 2"; t2.artist = "Band B"; t2.rawGenre = "jazz";
    tracks["t1"] = t1;
    tracks["t2"] = t2;
    std::vector<ListenEvent> events = {
        {"t1", 1000, 60000, 1, "2026-11-30"},
        {"t2", 2000, 40000, 1, "2026-11-30"},
    };
    const auto rep = computeRepertoireReport(tracks, events, 7, 0, 5000);
    require(rep.totalMs == 100000 && rep.totalPlays == 2, "total ms and plays exact");
    double sumShare = 0.0, jazzShare = 0.0, rockShare = 0.0, elecShare = 0.0;
    for (const auto &gs : rep.genres) {
      sumShare += gs.sharePercent;
      if (gs.id == "jazz") jazzShare = gs.sharePercent;
      if (gs.id == "rock") rockShare = gs.sharePercent;
      if (gs.id == "electronic") elecShare = gs.sharePercent;
    }
    require(near(sumShare, 100.0, 0.1), "genre shares sum to 100%");
    require(near(jazzShare, 40.0) && near(rockShare, 30.0) && near(elecShare, 30.0),
            "fractional ms/k genre sharing (60s/2 + 40s => 30%/30%/40%)");
    require(!rep.enoughDataForHighlight, "< 5 distinct tracks must not publish highlight");

    // 1b. Sem dupla contagem pai+filho: "rock, grunge" conta 100% em grunge (não divide com pai rock)
    std::unordered_map<std::string, TrackRecord> hTracks;
    TrackRecord th;
    th.key = "th"; th.title = "Grunge Song"; th.artist = "Band G"; th.rawGenre = "rock, grunge";
    hTracks["th"] = th;
    const auto hRep = computeRepertoireReport(hTracks, {{"th", 1000, 60000, 1, "2026-11-30"}}, 7, 0, 5000);
    require(hRep.genres.size() == 1 && hRep.genres[0].id == "grunge" && near(hRep.genres[0].sharePercent, 100.0),
            "parent genre shadowed by specific subgenre (no parent+child double count)");
  }

  {
    // 2. Universo integral (> 8 faixas, ex.: 136 faixas) — NUNCA limitado a 8 no total,
    //    enquanto `examples` limita apenas a exibição aos top 8!
    std::unordered_map<std::string, TrackRecord> tracks;
    std::vector<ListenEvent> events;
    for (int i = 0; i < 136; ++i) {
      TrackRecord t;
      t.key = "trk_" + std::to_string(i);
      t.title = "Track " + std::to_string(i);
      t.artist = "Artist " + std::to_string(i % 20);
      t.album = "Album " + std::to_string(i % 30);
      t.rawGenre = (i % 2 == 0) ? "punk rock" : "5646873"; // metade inválida -> Não identificado
      if (i < 100) {
        t.lyrics.analyzed = true;
        t.lyrics.quality = 0.9;
        t.lyrics.intense = 0.85;
        t.lyrics.topics["rebeldia"] = 0.85;
        t.lyrics.topics["tensao"] = 0.72;
      }
      // Streaming: sound.available permanece false -> clima sonoro não inventa escore!
      tracks[t.key] = t;
      events.push_back({t.key, 10000 + i * 100, 120000, 1, "2026-11-30"});
    }
    const auto rep = computeRepertoireReport(tracks, events, 30, 0, 50000);
    require(rep.distinctTracks == 136, "full period counts all 136 distinct tracks (no 8-track cap)");
    require(rep.examples.size() == 8, "examples capped at top 8");
    require(rep.lyricsAnalyzedTracks == 100, "lyrics coverage reflects 100/136 tracks");
    require(rep.soundAnalyzedTracks == 0, "streaming tracks without DSP have 0 soundAnalyzedTracks");
    bool hasUnknown = false;
    double shareSum = 0.0;
    for (const auto &gs : rep.genres) {
      shareSum += gs.sharePercent;
      if (gs.unknown) hasUnknown = true;
    }
    require(hasUnknown && near(shareSum, 100.0, 0.1), "invalid genre goes to Não identificado and total == 100%");
    require(rep.enoughDataForHighlight, "136 tracks + >50% lyric coverage + >5 min qualifies for highlight");
    bool soundAllUnavailable = true;
    for (const auto &ax : rep.soundAxes) {
      if (ax.available || ax.publishable || ax.score100 >= 0) soundAllUnavailable = false;
    }
    require(soundAllUnavailable, "sound axes stay unavailable when DSP was not run");

    // Falta de evidência em 36 faixas NÃO pode puxar o escore das 100 analisadas para zero!
    bool foundHighIntensity = false;
    for (const auto &ax : rep.lyricAxes) {
      if (ax.publishable && ax.score100 >= 70) foundHighIntensity = true;
    }
    require(foundHighIntensity, "missing evidence excluded from score denominator while retained in coverage");
  }

  {
    // 3. Empate técnico (< 5 pontos entre eixos principais) => "Repertório misto"
    std::unordered_map<std::string, TrackRecord> tracks;
    std::vector<ListenEvent> events;
    for (int i = 0; i < 10; ++i) {
      TrackRecord t;
      t.key = "mix_" + std::to_string(i);
      t.title = "Mix " + std::to_string(i);
      t.artist = "Artist " + std::to_string(i);
      t.rawGenre = "indie rock";
      t.lyrics.analyzed = true;
      t.lyrics.quality = 1.0;
      t.lyrics.intense = 0.62;
      t.lyrics.affective = 0.60;
      t.lyrics.topics["rebeldia"] = 0.62;
      t.lyrics.topics["amor"] = 0.60;
      tracks[t.key] = t;
      events.push_back({t.key, 1000 + i * 10, 60000, 1, "2026-11-30"});
    }
    const auto rep = computeRepertoireReport(tracks, events, 7, 0, 5000);
    require(rep.mixedRepertoire, "tie < 5 points flagged as mixedRepertoire");
    require(rep.headline.find("misto") != std::string::npos, "headline reports Repertório misto on tie");
  }

  if (failures) {
    std::printf("%d living data check(s) failed\n", failures);
    return 1;
  }
  std::printf("PASS living data checks: GenreNormalizer + RepertoireReportV2 (fractional shares, 136-track period, DSP/lyric separation, tie guard)\n");
  return 0;
}
