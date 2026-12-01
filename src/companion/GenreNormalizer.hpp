#pragma once
// TH-DATA-001: Fronteira única de validação e normalização de gêneros musicais.
// Compartilhado entre Windows (C++/Qt) e Android (JNI em libtonal_muse) sem
// dependências de plataforma. Elimina IDs numéricos (ex.: 5646873), tags não
// musicais e duplicações por caixa/hífen mantendo compatibilidade com o campo
// legado `genre`.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace tonal::data {

constexpr int kGenreSchemaVersion = 2;
constexpr int kGenreTaxonomyVersion = 2;

enum class GenreStatus : int {
  Unknown = 0,
  Valid,
  Invalid,
  Ambiguous,
};

struct CanonicalGenre {
  std::string id;          // ex.: "alternative-rock", "2-tone", "8-bit"
  std::string label;       // ex.: "Rock alternativo", "2 Tone", "8-bit"
  std::string parentId;    // vazio se gênero raiz; evita dupla contagem pai+filho
  std::string source;      // "MusicBrainz", "Spotify", "Local", "Manual"
  std::string scope;       // "track", "release", "artist", "manual"
  std::string confidence;  // "confirmed-identity", "manual", "catalog", "unverified"
  bool recognized = false; // true se presente na taxonomia canônica conhecida
};

struct GenreParseResult {
  GenreStatus status = GenreStatus::Unknown;
  std::vector<CanonicalGenre> genres;
  std::vector<std::string> rejectedReasons; // só motivos/categorias, nunca dados sensíveis
  std::string legacyString;                 // rótulos canônicos separados por ", "
};

struct MusicBrainzTag {
  std::string name;
  int count = 0;
};

std::string_view genreStatusId(GenreStatus status);
GenreStatus genreStatusFromId(std::string_view id);

// Dobra UTF-8 básica (diacríticos comuns, caixa baixa, espaços colapsados, traços uniformes).
std::string foldGenreKey(std::string_view raw);

// Normaliza um único token; retorna false (com motivo em `rejectReason`) quando inválido.
bool normalizeSingleGenre(std::string_view raw, CanonicalGenre &out, std::string *rejectReason = nullptr,
                          std::string_view source = {}, std::string_view scope = {},
                          std::string_view confidence = {});

// Interpreta lista de tokens ou string legada delimitada por vírgula, ponto e vírgula ou pipe.
GenreParseResult normalizeGenreString(std::string_view raw, std::string_view source = {},
                                      std::string_view scope = {}, std::string_view confidence = {},
                                      size_t maxGenres = 6);

GenreParseResult normalizeGenreList(const std::vector<std::string> &tokens, std::string_view source = {},
                                    std::string_view scope = {}, std::string_view confidence = {},
                                    size_t maxGenres = 6);

// Extrai gêneros de um objeto MusicBrainz: prioriza `genres[]` e aceita `tags[]`
// apenas quando reconhecidos na taxonomia musical (nunca IDs ou tags pessoais).
GenreParseResult extractMusicBrainzGenres(const std::vector<MusicBrainzTag> &mbGenres,
                                          const std::vector<MusicBrainzTag> &mbTags,
                                          size_t maxGenres = 4,
                                          std::string_view confidence = "confirmed-identity");

// Verifica se um gênero canônico pertence a uma família/gênero alvo (exato ou filho hierárquico).
bool genreMatchesTarget(const CanonicalGenre &genre, std::string_view targetIdOrLabel);

} // namespace tonal::data
