// Pesquisa da fila (src/queue/QueueSearch): os exemplos do pedido do usuário e casos de borda.
#include "queue/QueueSearch.hpp"

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

using namespace tonal::queue;

static int failures = 0, checks = 0;
static void check(bool ok, const char *what) {
  ++checks;
  if (!ok) { ++failures; std::printf("FAIL %s\n", what); }
}
static std::vector<int> indexes(const std::vector<SearchHit> &hits) {
  std::vector<int> out;
  for (const auto &h : hits) out.push_back(h.index);
  return out;
}

int main() {
  check(fold("Japão") == "japao", "fold accents");
  check(fold("  AC/DC  ") == "ac dc", "fold punctuation");
  check(fold("Guns N' Roses") == "guns n roses", "fold apostrophe");
  check(fold("Motörhead – Ace of Spades") == "motorhead ace of spades", "fold dash and umlaut");
  check(fold("Łódź") == "lodz", "fold latin extended");
  check(fold("ДДТ") == fold("ддт"), "fold cyrillic case");
  check(fold("") .empty() && fold("!!!").empty(), "fold empty");
  check(countryNamePt("JP") == "Japão" && countryNamePt("Japan") == "Japão", "country pt");
  check(countryNamePt("us") == "Estados Unidos" && countryNamePt("ZZ").empty(), "country codes");

  const std::vector<SearchEntry> queue = {
      {"Smells Like Teen Spirit", "Nirvana", "Nevermind", "grunge, alternative rock", "Aberdeen", "US"},
      {"Welcome to the Jungle", "Guns N' Roses", "Appetite for Destruction", "hard rock", "Los Angeles", "US"},
      {"Come as You Are", "Nirvana", "Nevermind", "grunge", "Aberdeen", "US"},
      {"Lithium", "Nirvana", "Nevermind", "grunge", "Aberdeen", "US"},
      {"Highway to Hell", "AC/DC", "Highway to Hell", "hard rock", "Sydney", "AU"},
      {"Ponponpon", "Kyary Pamyu Pamyu", "Moshi Moshi Harajuku", "j-pop", "Tokyo", "JP"},
      {"Gimme Chocolate!!", "BABYMETAL", "BABYMETAL", "kawaii metal", "Tokyo", "Japan"},
      {"Black Hole Sun", "Soundgarden", "Superunknown", "grunge", "Seattle", "US"},
      {"Sem origem", "Artista sem dados", "", "", "", ""},
      {"Brasília Amarela", "Mamonas Assassinas", "Mamonas Assassinas", "rock cômico", "Guarulhos", "BR"},
  };
  SearchIndex index;
  index.reset(queue);
  check(index.size() == queue.size(), "size");

  check(indexes(index.search("Nirvana")) == std::vector<int>{0, 2, 3}, "artist Nirvana");
  check(index.search("nirvana")[0].fields & FieldArtist, "artist field flag");
  check(indexes(index.search("Nevermind")) == std::vector<int>{0, 2, 3}, "album Nevermind");
  check(index.search("Nevermind")[0].fields & FieldAlbum, "album field flag");
  check(indexes(index.search("Los Angeles")) == std::vector<int>{1}, "city Los Angeles");
  check(index.search("los angeles")[0].fields == FieldCity, "city only");
  check(indexes(index.search("Japão")) == std::vector<int>{5, 6}, "country Japão (code and English name)");
  check(indexes(index.search("japan")) == std::vector<int>{5, 6}, "country English");
  check(indexes(index.search("Estados Unidos")) == std::vector<int>{0, 1, 2, 3, 7}, "country pt multiword");
  check(indexes(index.search("EUA")) == std::vector<int>{0, 1, 2, 3, 7}, "country alias");
  check(indexes(index.search("Tóquio")) == std::vector<int>{5, 6}, "city alias pt");
  check(indexes(index.search("grunge")) == std::vector<int>{0, 2, 3, 7}, "genre");
  check(indexes(index.search("acdc")) == std::vector<int>{4}, "compact match");
  check(indexes(index.search("nirvana lithium")) == std::vector<int>{3}, "tokens across fields");
  check(indexes(index.search("Brasil")) == std::vector<int>{9}, "Brazil pt");
  check(indexes(index.search("brasilia")) == std::vector<int>{9}, "title accent");
  check(index.search("").empty() && index.search("  ?! ").empty(), "empty query");
  check(index.search("zzzz-não-existe").empty(), "no match");
  check(index.search("a", 2).size() == 2, "limit");

  // Fila cheia (500) com origem: a pesquisa por tecla tem de ser imediata.
  std::vector<SearchEntry> big;
  for (int i = 0; i < 500; ++i)
    big.push_back({"Faixa " + std::to_string(i), i % 7 ? "Banda " + std::to_string(i % 50) : "Nirvana",
                   "Álbum " + std::to_string(i % 40), "rock, grunge", i % 3 ? "Los Angeles" : "Seattle", i % 5 ? "US" : "JP"});
  const auto t0 = std::chrono::steady_clock::now();
  index.reset(big);
  const auto t1 = std::chrono::steady_clock::now();
  std::size_t found = 0;
  for (const char *q : {"n", "ni", "nir", "nirv", "nirva", "nirvan", "nirvana", "japao", "los angeles", "rock"})
    found += index.search(q).size();
  const auto t2 = std::chrono::steady_clock::now();
  const double resetMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
  const double searchMs = std::chrono::duration<double, std::milli>(t2 - t1).count() / 10;
  check(found > 0, "big queue results");
  check(resetMs < 200 && searchMs < 20, "big queue timing");
  std::printf("reset 500: %.2f ms, search: %.3f ms/tecla\n", resetMs, searchMs);

  if (failures) { std::printf("QUEUE_SEARCH_FAIL %d of %d\n", failures, checks); return 1; }
  std::printf("QUEUE_SEARCH_PASS %d checks\n", checks);
  return 0;
}
