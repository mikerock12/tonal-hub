#include "GenreNormalizer.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <unordered_map>
#include <unordered_set>

namespace tonal::data {
namespace {

struct TaxonomyEntry {
  const char *id;
  const char *label;
  const char *parentId;
};

constexpr std::array<TaxonomyEntry, 76> kTaxonomy{{
    {"rock", "Rock", ""},
    {"alternative-rock", "Rock alternativo", "rock"},
    {"indie-rock", "Indie rock", "alternative-rock"},
    {"punk-rock", "Punk rock", "rock"},
    {"pop-punk", "Pop punk", "punk-rock"},
    {"post-punk", "Pós-punk", "punk-rock"},
    {"hardcore", "Hardcore", "punk-rock"},
    {"power-pop", "Power pop", "rock"},
    {"hard-rock", "Hard rock", "rock"},
    {"classic-rock", "Rock clássico", "rock"},
    {"progressive-rock", "Rock progressivo", "rock"},
    {"post-rock", "Post-rock", "rock"},
    {"grunge", "Grunge", "alternative-rock"},
    {"shoegaze", "Shoegaze", "alternative-rock"},
    {"garage-rock", "Garage rock", "rock"},
    {"psychedelic-rock", "Rock psicodélico", "rock"},
    {"surf-rock", "Surf rock", "rock"},
    {"gothic-rock", "Rock gótico", "post-punk"},
    {"emo", "Emo", "punk-rock"},
    {"new-wave", "New wave", "rock"},
    {"darkwave", "Darkwave", "new-wave"},
    {"industrial", "Industrial", "electronic"},
    {"metal", "Metal", ""},
    {"heavy-metal", "Heavy metal", "metal"},
    {"thrash-metal", "Thrash metal", "metal"},
    {"death-metal", "Death metal", "metal"},
    {"black-metal", "Black metal", "metal"},
    {"nu-metal", "Nu metal", "metal"},
    {"metalcore", "Metalcore", "metal"},
    {"doom-metal", "Doom metal", "metal"},
    {"power-metal", "Power metal", "metal"},
    {"pop", "Pop", ""},
    {"indie-pop", "Indie pop", "pop"},
    {"synth-pop", "Synth-pop", "pop"},
    {"dream-pop", "Dream pop", "indie-pop"},
    {"electropop", "Electropop", "pop"},
    {"art-pop", "Art pop", "pop"},
    {"k-pop", "K-pop", "pop"},
    {"j-pop", "J-pop", "pop"},
    {"mpb", "MPB", ""},
    {"bossa-nova", "Bossa nova", "mpb"},
    {"samba", "Samba", ""},
    {"pagode", "Pagode", "samba"},
    {"sertanejo", "Sertanejo", ""},
    {"forro", "Forró", ""},
    {"funk-carioca", "Funk brasileiro", ""},
    {"hip-hop", "Hip-hop", ""},
    {"rap", "Rap", "hip-hop"},
    {"trap", "Trap", "hip-hop"},
    {"r-and-b", "R&B", ""},
    {"soul", "Soul", ""},
    {"funk", "Funk", ""},
    {"disco", "Disco", ""},
    {"jazz", "Jazz", ""},
    {"blues", "Blues", ""},
    {"folk", "Folk", ""},
    {"indie-folk", "Indie folk", "folk"},
    {"country", "Country", ""},
    {"electronic", "Eletrônica", ""},
    {"house", "House", "electronic"},
    {"techno", "Techno", "electronic"},
    {"trance", "Trance", "electronic"},
    {"drum-and-bass", "Drum & bass", "electronic"},
    {"dubstep", "Dubstep", "electronic"},
    {"ambient", "Ambiente", "electronic"},
    {"lo-fi", "Lo-fi", "electronic"},
    {"2-step-garage", "2-step garage", "electronic"},
    {"8-bit", "8-bit", "electronic"},
    {"classical", "Clássica", ""},
    {"reggae", "Reggae", ""},
    {"ska", "Ska", ""},
    {"2-tone", "2 Tone", "ska"},
    {"latin", "Latina", ""},
    {"reggaeton", "Reggaeton", "latin"},
    {"gospel", "Gospel", ""},
    {"soundtrack", "Trilha sonora", ""},
}};

const std::unordered_map<std::string, size_t> &aliasIndex() {
  static const std::unordered_map<std::string, size_t> map = [] {
    std::unordered_map<std::string, size_t> m;
    auto bind = [&](const char *alias, const char *targetId) {
      for (size_t i = 0; i < kTaxonomy.size(); ++i) {
        if (std::string_view(kTaxonomy[i].id) == targetId) {
          m[foldGenreKey(alias)] = i;
          return;
        }
      }
    };
    for (size_t i = 0; i < kTaxonomy.size(); ++i) {
      m[foldGenreKey(kTaxonomy[i].id)] = i;
      m[foldGenreKey(kTaxonomy[i].label)] = i;
    }
    bind("alt rock", "alternative-rock");
    bind("alt-rock", "alternative-rock");
    bind("alternative", "alternative-rock");
    bind("alternative rock", "alternative-rock");
    bind("rock alternativo", "alternative-rock");
    bind("indie rock", "indie-rock");
    bind("indie", "indie-rock");
    bind("punk", "punk-rock");
    bind("punk rock", "punk-rock");
    bind("pop punk", "pop-punk");
    bind("pop-punk", "pop-punk");
    bind("skate punk", "punk-rock");
    bind("post punk", "post-punk");
    bind("post-punk", "post-punk");
    bind("pos-punk", "post-punk");
    bind("hardcore punk", "hardcore");
    bind("power pop", "power-pop");
    bind("power-pop", "power-pop");
    bind("hard rock", "hard-rock");
    bind("classic rock", "classic-rock");
    bind("rock classico", "classic-rock");
    bind("prog rock", "progressive-rock");
    bind("progressive rock", "progressive-rock");
    bind("rock progressivo", "progressive-rock");
    bind("post rock", "post-rock");
    bind("post-rock", "post-rock");
    bind("garage rock", "garage-rock");
    bind("garage", "garage-rock");
    bind("psychedelic rock", "psychedelic-rock");
    bind("psych rock", "psychedelic-rock");
    bind("surf rock", "surf-rock");
    bind("goth rock", "gothic-rock");
    bind("gothic rock", "gothic-rock");
    bind("goth", "gothic-rock");
    bind("new wave", "new-wave");
    bind("industrial rock", "industrial");
    bind("industrial metal", "industrial");
    bind("heavy metal", "heavy-metal");
    bind("thrash", "thrash-metal");
    bind("thrash metal", "thrash-metal");
    bind("death metal", "death-metal");
    bind("black metal", "black-metal");
    bind("nu metal", "nu-metal");
    bind("nu-metal", "nu-metal");
    bind("doom metal", "doom-metal");
    bind("power metal", "power-metal");
    bind("indie pop", "indie-pop");
    bind("synthpop", "synth-pop");
    bind("synth pop", "synth-pop");
    bind("synth-pop", "synth-pop");
    bind("dream pop", "dream-pop");
    bind("art pop", "art-pop");
    bind("kpop", "k-pop");
    bind("k-pop", "k-pop");
    bind("jpop", "j-pop");
    bind("j-pop", "j-pop");
    bind("musica popular brasileira", "mpb");
    bind("bossa nova", "bossa-nova");
    bind("forro", "forro");
    bind("funk brasileiro", "funk-carioca");
    bind("funk carioca", "funk-carioca");
    bind("hip hop", "hip-hop");
    bind("hip-hop", "hip-hop");
    bind("hiphop", "hip-hop");
    bind("r&b", "r-and-b");
    bind("rnb", "r-and-b");
    bind("rhythm and blues", "r-and-b");
    bind("rhythm & blues", "r-and-b");
    bind("neo soul", "soul");
    bind("neo-soul", "soul");
    bind("indie folk", "indie-folk");
    bind("folk rock", "folk");
    bind("eletronica", "electronic");
    bind("electronica", "electronic");
    bind("edm", "electronic");
    bind("electro", "electronic");
    bind("deep house", "house");
    bind("tech house", "house");
    bind("drum and bass", "drum-and-bass");
    bind("drum & bass", "drum-and-bass");
    bind("dnb", "drum-and-bass");
    bind("d&b", "drum-and-bass");
    bind("lofi", "lo-fi");
    bind("lo fi", "lo-fi");
    bind("lo-fi", "lo-fi");
    bind("2-step", "2-step-garage");
    bind("2 step", "2-step-garage");
    bind("2 step garage", "2-step-garage");
    bind("2-step garage", "2-step-garage");
    bind("uk garage", "2-step-garage");
    bind("8 bit", "8-bit");
    bind("8-bit", "8-bit");
    bind("chiptune", "8-bit");
    bind("classic", "classical");
    bind("classica", "classical");
    bind("musica classica", "classical");
    bind("2 tone", "2-tone");
    bind("2-tone", "2-tone");
    bind("two tone", "2-tone");
    bind("two-tone", "2-tone");
    bind("ska punk", "ska");
    bind("musica latina", "latin");
    bind("ost", "soundtrack");
    bind("score", "soundtrack");
    bind("film score", "soundtrack");
    bind("trilha sonora", "soundtrack");
    return m;
  }();
  return map;
}

const std::unordered_set<std::string> &nonMusicalTags() {
  static const std::unordered_set<std::string> tags{
      "null",           "undefined",      "nan",           "none",          "unknown",
      "n/a",            "na",             "misc",          "other",         "various",
      "various artists","desconhecido",   "nao informado", "sem genero",    "metadados pendentes",
      "seen live",      "favorite",       "favorites",     "favourite",     "favourites",
      "my favorite",    "my favorites",   "loved",         "love",          "liked",
      "awesome",        "amazing",        "great",         "good",          "cool",
      "best",           "spotify",        "itunes",        "apple music",   "youtube",
      "bandcamp",       "discogs",        "musicbrainz",   "rateyourmusic", "under 2000 listeners",
      "check out",      "to listen",      "music",         "songs",         "my music",
      "american",       "british",        "english",       "brazilian",     "canadian",
      "german",         "french",         "japanese",      "swedish",       "australian",
      "spanish",        "italian",        "mexican",       "irish",         "scottish",
      "usa",            "uk",             "brazil",        "brasil",        "female vocalists",
      "male vocalists", "female fronted", "band",          "bands",         "artist",
      "artists",        "singer",         "album",         "albums",        "single",
      "ep",             "compilation",    "live",          "cd",            "vinyl",
      "mp3",            "flac",           "fixme",         "todo",          "test",
      "bootleg",        "unofficial",     "demo",          "official",      "2000s",
      "1990s",          "1980s",          "1970s",         "1960s",         "2010s",
      "2020s",          "90s",            "80s",           "70s",           "00s",
  };
  return tags;
}

bool decodeUtf8(std::string_view s, size_t &i, uint32_t &cp) {
  const auto b0 = static_cast<unsigned char>(s[i]);
  if (b0 < 0x80) {
    cp = b0;
    ++i;
    return true;
  }
  if ((b0 & 0xE0) == 0xC0 && i + 1 < s.size()) {
    const auto b1 = static_cast<unsigned char>(s[i + 1]);
    if ((b1 & 0xC0) == 0x80) {
      cp = ((b0 & 0x1F) << 6) | (b1 & 0x3F);
      i += 2;
      return true;
    }
  }
  if ((b0 & 0xF0) == 0xE0 && i + 2 < s.size()) {
    const auto b1 = static_cast<unsigned char>(s[i + 1]);
    const auto b2 = static_cast<unsigned char>(s[i + 2]);
    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
      cp = ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
      i += 3;
      return true;
    }
  }
  if ((b0 & 0xF8) == 0xF0 && i + 3 < s.size()) {
    const auto b1 = static_cast<unsigned char>(s[i + 1]);
    const auto b2 = static_cast<unsigned char>(s[i + 2]);
    const auto b3 = static_cast<unsigned char>(s[i + 3]);
    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
      cp = ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F);
      i += 4;
      return true;
    }
  }
  cp = 0xFFFD;
  ++i;
  return false;
}

char foldLatinCodepoint(uint32_t cp) {
  if (cp >= 0xFF01 && cp <= 0xFF5E) // Fullwidth ASCII NFKC fold
    cp = cp - 0xFF01 + 0x21;
  if (cp == 0x3000 || cp == 0x00A0)
    return ' ';
  if (cp == 0x2010 || cp == 0x2011 || cp == 0x2012 || cp == 0x2013 || cp == 0x2014 || cp == 0x2212)
    return '-';
  if (cp < 0x80)
    return static_cast<char>(std::tolower(static_cast<unsigned char>(cp)));
  switch (cp) {
  case 0x00C0: case 0x00C1: case 0x00C2: case 0x00C3: case 0x00C4: case 0x00C5:
  case 0x00E0: case 0x00E1: case 0x00E2: case 0x00E3: case 0x00E4: case 0x00E5:
    return 'a';
  case 0x00C7: case 0x00E7:
    return 'c';
  case 0x00C8: case 0x00C9: case 0x00CA: case 0x00CB:
  case 0x00E8: case 0x00E9: case 0x00EA: case 0x00EB:
    return 'e';
  case 0x00CC: case 0x00CD: case 0x00CE: case 0x00CF:
  case 0x00EC: case 0x00ED: case 0x00EE: case 0x00EF:
    return 'i';
  case 0x00D1: case 0x00F1:
    return 'n';
  case 0x00D2: case 0x00D3: case 0x00D4: case 0x00D5: case 0x00D6: case 0x00D8:
  case 0x00F2: case 0x00F3: case 0x00F4: case 0x00F5: case 0x00F6: case 0x00F8:
    return 'o';
  case 0x00D9: case 0x00DA: case 0x00DB: case 0x00DC:
  case 0x00F9: case 0x00FA: case 0x00FB: case 0x00FC:
    return 'u';
  case 0x00DD: case 0x00FD: case 0x00FF:
    return 'y';
  default:
    return 0;
  }
}

bool hasControlOrJsonChars(std::string_view s) {
  for (unsigned char c : s) {
    if (c < 0x20 || c == 0x7F)
      return true;
    if (c == '{' || c == '}' || c == '[' || c == ']' || c == '<' || c == '>' || c == '"' || c == '\\')
      return true;
  }
  return false;
}

bool looksLikeUrl(std::string_view folded) {
  return folded.find("http://") != std::string_view::npos ||
         folded.find("https://") != std::string_view::npos ||
         folded.find("www.") != std::string_view::npos ||
         folded.find("://") != std::string_view::npos ||
         folded.find(".com") != std::string_view::npos ||
         folded.find(".org") != std::string_view::npos ||
         folded.find(".net") != std::string_view::npos;
}

bool looksLikeUuidOrHexId(std::string_view folded) {
  if (folded.size() == 36 && folded[8] == '-' && folded[13] == '-' && folded[18] == '-' && folded[23] == '-') {
    bool hex = true;
    for (size_t i = 0; i < folded.size(); ++i) {
      if (i == 8 || i == 13 || i == 18 || i == 23)
        continue;
      if (!std::isxdigit(static_cast<unsigned char>(folded[i])))
        hex = false;
    }
    if (hex)
      return true;
  }
  // Long purely hexadecimal token (>= 8 chars) with at least one digit (e.g. commit/catalog ID).
  if (folded.size() >= 8 && folded.find(' ') == std::string_view::npos) {
    bool allHex = true, hasDigit = false;
    for (unsigned char c : folded) {
      if (std::isdigit(c))
        hasDigit = true;
      else if (!(c >= 'a' && c <= 'f'))
        allHex = false;
    }
    if (allHex && hasDigit)
      return true;
  }
  return false;
}

bool isPurelyNumericOrPunctuation(std::string_view folded) {
  bool hasLetter = false;
  for (unsigned char c : folded) {
    if (std::isalpha(c) || c >= 0x80) {
      hasLetter = true;
      break;
    }
  }
  return !hasLetter;
}

std::string slugify(std::string_view folded) {
  std::string out;
  out.reserve(folded.size());
  bool prevDash = true;
  for (unsigned char c : folded) {
    if (std::isalnum(c)) {
      out.push_back(static_cast<char>(c));
      prevDash = false;
    } else if (c == '&') {
      if (!prevDash && !out.empty())
        out.push_back('-');
      out += "and-";
      prevDash = true;
    } else if (!prevDash) {
      out.push_back('-');
      prevDash = true;
    }
  }
  while (!out.empty() && out.back() == '-')
    out.pop_back();
  return out;
}

std::string cleanDisplayLabel(std::string_view raw) {
  std::string trimmed;
  size_t start = 0;
  while (start < raw.size() && std::isspace(static_cast<unsigned char>(raw[start])))
    ++start;
  size_t end = raw.size();
  while (end > start && std::isspace(static_cast<unsigned char>(raw[end - 1])))
    --end;
  bool prevSpace = false;
  for (size_t i = start; i < end; ++i) {
    unsigned char c = static_cast<unsigned char>(raw[i]);
    if (std::isspace(c)) {
      if (!prevSpace) {
        trimmed.push_back(' ');
        prevSpace = true;
      }
    } else {
      trimmed.push_back(static_cast<char>(c));
      prevSpace = false;
    }
  }
  if (!trimmed.empty() && std::islower(static_cast<unsigned char>(trimmed[0])))
    trimmed[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(trimmed[0])));
  return trimmed;
}

std::vector<std::string> splitLegacy(std::string_view raw) {
  std::vector<std::string> parts;
  std::string current;
  size_t i = 0;
  while (i < raw.size()) {
    const unsigned char c = static_cast<unsigned char>(raw[i]);
    // UTF-8 bullet "•" (0xE2 0x80 0xA2)
    if (c == 0xE2 && i + 2 < raw.size() && static_cast<unsigned char>(raw[i + 1]) == 0x80 &&
        static_cast<unsigned char>(raw[i + 2]) == 0xA2) {
      if (!current.empty()) {
        parts.push_back(current);
        current.clear();
      }
      i += 3;
      continue;
    }
    if (c == ',' || c == ';' || c == '|' || c == '\n' || c == '\r') {
      if (!current.empty()) {
        parts.push_back(current);
        current.clear();
      }
      ++i;
      continue;
    }
    current.push_back(static_cast<char>(c));
    ++i;
  }
  if (!current.empty())
    parts.push_back(current);
  return parts;
}

} // namespace

std::string_view genreStatusId(GenreStatus status) {
  switch (status) {
  case GenreStatus::Valid: return "valid";
  case GenreStatus::Invalid: return "invalid";
  case GenreStatus::Ambiguous: return "ambiguous";
  default: return "unknown";
  }
}

GenreStatus genreStatusFromId(std::string_view id) {
  if (id == "valid") return GenreStatus::Valid;
  if (id == "invalid") return GenreStatus::Invalid;
  if (id == "ambiguous") return GenreStatus::Ambiguous;
  return GenreStatus::Unknown;
}

std::string foldGenreKey(std::string_view raw) {
  std::string out;
  out.reserve(raw.size());
  bool prevSpace = true;
  for (size_t i = 0; i < raw.size();) {
    uint32_t cp = 0;
    const size_t before = i;
    decodeUtf8(raw, i, cp);
    if (cp >= 0x0300 && cp <= 0x036F) // Combining diacritical mark
      continue;
    char folded = foldLatinCodepoint(cp);
    if (folded != 0) {
      if (std::isspace(static_cast<unsigned char>(folded))) {
        if (!prevSpace) {
          out.push_back(' ');
          prevSpace = true;
        }
      } else {
        out.push_back(folded);
        prevSpace = false;
      }
    } else if (cp != 0xFFFD) {
      // Preserve non-Latin UTF-8 letters verbatim (e.g. Japanese/Cyrillic genres).
      out.append(raw.substr(before, i - before));
      prevSpace = false;
    }
  }
  while (!out.empty() && out.back() == ' ')
    out.pop_back();
  return out;
}

bool normalizeSingleGenre(std::string_view raw, CanonicalGenre &out, std::string *rejectReason,
                          std::string_view source, std::string_view scope, std::string_view confidence) {
  auto reject = [&](const char *reason) {
    if (rejectReason)
      *rejectReason = reason;
    return false;
  };
  if (raw.empty())
    return reject("empty");
  if (hasControlOrJsonChars(raw))
    return reject("control-or-markup");
  std::string folded = foldGenreKey(raw);
  if (folded.empty())
    return reject("empty");
  if (folded.size() > 48)
    return reject("too-long");
  if (looksLikeUrl(folded))
    return reject("url");
  if (looksLikeUuidOrHexId(folded))
    return reject("id-token");
  if (isPurelyNumericOrPunctuation(folded))
    return reject("numeric-only");
  if (nonMusicalTags().count(folded) > 0)
    return reject("non-musical-tag");
  // Reject tokens with >= 5 consecutive digits (catalog numbers embedded in tag).
  int runDigits = 0;
  for (unsigned char c : folded) {
    if (std::isdigit(c)) {
      if (++runDigits >= 5)
        return reject("catalog-number");
    } else {
      runDigits = 0;
    }
  }

  out = {};
  out.source = std::string(source);
  out.scope = std::string(scope);
  out.confidence = std::string(confidence);

  const auto &aliases = aliasIndex();
  auto it = aliases.find(folded);
  if (it == aliases.end()) {
    // Also try hyphen-to-space variant (e.g., "power-pop" vs "power pop").
    std::string spaced = folded;
    std::replace(spaced.begin(), spaced.end(), '-', ' ');
    it = aliases.find(spaced);
  }
  if (it != aliases.end()) {
    const auto &entry = kTaxonomy[it->second];
    out.id = entry.id;
    out.label = entry.label;
    out.parentId = entry.parentId;
    out.recognized = true;
    return true;
  }

  // Extensible unknown textual genre: preserve valid underground genres cleanly.
  if (folded.size() < 2)
    return reject("too-short");
  out.id = slugify(folded);
  if (out.id.empty())
    return reject("invalid-slug");
  out.label = cleanDisplayLabel(raw);
  out.recognized = false;
  return true;
}

GenreParseResult normalizeGenreList(const std::vector<std::string> &tokens, std::string_view source,
                                    std::string_view scope, std::string_view confidence, size_t maxGenres) {
  GenreParseResult result;
  std::unordered_set<std::string> seen;
  bool sawAnyNonEmpty = false;
  for (const auto &token : tokens) {
    // Allow callers passing raw strings that themselves contain commas/pipes.
    for (const auto &piece : splitLegacy(token)) {
      std::string trimmed = foldGenreKey(piece);
      if (trimmed.empty())
        continue;
      sawAnyNonEmpty = true;
      CanonicalGenre g;
      std::string reason;
      if (!normalizeSingleGenre(piece, g, &reason, source, scope, confidence)) {
        result.rejectedReasons.push_back(reason);
        continue;
      }
      if (seen.insert(g.id).second && result.genres.size() < maxGenres)
        result.genres.push_back(std::move(g));
    }
  }
  if (!result.genres.empty()) {
    result.status = GenreStatus::Valid;
    for (size_t i = 0; i < result.genres.size(); ++i) {
      if (i > 0)
        result.legacyString += ", ";
      result.legacyString += result.genres[i].label;
    }
  } else if (sawAnyNonEmpty) {
    result.status = GenreStatus::Invalid;
  } else {
    result.status = GenreStatus::Unknown;
  }
  return result;
}

GenreParseResult normalizeGenreString(std::string_view raw, std::string_view source, std::string_view scope,
                                      std::string_view confidence, size_t maxGenres) {
  return normalizeGenreList(splitLegacy(raw), source, scope, confidence, maxGenres);
}

GenreParseResult extractMusicBrainzGenres(const std::vector<MusicBrainzTag> &mbGenres,
                                          const std::vector<MusicBrainzTag> &mbTags,
                                          size_t maxGenres,
                                          std::string_view confidence) {
  GenreParseResult result;
  std::unordered_set<std::string> seen;
  auto sortedCopy = [](const std::vector<MusicBrainzTag> &in) {
    std::vector<MusicBrainzTag> copy;
    copy.reserve(in.size());
    for (const auto &t : in)
      if (t.count > 0 && !t.name.empty())
        copy.push_back(t);
    std::stable_sort(copy.begin(), copy.end(),
                     [](const MusicBrainzTag &a, const MusicBrainzTag &b) { return a.count > b.count; });
    return copy;
  };

  bool sawInput = false;
  // 1. Official MusicBrainz genres[] first.
  for (const auto &item : sortedCopy(mbGenres)) {
    sawInput = true;
    CanonicalGenre g;
    std::string reason;
    if (!normalizeSingleGenre(item.name, g, &reason, "MusicBrainz", "artist", confidence)) {
      result.rejectedReasons.push_back(reason);
      continue;
    }
    if (seen.insert(g.id).second && result.genres.size() < maxGenres)
      result.genres.push_back(std::move(g));
  }

  // 2. Fallback to MusicBrainz user tags[] ONLY for recognized musical styles (never IDs or personal tags).
  if (result.genres.size() < maxGenres) {
    for (const auto &item : sortedCopy(mbTags)) {
      sawInput = true;
      CanonicalGenre g;
      std::string reason;
      if (!normalizeSingleGenre(item.name, g, &reason, "MusicBrainz", "artist", confidence)) {
        result.rejectedReasons.push_back(reason);
        continue;
      }
      if (!g.recognized) {
        result.rejectedReasons.push_back("unrecognized-mb-tag");
        continue;
      }
      if (seen.insert(g.id).second && result.genres.size() < maxGenres)
        result.genres.push_back(std::move(g));
    }
  }

  if (!result.genres.empty()) {
    result.status = GenreStatus::Valid;
    for (size_t i = 0; i < result.genres.size(); ++i) {
      if (i > 0)
        result.legacyString += ", ";
      result.legacyString += result.genres[i].label;
    }
  } else if (sawInput) {
    result.status = GenreStatus::Invalid;
  } else {
    result.status = GenreStatus::Unknown;
  }
  return result;
}

bool genreMatchesTarget(const CanonicalGenre &genre, std::string_view targetIdOrLabel) {
  CanonicalGenre target;
  if (!normalizeSingleGenre(targetIdOrLabel, target))
    return false;
  if (genre.id == target.id)
    return true;
  if (!genre.parentId.empty() && genre.parentId == target.id)
    return true;
  // Walk up taxonomy parent chain if multi-level (e.g. indie-rock -> alternative-rock -> rock).
  std::string current = genre.parentId;
  for (int depth = 0; depth < 4 && !current.empty(); ++depth) {
    if (current == target.id)
      return true;
    std::string next;
    for (const auto &entry : kTaxonomy) {
      if (std::string_view(entry.id) == current) {
        next = entry.parentId;
        break;
      }
    }
    current = next;
  }
  return false;
}

} // namespace tonal::data
