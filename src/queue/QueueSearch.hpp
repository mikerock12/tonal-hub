#pragma once

// Pesquisa instantânea na fila (0.22.0), compartilhada entre Windows (Qt) e Android (JNI).
// O índice guarda os campos já normalizados (minúsculas, sem acento, pontuação como espaço),
// então cada tecla percorre no máximo kQueueMaxEntries linhas sem alocar texto novo por linha.
// Não acessa rede, banco nem o motor de áudio.

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace tonal::queue {

enum SearchField : int {
  FieldTitle = 1,
  FieldArtist = 2,
  FieldAlbum = 4,
  FieldGenre = 8,
  FieldCity = 16,
  FieldCountry = 32,
};

// Uma linha da fila, em UTF-8. country aceita código ISO 3166-1 (JP) ou nome (Japan, Japão).
// city pode ter mais de um lugar separado por ';' (cidade de formação e área do artista).
struct SearchEntry {
  std::string title, artists, album, genres, city, country;
};

struct SearchHit {
  int index = 0;   // posição na lista passada a reset()
  int fields = 0;  // SearchField que casaram com a pesquisa
};

// Minúsculas, sem acento (Latin-1 e Latin Extended-A), pontuação vira espaço, espaços únicos.
std::string fold(std::string_view utf8);

// Nome do país em português a partir do código ISO (JP -> Japão) ou do nome em inglês
// usado pelo MusicBrainz (Japan -> Japão). Vazio se não for conhecido.
std::string countryNamePt(std::string_view codeOrName);

class SearchIndex {
public:
  void reset(const std::vector<SearchEntry> &entries);
  // Linhas na ordem da fila em que a frase inteira aparece num campo, ou em que cada palavra
  // aparece em algum campo. Também compara sem espaços ("acdc" acha "AC/DC").
  std::vector<SearchHit> search(std::string_view query, std::size_t limit = 500) const;
  std::size_t size() const { return rows_.size(); }

private:
  struct Row {
    std::string field[6];
    std::string compact[6];
  };
  std::vector<Row> rows_;
};

} // namespace tonal::queue
