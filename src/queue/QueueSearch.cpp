#include "queue/QueueSearch.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>

namespace tonal::queue {
namespace {

// Letra base de U+0100..U+017F (Latin Extended-A), na ordem dos pontos de código.
constexpr std::string_view kLatinExtendedA =
    "aaaaaa" "cccccccc" "dddd" "eeeeeeeeee" "gggggggg" "hhhh" "iiiiiiiiii" "ii" "jj" "kkk"
    "llllllllll" "nnnnnnnnn" "oooooo" "oo" "rrrrrr" "ssssssss" "tttttt" "uuuuuuuuuuuu" "ww" "yyy"
    "zzzzzz" "s";
static_assert(kLatinExtendedA.size() == 128);

// Latin-1 Supplement U+00C0..U+00FF; '\0' = vira espaço (× e ÷).
constexpr std::string_view kLatin1[64] = {
    "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
    "d", "n", "o", "o", "o", "o", "o", "", "o", "u", "u", "u", "u", "y", "th", "ss",
    "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
    "d", "n", "o", "o", "o", "o", "o", "", "o", "u", "u", "u", "u", "y", "th", "y"};

struct Country {
  std::string_view code, en, pt, aliases;
};

// Nomes em inglês como o MusicBrainz grava as áreas e nomes usados no Brasil.
constexpr Country kCountries[] = {
    {"AF", "Afghanistan", "Afeganistão", ""}, {"ZA", "South Africa", "África do Sul", ""},
    {"AL", "Albania", "Albânia", ""}, {"DE", "Germany", "Alemanha", ""},
    {"AD", "Andorra", "Andorra", ""}, {"AO", "Angola", "Angola", ""},
    {"AG", "Antigua and Barbuda", "Antígua e Barbuda", ""}, {"SA", "Saudi Arabia", "Arábia Saudita", ""},
    {"DZ", "Algeria", "Argélia", ""}, {"AR", "Argentina", "Argentina", ""},
    {"AM", "Armenia", "Armênia", ""}, {"AW", "Aruba", "Aruba", ""},
    {"AU", "Australia", "Austrália", ""}, {"AT", "Austria", "Áustria", ""},
    {"AZ", "Azerbaijan", "Azerbaijão", ""}, {"BS", "Bahamas", "Bahamas", ""},
    {"BH", "Bahrain", "Bahrein", ""}, {"BD", "Bangladesh", "Bangladesh", ""},
    {"BB", "Barbados", "Barbados", ""}, {"BY", "Belarus", "Belarus", "bielorrussia"},
    {"BE", "Belgium", "Bélgica", ""}, {"BZ", "Belize", "Belize", ""},
    {"BJ", "Benin", "Benin", ""}, {"BM", "Bermuda", "Bermudas", ""},
    {"BO", "Bolivia", "Bolívia", ""}, {"BA", "Bosnia and Herzegovina", "Bósnia e Herzegovina", "bosnia"},
    {"BW", "Botswana", "Botsuana", ""}, {"BR", "Brazil", "Brasil", ""},
    {"BN", "Brunei", "Brunei", ""}, {"BG", "Bulgaria", "Bulgária", ""},
    {"BF", "Burkina Faso", "Burkina Faso", ""}, {"BI", "Burundi", "Burundi", ""},
    {"BT", "Bhutan", "Butão", ""}, {"CV", "Cape Verde", "Cabo Verde", ""},
    {"CM", "Cameroon", "Camarões", ""}, {"KH", "Cambodia", "Camboja", ""},
    {"CA", "Canada", "Canadá", ""}, {"QA", "Qatar", "Catar", ""},
    {"KZ", "Kazakhstan", "Cazaquistão", ""}, {"TD", "Chad", "Chade", ""},
    {"CL", "Chile", "Chile", ""}, {"CN", "China", "China", ""},
    {"CY", "Cyprus", "Chipre", ""}, {"CO", "Colombia", "Colômbia", ""},
    {"KM", "Comoros", "Comores", ""}, {"CG", "Congo", "Congo", ""},
    {"CD", "Democratic Republic of the Congo", "República Democrática do Congo", ""},
    {"KP", "North Korea", "Coreia do Norte", ""}, {"KR", "South Korea", "Coreia do Sul", "coreia korea"},
    {"CI", "Côte d'Ivoire", "Costa do Marfim", "ivory coast"}, {"CR", "Costa Rica", "Costa Rica", ""},
    {"HR", "Croatia", "Croácia", ""}, {"CU", "Cuba", "Cuba", ""},
    {"CW", "Curaçao", "Curaçao", ""}, {"DK", "Denmark", "Dinamarca", ""},
    {"DJ", "Djibouti", "Djibuti", ""}, {"DM", "Dominica", "Dominica", ""},
    {"EG", "Egypt", "Egito", ""}, {"SV", "El Salvador", "El Salvador", ""},
    {"AE", "United Arab Emirates", "Emirados Árabes Unidos", "emirados"}, {"EC", "Ecuador", "Equador", ""},
    {"ER", "Eritrea", "Eritreia", ""}, {"SK", "Slovakia", "Eslováquia", ""},
    {"SI", "Slovenia", "Eslovênia", ""}, {"ES", "Spain", "Espanha", ""},
    {"US", "United States", "Estados Unidos", "eua usa america estados unidos da america"},
    {"EE", "Estonia", "Estônia", ""}, {"SZ", "Eswatini", "Essuatíni", "suazilandia swaziland"},
    {"ET", "Ethiopia", "Etiópia", ""}, {"FJ", "Fiji", "Fiji", ""},
    {"PH", "Philippines", "Filipinas", ""}, {"FI", "Finland", "Finlândia", ""},
    {"FR", "France", "França", ""}, {"GA", "Gabon", "Gabão", ""},
    {"GM", "Gambia", "Gâmbia", ""}, {"GH", "Ghana", "Gana", ""},
    {"GE", "Georgia", "Geórgia", ""}, {"GI", "Gibraltar", "Gibraltar", ""},
    {"GD", "Grenada", "Granada", ""}, {"GR", "Greece", "Grécia", ""},
    {"GL", "Greenland", "Groenlândia", ""}, {"GP", "Guadeloupe", "Guadalupe", ""},
    {"GU", "Guam", "Guam", ""}, {"GT", "Guatemala", "Guatemala", ""},
    {"GY", "Guyana", "Guiana", ""}, {"GF", "French Guiana", "Guiana Francesa", ""},
    {"GN", "Guinea", "Guiné", ""}, {"GQ", "Equatorial Guinea", "Guiné Equatorial", ""},
    {"GW", "Guinea-Bissau", "Guiné-Bissau", ""}, {"HT", "Haiti", "Haiti", ""},
    {"NL", "Netherlands", "Países Baixos", "holanda holland"}, {"HN", "Honduras", "Honduras", ""},
    {"HK", "Hong Kong", "Hong Kong", ""}, {"HU", "Hungary", "Hungria", ""},
    {"YE", "Yemen", "Iêmen", ""}, {"IN", "India", "Índia", ""},
    {"ID", "Indonesia", "Indonésia", ""}, {"IQ", "Iraq", "Iraque", ""},
    {"IR", "Iran", "Irã", ""}, {"IE", "Ireland", "Irlanda", ""},
    {"IS", "Iceland", "Islândia", ""}, {"IL", "Israel", "Israel", ""},
    {"IT", "Italy", "Itália", ""}, {"JM", "Jamaica", "Jamaica", ""},
    {"JP", "Japan", "Japão", ""}, {"JO", "Jordan", "Jordânia", ""},
    {"XK", "Kosovo", "Kosovo", ""}, {"KW", "Kuwait", "Kuwait", ""},
    {"LA", "Laos", "Laos", ""}, {"LS", "Lesotho", "Lesoto", ""},
    {"LV", "Latvia", "Letônia", ""}, {"LB", "Lebanon", "Líbano", ""},
    {"LR", "Liberia", "Libéria", ""}, {"LY", "Libya", "Líbia", ""},
    {"LI", "Liechtenstein", "Liechtenstein", ""}, {"LT", "Lithuania", "Lituânia", ""},
    {"LU", "Luxembourg", "Luxemburgo", ""}, {"MO", "Macao", "Macau", ""},
    {"MK", "North Macedonia", "Macedônia do Norte", "macedonia"}, {"MG", "Madagascar", "Madagascar", ""},
    {"MY", "Malaysia", "Malásia", ""}, {"MW", "Malawi", "Malawi", ""},
    {"MV", "Maldives", "Maldivas", ""}, {"ML", "Mali", "Mali", ""},
    {"MT", "Malta", "Malta", ""}, {"MA", "Morocco", "Marrocos", ""},
    {"MQ", "Martinique", "Martinica", ""}, {"MU", "Mauritius", "Maurício", ""},
    {"MR", "Mauritania", "Mauritânia", ""}, {"MX", "Mexico", "México", ""},
    {"MM", "Myanmar", "Mianmar", "birmania burma"}, {"MZ", "Mozambique", "Moçambique", ""},
    {"MD", "Moldova", "Moldávia", ""}, {"MC", "Monaco", "Mônaco", ""},
    {"MN", "Mongolia", "Mongólia", ""}, {"ME", "Montenegro", "Montenegro", ""},
    {"NA", "Namibia", "Namíbia", ""}, {"NP", "Nepal", "Nepal", ""},
    {"NI", "Nicaragua", "Nicarágua", ""}, {"NE", "Niger", "Níger", ""},
    {"NG", "Nigeria", "Nigéria", ""}, {"NO", "Norway", "Noruega", ""},
    {"NC", "New Caledonia", "Nova Caledônia", ""}, {"NZ", "New Zealand", "Nova Zelândia", ""},
    {"OM", "Oman", "Omã", ""}, {"PA", "Panama", "Panamá", ""},
    {"PG", "Papua New Guinea", "Papua-Nova Guiné", ""}, {"PK", "Pakistan", "Paquistão", ""},
    {"PY", "Paraguay", "Paraguai", ""}, {"PE", "Peru", "Peru", ""},
    {"PF", "French Polynesia", "Polinésia Francesa", ""}, {"PL", "Poland", "Polônia", ""},
    {"PR", "Puerto Rico", "Porto Rico", ""}, {"PT", "Portugal", "Portugal", ""},
    {"KE", "Kenya", "Quênia", ""}, {"KG", "Kyrgyzstan", "Quirguistão", ""},
    {"GB", "United Kingdom", "Reino Unido", "uk gra bretanha great britain inglaterra england escocia scotland pais de gales wales irlanda do norte northern ireland"},
    {"CF", "Central African Republic", "República Centro-Africana", ""},
    {"CZ", "Czechia", "Tchéquia", "czech republic republica tcheca"},
    {"DO", "Dominican Republic", "República Dominicana", ""}, {"RE", "Réunion", "Reunião", ""},
    {"RO", "Romania", "Romênia", ""}, {"RW", "Rwanda", "Ruanda", ""},
    {"RU", "Russia", "Rússia", ""}, {"WS", "Samoa", "Samoa", ""},
    {"LC", "Saint Lucia", "Santa Lúcia", ""}, {"KN", "Saint Kitts and Nevis", "São Cristóvão e Névis", ""},
    {"SM", "San Marino", "San Marino", ""}, {"ST", "Sao Tome and Principe", "São Tomé e Príncipe", ""},
    {"VC", "Saint Vincent and the Grenadines", "São Vicente e Granadinas", ""},
    {"SN", "Senegal", "Senegal", ""}, {"SL", "Sierra Leone", "Serra Leoa", ""},
    {"RS", "Serbia", "Sérvia", ""}, {"SG", "Singapore", "Singapura", ""},
    {"SY", "Syria", "Síria", ""}, {"SO", "Somalia", "Somália", ""},
    {"LK", "Sri Lanka", "Sri Lanka", ""}, {"SD", "Sudan", "Sudão", ""},
    {"SS", "South Sudan", "Sudão do Sul", ""}, {"SE", "Sweden", "Suécia", ""},
    {"CH", "Switzerland", "Suíça", ""}, {"SR", "Suriname", "Suriname", ""},
    {"TH", "Thailand", "Tailândia", ""}, {"TW", "Taiwan", "Taiwan", ""},
    {"TJ", "Tajikistan", "Tajiquistão", ""}, {"TZ", "Tanzania", "Tanzânia", ""},
    {"TL", "Timor-Leste", "Timor-Leste", "east timor"}, {"TG", "Togo", "Togo", ""},
    {"TO", "Tonga", "Tonga", ""}, {"TT", "Trinidad and Tobago", "Trinidad e Tobago", ""},
    {"TN", "Tunisia", "Tunísia", ""}, {"TM", "Turkmenistan", "Turcomenistão", ""},
    {"TR", "Turkey", "Turquia", "turkiye"}, {"UA", "Ukraine", "Ucrânia", ""},
    {"UG", "Uganda", "Uganda", ""}, {"UY", "Uruguay", "Uruguai", ""},
    {"UZ", "Uzbekistan", "Uzbequistão", ""}, {"VE", "Venezuela", "Venezuela", ""},
    {"VN", "Vietnam", "Vietnã", ""}, {"ZM", "Zambia", "Zâmbia", ""},
    {"ZW", "Zimbabwe", "Zimbábue", ""}, {"PS", "Palestine", "Palestina", ""},
    {"FO", "Faroe Islands", "Ilhas Faroé", ""}, {"IM", "Isle of Man", "Ilha de Man", ""},
    {"VA", "Vatican City", "Vaticano", ""}, {"XW", "[Worldwide]", "Mundo", ""},
    {"XE", "Europe", "Europa", ""},
};

// Cidades que costumam ser digitadas em português; o MusicBrainz grava em inglês.
constexpr std::pair<std::string_view, std::string_view> kCityAliases[] = {
    {"new york", "nova york nova iorque nyc"}, {"london", "londres"}, {"tokyo", "toquio"},
    {"moscow", "moscou"}, {"munich", "munique"}, {"cologne", "colonia"}, {"vienna", "viena"},
    {"rome", "roma"}, {"milan", "milao"}, {"lisbon", "lisboa"}, {"seville", "sevilha"},
    {"copenhagen", "copenhague"}, {"stockholm", "estocolmo"}, {"edinburgh", "edimburgo"},
    {"geneva", "genebra"}, {"brussels", "bruxelas"}, {"warsaw", "varsovia"}, {"prague", "praga"},
    {"athens", "atenas"}, {"beijing", "pequim"}, {"saint petersburg", "sao petersburgo"},
    {"mexico city", "cidade do mexico"}, {"philadelphia", "filadelfia"},
    {"new orleans", "nova orleans"}, {"florence", "florenca"}, {"venice", "veneza"},
    {"naples", "napoles"}, {"turin", "turim"}, {"hamburg", "hamburgo"}, {"berlin", "berlim"},
    {"gothenburg", "gotemburgo"}, {"seoul", "seul"},
    {"san francisco", "sao francisco"}, {"dublin", "dublim"}, {"cape town", "cidade do cabo"},
};

void append(std::string &out, std::string_view text) {
  for (char c : text) {
    if (c == ' ') {
      if (!out.empty() && out.back() != ' ') out.push_back(' ');
    } else out.push_back(c);
  }
}

std::uint32_t decode(std::string_view s, std::size_t &i) {
  const auto b = static_cast<unsigned char>(s[i]);
  auto tail = [&](int n, std::uint32_t lead) -> std::uint32_t {
    std::uint32_t cp = lead;
    for (int k = 1; k <= n; ++k) {
      if (i + k >= s.size()) { i = s.size(); return 0xFFFD; }
      const auto c = static_cast<unsigned char>(s[i + k]);
      if ((c & 0xC0) != 0x80) { i += k; return 0xFFFD; }
      cp = (cp << 6) | (c & 0x3F);
    }
    i += n + 1;
    return cp;
  };
  if (b < 0x80) { ++i; return b; }
  if ((b & 0xE0) == 0xC0) return tail(1, b & 0x1F);
  if ((b & 0xF0) == 0xE0) return tail(2, b & 0x0F);
  if ((b & 0xF8) == 0xF0) return tail(3, b & 0x07);
  ++i;
  return 0xFFFD;
}

void encode(std::string &out, std::uint32_t cp) {
  if (cp < 0x800) {
    out.push_back(char(0xC0 | (cp >> 6)));
    out.push_back(char(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(char(0xE0 | (cp >> 12)));
    out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(char(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(char(0xF0 | (cp >> 18)));
    out.push_back(char(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(char(0x80 | (cp & 0x3F)));
  }
}

std::string compact(const std::string &folded) {
  std::string out;
  out.reserve(folded.size());
  for (char c : folded)
    if (c != ' ') out.push_back(c);
  return out;
}

std::vector<std::string> words(const std::string &folded) {
  std::vector<std::string> out;
  std::size_t start = 0;
  while (start < folded.size()) {
    const auto end = folded.find(' ', start);
    const auto stop = end == std::string::npos ? folded.size() : end;
    if (stop > start) out.emplace_back(folded.substr(start, stop - start));
    start = stop + 1;
  }
  return out;
}

const Country *findCountry(std::string_view codeOrName) {
  if (codeOrName.size() == 2) {
    const char a = char(std::toupper(static_cast<unsigned char>(codeOrName[0])));
    const char b = char(std::toupper(static_cast<unsigned char>(codeOrName[1])));
    for (const auto &c : kCountries)
      if (c.code[0] == a && c.code[1] == b) return &c;
    return nullptr;
  }
  const auto key = fold(codeOrName);
  if (key.empty()) return nullptr;
  // Nomes normalizados uma vez só (o índice é refeito a cada mudança da fila).
  static const auto names = [] {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto &c : kCountries) out.emplace_back(fold(c.en), fold(c.pt));
    return out;
  }();
  for (std::size_t k = 0; k < names.size(); ++k)
    if (names[k].first == key || names[k].second == key) return &kCountries[k];
  return nullptr;
}

std::string countryField(const std::string &raw) {
  std::string out;
  std::size_t start = 0;
  // Um ou mais países separados por ';'.
  while (start <= raw.size()) {
    const auto end = raw.find(';', start);
    const std::string_view part(raw.data() + start, (end == std::string::npos ? raw.size() : end) - start);
    if (const auto *c = findCountry(part)) {
      append(out, fold(c->en)); out.push_back(' ');
      append(out, fold(c->pt)); out.push_back(' ');
      append(out, fold(c->aliases)); out.push_back(' ');
    } else {
      append(out, fold(part)); out.push_back(' ');
    }
    if (end == std::string::npos) break;
    start = end + 1;
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

std::string cityField(const std::string &raw) {
  std::string out = fold(raw);
  for (const auto &[en, pt] : kCityAliases) {
    const std::string key(en);
    const auto at = out.find(key);
    const bool whole = at != std::string::npos && (at == 0 || out[at - 1] == ' ') &&
                       (at + key.size() == out.size() || out[at + key.size()] == ' ');
    if (whole) { out.push_back(' '); out.append(pt); }
  }
  return out;
}

} // namespace

std::string fold(std::string_view utf8) {
  std::string out;
  out.reserve(utf8.size());
  bool space = true;
  auto put = [&](std::string_view piece) {
    if (piece.empty()) {
      if (!space) { out.push_back(' '); space = true; }
      return;
    }
    out.append(piece);
    space = false;
  };
  std::size_t i = 0;
  while (i < utf8.size()) {
    const std::uint32_t cp = decode(utf8, i);
    if (cp < 0x80) {
      const char c = char(cp);
      if (c >= 'A' && c <= 'Z') { const char lower = char(c - 'A' + 'a'); put(std::string_view(&lower, 1)); }
      else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) put(std::string_view(&c, 1));
      else put({});
    } else if (cp >= 0xC0 && cp <= 0xFF) {
      put(kLatin1[cp - 0xC0]);
    } else if (cp >= 0x100 && cp <= 0x17F) {
      put(kLatinExtendedA.substr(cp - 0x100, 1));
    } else if (cp < 0xC0 || (cp >= 0x2000 && cp <= 0x206F) || cp == 0xFFFD || cp == 0x3000) {
      put({}); // espaços, aspas, travessões e símbolos
    } else {
      std::string piece;
      // Grego e cirílico em minúsculas; outros alfabetos ficam como estão.
      std::uint32_t lower = cp;
      if (cp >= 0x391 && cp <= 0x3A9) lower = cp + 0x20;
      else if (cp >= 0x410 && cp <= 0x42F) lower = cp + 0x20;
      else if (cp >= 0x400 && cp <= 0x40F) lower = cp + 0x50;
      encode(piece, lower);
      put(piece);
    }
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

std::string countryNamePt(std::string_view codeOrName) {
  const auto *c = findCountry(codeOrName);
  return c ? std::string(c->pt) : std::string();
}

void SearchIndex::reset(const std::vector<SearchEntry> &entries) {
  rows_.clear();
  rows_.reserve(entries.size());
  for (const auto &e : entries) {
    Row row;
    row.field[0] = fold(e.title);
    row.field[1] = fold(e.artists);
    row.field[2] = fold(e.album);
    row.field[3] = fold(e.genres);
    row.field[4] = cityField(e.city);
    row.field[5] = countryField(e.country);
    for (int k = 0; k < 6; ++k) row.compact[k] = compact(row.field[k]);
    rows_.push_back(std::move(row));
  }
}

std::vector<SearchHit> SearchIndex::search(std::string_view query, std::size_t limit) const {
  std::vector<SearchHit> hits;
  const std::string phrase = fold(query);
  if (phrase.empty()) return hits;
  const std::string tight = compact(phrase);
  const auto tokens = words(phrase);
  for (std::size_t r = 0; r < rows_.size() && hits.size() < limit; ++r) {
    const Row &row = rows_[r];
    int fields = 0;
    for (int k = 0; k < 6; ++k)
      if (row.field[k].find(phrase) != std::string::npos ||
          (tight.size() >= 3 && row.compact[k].find(tight) != std::string::npos))
        fields |= 1 << k;
    if (!fields && tokens.size() > 1) {
      bool all = true;
      int found = 0;
      for (const auto &token : tokens) {
        int here = 0;
        for (int k = 0; k < 6; ++k)
          if (row.field[k].find(token) != std::string::npos) here |= 1 << k;
        if (!here) { all = false; break; }
        found |= here;
      }
      if (all) fields = found;
    }
    if (fields) hits.push_back({int(r), fields});
  }
  return hits;
}

} // namespace tonal::queue
