#include "lyrics/LyricsEngine.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

namespace tonal::lyrics::engine {

// ======================================================================== modos
std::string_view viewModeId(ViewMode mode) {
    switch (mode) {
    case ViewMode::Original: return "original";
    case ViewMode::Bilingual: return "bilingual";
    case ViewMode::TranslationOnly: return "translation_only";
    }
    return "original";
}
std::string_view viewModeLabel(ViewMode mode) {
    switch (mode) {
    case ViewMode::Original: return "Original";
    case ViewMode::Bilingual: return "Original + tradução";
    case ViewMode::TranslationOnly: return "Só tradução";
    }
    return "Original";
}
std::optional<ViewMode> parseViewMode(std::string_view id) {
    if (id == "original") return ViewMode::Original;
    if (id == "bilingual") return ViewMode::Bilingual;
    if (id == "translation_only") return ViewMode::TranslationOnly;
    return std::nullopt;
}
ViewMode migrateViewMode(std::string_view stored, int legacyAutoTranslate) {
    if (const auto mode = parseViewMode(stored)) return *mode;
    if (stored.empty() && legacyAutoTranslate == 1) return ViewMode::Bilingual;
    return ViewMode::Original;
}
bool modeNeedsTranslation(ViewMode mode) { return mode != ViewMode::Original; }

// ======================================================================== UTF-8 e dobra
std::u32string decodeUtf8(std::string_view s) {
    std::u32string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        std::uint32_t cp = 0xFFFD;
        std::size_t len = 1;
        if (c < 0x80) cp = c;
        else if ((c >> 5) == 0x6 && i + 1 < s.size()) { cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F); len = 2; }
        else if ((c >> 4) == 0xE && i + 2 < s.size()) { cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6) | (static_cast<unsigned char>(s[i + 2]) & 0x3F); len = 3; }
        else if ((c >> 3) == 0x1E && i + 3 < s.size()) { cp = ((c & 0x07) << 18) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12) | ((static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6) | (static_cast<unsigned char>(s[i + 3]) & 0x3F); len = 4; }
        for (std::size_t k = 1; k < len; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) { cp = 0xFFFD; len = k; break; }
        out.push_back(cp);
        i += len;
    }
    return out;
}
std::string encodeUtf8(std::u32string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char32_t c : text) json::appendUtf8(out, static_cast<std::uint32_t>(c));
    return out;
}

namespace {

bool isKana(char32_t c) { return (c >= 0x3040 && c <= 0x30FF) || (c >= 0x31F0 && c <= 0x31FF) || (c >= 0xFF66 && c <= 0xFF9F); }
bool isHan(char32_t c) { return (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0x3400 && c <= 0x4DBF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0x20000 && c <= 0x2FFFF) || c == 0x3005 || c == 0x3007; }
bool isHangul(char32_t c) { return (c >= 0xAC00 && c <= 0xD7AF) || (c >= 0x1100 && c <= 0x11FF) || (c >= 0x3130 && c <= 0x318F); }
bool isLatinLetter(char32_t c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7); }
bool isCyrillic(char32_t c) { return c >= 0x400 && c <= 0x4FF; }

char32_t foldLatin(char32_t c) {
    static const char upper[] = "AAAAAAACEEEEIIIIDNOOOOO OUUUUYTs";
    static const char lower[] = "aaaaaaaceeeeiiiidnooooo ouuuuyty";
    if (c >= 0xC0 && c <= 0xDF) { const char m = upper[c - 0xC0]; return m == ' ' ? U' ' : static_cast<char32_t>(std::tolower(static_cast<unsigned char>(m))); }
    if (c >= 0xE0 && c <= 0xFF) { const char m = lower[c - 0xE0]; return m == ' ' ? U' ' : static_cast<char32_t>(m); }
    if (c >= 0x100 && c <= 0x17F) {
        // Latin Extended-A: pares maiúscula/minúscula; base aproximada só para comparar.
        static const char base[] = "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiijjjjkkklllllllllllnnnnnnnnnooooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
        const std::size_t i = c - 0x100;
        if (i < sizeof base - 1) return static_cast<char32_t>(base[i]);
    }
    return c;
}

} // namespace

std::string foldForCompare(std::string_view text) {
    std::u32string out;
    bool space = true;
    for (char32_t c : decodeUtf8(text)) {
        if (c >= 0xFF01 && c <= 0xFF5E) c -= 0xFEE0; // largura total -> ASCII
        if (c == 0x3000) c = U' ';
        if (c >= 'A' && c <= 'Z') c += 32;
        else if (c >= 0xC0 && c <= 0x17F) c = foldLatin(c);
        else if (c >= 0x410 && c <= 0x42F) c += 32;
        else if (c >= 0x30A1 && c <= 0x30F6) c -= 0x60; // katakana -> hiragana
        const bool keep = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || isKana(c) || isHan(c) || isHangul(c) ||
                          isCyrillic(c) || (c >= 0x370 && c <= 0x3FF) || c == 0x30FC || (c > 0x24F && c < 0x2000 && !(c >= 0x2000 && c <= 0x2BFF));
        const bool symbol = (c >= 0x2000 && c <= 0x2BFF) || (c >= 0x3000 && c <= 0x303F && c != 0x3005 && c != 0x3007) || c == 0x30FB ||
                            (c >= 0x1F000 && c < 0x20000) || (c >= 0xFE30 && c <= 0xFE4F) || (c >= 0xFF5F && c <= 0xFF65);
        if (keep && !symbol) { out.push_back(c); space = false; }
        else if (!space) { out.push_back(U' '); space = true; }
    }
    while (!out.empty() && out.back() == U' ') out.pop_back();
    return encodeUtf8(out);
}

std::string compactKey(std::string_view text) {
    std::string folded = foldForCompare(text);
    folded.erase(std::remove(folded.begin(), folded.end(), ' '), folded.end());
    return folded;
}

namespace {
// Hepburn simplificado: hiragana U+3041..U+3096 (katakana já dobrado por foldForCompare).
const char *kanaRomaji(char32_t c) {
    static const char *table[] = {
        "a", "a", "i", "i", "u", "u", "e", "e", "o", "o",                       // ぁあぃいぅうぇえぉお
        "ka", "ga", "ki", "gi", "ku", "gu", "ke", "ge", "ko", "go",               // かがきぎくぐけげこご
        "sa", "za", "shi", "ji", "su", "zu", "se", "ze", "so", "zo",              // さ..ぞ
        "ta", "da", "chi", "ji", "", "tsu", "zu", "te", "de", "to", "do",        // た だ ち ぢ っ つ づ て で と ど
        "na", "ni", "nu", "ne", "no",                                            // な..の
        "ha", "ba", "pa", "hi", "bi", "pi", "fu", "bu", "pu", "he", "be", "pe", "ho", "bo", "po", // は..ぽ
        "ma", "mi", "mu", "me", "mo",                                            // ま..も
        "ya", "ya", "yu", "yu", "yo", "yo",                                      // ゃやゅゆょよ
        "ra", "ri", "ru", "re", "ro",                                            // ら..ろ
        "wa", "wa", "i", "e", "o", "n", "vu", "ka", "ke"};                       // ゎわゐゑをんゔゕゖ
    if (c < 0x3041 || c > 0x3096) return nullptr;
    return table[c - 0x3041];
}
bool smallY(char32_t c) { return c == 0x3083 || c == 0x3085 || c == 0x3087; }
bool smallVowel(char32_t c) { return c == 0x3041 || c == 0x3043 || c == 0x3045 || c == 0x3047 || c == 0x3049; }
// Vogais longas e grafias equivalentes reduzidas dos dois lados ("ou"/"oo"/"ō" -> "o").
std::string reduceVowels(std::string s) {
    std::string out;
    for (char c : s) {
        if (!out.empty() && std::strchr("aeiou", c) && (out.back() == c || (out.back() == 'o' && c == 'u')))
            continue;
        out.push_back(c);
    }
    return out;
}
} // namespace

std::string romajiKey(std::string_view text) {
    const std::u32string u = decodeUtf8(foldForCompare(text));
    std::string out;
    bool doubleNext = false;
    for (std::size_t i = 0; i < u.size(); ++i) {
        const char32_t c = u[i];
        if (c == U' ') continue;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) { out.push_back(static_cast<char>(c)); doubleNext = false; continue; }
        if (c == 0x30FC) continue; // ー: vogal longa (reduzida adiante)
        if (isHan(c) || isHangul(c)) return {};
        if (c == 0x3063) { doubleNext = true; continue; } // っ
        const char *r = kanaRomaji(c);
        if (!r) continue;
        std::string syl(r);
        if (i + 1 < u.size() && smallY(u[i + 1]) && syl.size() >= 2 && syl.back() == 'i') {
            const char *y = kanaRomaji(u[i + 1]);
            if (syl == "shi" || syl == "chi" || syl == "ji") syl = syl.substr(0, syl.size() - 1) + std::string(y).substr(1);
            else syl = syl.substr(0, syl.size() - 1) + y;
            ++i;
        } else if (i + 1 < u.size() && smallVowel(u[i + 1]) && syl.size() >= 2) {
            // ファ, ティ, ウィ...: consoante + vogal pequena.
            const char *v = kanaRomaji(u[i + 1]);
            syl = (syl == "fu" ? std::string("f") : syl == "te" ? std::string("t") : syl == "de" ? std::string("d") : syl == "u" ? std::string("w") : syl.substr(0, syl.size() - 1)) + v;
            ++i;
        }
        if (doubleNext && !syl.empty()) syl.insert(syl.begin(), syl[0] == 'c' ? 't' : syl[0]);
        doubleNext = false;
        out += syl;
    }
    return reduceVowels(out);
}

ScriptMix scriptMix(std::string_view text) {
    ScriptMix mix;
    for (char32_t c : decodeUtf8(text)) {
        if (isKana(c)) ++mix.kana;
        else if (isHan(c)) ++mix.han;
        else if (isHangul(c)) ++mix.hangul;
        else if (isLatinLetter(c)) ++mix.latin;
        else if (isCyrillic(c)) ++mix.cyrillic;
        else if (c > 0x7F && c != 0x3000 && !(c >= 0x2000 && c <= 0x2BFF) && !(c >= 0x3000 && c <= 0x303F) && c < 0x1F000) ++mix.other;
    }
    return mix;
}

std::string detectLanguage(const std::vector<std::string> &lines) {
    std::string all;
    for (const auto &l : lines) { all += l; all.push_back('\n'); if (all.size() > 64 * 1024) break; }
    const ScriptMix mix = scriptMix(all);
    const int letters = mix.total();
    if (letters < 3) return "und";
    if (mix.kana * 20 >= letters) return "ja";
    if (mix.hangul * 5 >= letters) return "ko";
    if (mix.han * 5 >= letters) return "zh";
    if (mix.cyrillic * 2 >= letters) return "ru";
    if (mix.latin * 2 < letters) return "und";

    struct Lang { const char *id; std::vector<std::string_view> common, marker; };
    static const std::vector<Lang> langs = {
        {"pt", {"que", "eu", "meu", "minha", "com", "uma", "seu", "sua", "isso", "esta", "e", "sao", "quando", "mais", "sem", "ela", "ele", "tudo", "ainda", "agora", "vai", "onde", "porque", "ja", "so", "mim", "teu", "tua", "nunca", "de", "um", "do", "da"},
               {"nao", "voce", "pra", "tambem", "coracao", "entao", "nos", "vou", "nao", "estou", "voces", "contigo", "saudade", "gente", "comigo"}},
        {"es", {"que", "el", "la", "los", "las", "una", "con", "para", "mi", "mis", "es", "esta", "cuando", "mas", "sin", "ella", "todo", "ahora", "voy", "donde", "porque", "nunca", "como", "de", "un", "del"},
               {"yo", "eres", "quiero", "corazon", "y", "pero", "muy", "hay", "estoy", "contigo", "nosotros", "tambien", "ti", "aqui"}},
        {"en", {"the", "you", "and", "i", "me", "my", "is", "are", "to", "of", "in", "it", "your", "love", "we", "be", "on", "for", "with", "that", "this", "oh", "all", "so", "what", "when", "just", "can", "know"},
               {"the", "you", "dont", "im", "youre", "cant", "wanna", "gonna", "yeah", "baby", "never", "night", "heart"}},
        {"fr", {"le", "la", "les", "je", "tu", "et", "est", "pas", "que", "un", "une", "des", "mon", "ma", "pour", "dans", "avec", "qui", "vous", "nous"}, {"cest", "jai", "suis", "toi", "moi", "jamais", "coeur", "pas"}},
        {"de", {"ich", "du", "und", "der", "die", "das", "nicht", "ist", "ein", "eine", "mich", "mir", "dich", "wir", "sie", "zu", "mit", "auf"}, {"ich", "nicht", "und", "bin", "dein", "mein", "wenn"}},
        {"it", {"che", "non", "il", "io", "tu", "di", "un", "una", "per", "mi", "ti", "sei", "sono", "come", "con", "della"}, {"anche", "amore", "cuore", "ancora", "sempre", "perche"}},
    };
    std::map<std::string, double> score;
    // Marcas de escrita: ã/õ/ç (pt), ñ/¿/¡ (es).
    for (char32_t c : decodeUtf8(all)) {
        if (c == 0xE3 || c == 0xF5 || c == 0xC3 || c == 0xD5) score["pt"] += 2;
        if (c == 0xF1 || c == 0xD1 || c == 0xBF || c == 0xA1) score["es"] += 2;
        if (c == 0xDF || c == 0xFC) score["de"] += 1;
    }
    std::string word;
    const std::string folded = foldForCompare(all) + " ";
    for (char c : folded) {
        if (c != ' ') { word.push_back(c); continue; }
        if (word.empty()) continue;
        for (const auto &lang : langs) {
            if (std::find(lang.common.begin(), lang.common.end(), word) != lang.common.end()) score[lang.id] += 1;
            if (std::find(lang.marker.begin(), lang.marker.end(), word) != lang.marker.end()) score[lang.id] += 3;
        }
        word.clear();
    }
    std::string best = "und";
    double first = 0, second = 0;
    for (const auto &[id, s] : score) {
        if (s > first) { second = first; first = s; best = id; }
        else if (s > second) second = s;
    }
    if (first < 4 || first < second * 1.3) return "und";
    return best;
}

bool isPortuguese(std::string_view lang) { return lang.substr(0, 2) == "pt"; }

// ======================================================================== identidade
namespace {

std::vector<std::string> splitArtists(std::string_view artist) {
    // Créditos combinados ("A & B", "A, B", "A feat. B", "A x B", "A、B", "A / B").
    std::string folded = " " + foldForCompare(artist) + " ";
    for (const char *sep : {" feat ", " ft ", " featuring ", " with ", " x ", " vs ", " e ", " y "}) {
        for (std::size_t p; (p = folded.find(sep)) != std::string::npos;) folded.replace(p, std::strlen(sep), " | ");
    }
    std::vector<std::string> parts;
    std::string raw(artist);
    // Separadores de pontuação somem na dobra: repetir a partir do texto original.
    std::string current;
    for (char32_t c : decodeUtf8(raw)) {
        if (c == U',' || c == U'&' || c == U'/' || c == U';' || c == 0x3001 || c == 0xFF0C || c == 0xFF06) {
            if (!compactKey(current).empty()) parts.push_back(compactKey(current));
            current.clear();
        } else {
            json::appendUtf8(current, static_cast<std::uint32_t>(c));
        }
    }
    if (!compactKey(current).empty()) parts.push_back(compactKey(current));
    std::string piece;
    std::size_t start = 0;
    while (start <= folded.size()) {
        const std::size_t bar = folded.find('|', start);
        piece = folded.substr(start, bar == std::string::npos ? std::string::npos : bar - start);
        if (!compactKey(piece).empty()) parts.push_back(compactKey(piece));
        if (bar == std::string::npos) break;
        start = bar + 1;
    }
    std::sort(parts.begin(), parts.end());
    parts.erase(std::unique(parts.begin(), parts.end()), parts.end());
    return parts;
}

std::string suffixRegion(std::string_view title) {
    // Etiquetas de versão ficam entre parênteses/colchetes ou depois de " - ".
    std::string region;
    std::string t(title);
    const auto dash = t.find(" - ");
    if (dash != std::string::npos) region += " " + t.substr(dash + 3);
    const std::u32string u = decodeUtf8(t);
    int depth = 0;
    std::u32string inner;
    for (char32_t c : u) {
        if (c == U'(' || c == U'[' || c == 0xFF08 || c == 0x3010 || c == 0xFF3B || c == 0x300C) { ++depth; inner.push_back(U' '); continue; }
        if (c == U')' || c == U']' || c == 0xFF09 || c == 0x3011 || c == 0xFF3D || c == 0x300D) { if (depth > 0) --depth; inner.push_back(U' '); continue; }
        if (depth > 0) inner.push_back(c);
    }
    region += " " + encodeUtf8(inner);
    return " " + foldForCompare(region) + " ";
}

bool hasWord(const std::string &padded, std::string_view word) {
    std::string needle = " ";
    needle += word;
    needle += " ";
    return padded.find(needle) != std::string::npos;
}

} // namespace

std::vector<std::string> AliasTable::aliasesOf(std::string_view artist) const {
    const std::string key = compactKey(artist);
    if (key.empty()) return {};
    for (const auto &group : groups)
        for (const auto &name : group.names)
            if (compactKey(name) == key) return group.names;
    return {};
}

bool AliasTable::sameArtist(std::string_view a, std::string_view b) const {
    const std::string ka = compactKey(a), kb = compactKey(b);
    if (ka.empty() || kb.empty()) return false;
    if (ka == kb) return true;
    std::vector<std::string> wanted{ka};
    for (const auto &alias : aliasesOf(a)) wanted.push_back(compactKey(alias));
    const auto parts = splitArtists(b);
    for (const auto &w : wanted) {
        if (w == kb) return true;
        for (const auto &p : parts) if (p == w) return true;
    }
    // Candidato com apelido conhecido do lado dele (ex.: catálogo em grafia nativa).
    for (const auto &alias : aliasesOf(b)) if (compactKey(alias) == ka) return true;
    return false;
}

AliasTable parseAliasTable(std::string_view jsonText) {
    AliasTable table;
    const auto doc = json::parse(jsonText);
    if (!doc) return table;
    const json::Value &groups = (*doc)["artists"];
    for (std::size_t i = 0; i < groups.size() && i < 2000; ++i) {
        AliasGroup group;
        const json::Value &names = groups.at(i)["names"];
        for (std::size_t k = 0; k < names.size() && k < 16; ++k)
            if (names.at(k).isString() && !names.at(k).text.empty() && names.at(k).text.size() < 200) group.names.push_back(names.at(k).text);
        if (group.names.size() >= 2) table.groups.push_back(std::move(group));
    }
    return table;
}

unsigned versionTags(std::string_view title) {
    const std::string r = suffixRegion(title);
    unsigned tags = 0;
    auto any = [&](std::initializer_list<std::string_view> words) {
        for (auto w : words) if (hasWord(r, w) || (w.size() > 4 && r.find(std::string(w)) != std::string::npos && (static_cast<unsigned char>(w[0]) >= 0x80))) return true;
        return false;
    };
    if (any({"live", "ao vivo", "en vivo", "live ver", "らいぶ", "live at", "unplugged live"})) tags |= TagLive;
    if (any({"acoustic", "acustico", "acustica", "unplugged", "あこーすてぃっく"})) tags |= TagAcoustic;
    if (any({"remix", "rmx", "mix", "dub", "rework", "bootleg", "flip", "りみっくす"})) tags |= TagRemix;
    if (any({"instrumental", "inst", "off vocal", "backing track", "いんすと", "いんすとぅるめんたる"})) tags |= TagInstrumental;
    if (any({"karaoke", "からおけ", "伴奏"})) tags |= TagKaraoke;
    if (any({"demo", "rough", "early version"})) tags |= TagDemo;
    if (any({"sped up", "speed up", "slowed", "nightcore", "reverb", "8d"})) tags |= TagSpeed;
    if (any({"cover", "かばー"})) tags |= TagCover;
    if (any({"remaster", "remastered", "りますたー"})) tags |= TagRemaster;
    if (any({"edit", "radio edit", "single edit"})) tags |= TagEdit;
    if (any({"clean", "censored"})) tags |= TagCensored;
    // "Remastered 2009 Mix" não é remix: remaster prevalece quando os dois aparecem juntos.
    if ((tags & TagRemaster) && hasWord(r, "mix") && !hasWord(r, "remix")) tags &= ~TagRemix;
    return tags;
}

std::string searchTitle(std::string_view title) {
    std::string t(title);
    const auto dash = t.find(" - ");
    if (dash != std::string::npos && dash > 0) t.resize(dash);
    // Remove grupos (feat. X), [Live], (Remastered) mantendo o resto da grafia original.
    std::u32string u = decodeUtf8(t), out, group;
    int depth = 0;
    for (char32_t c : u) {
        const bool open = c == U'(' || c == U'[' || c == 0xFF08 || c == 0x3010;
        const bool close = c == U')' || c == U']' || c == 0xFF09 || c == 0x3011;
        if (open) { if (depth++ == 0) group.clear(); else group.push_back(c); continue; }
        if (close && depth > 0) {
            if (--depth == 0) {
                const std::string g = " " + foldForCompare(encodeUtf8(group)) + " ";
                const bool drop = hasWord(g, "feat") || hasWord(g, "ft") || hasWord(g, "with") || hasWord(g, "featuring") ||
                                  versionTags(" (" + encodeUtf8(group) + ")") != 0 || hasWord(g, "version") || hasWord(g, "ver");
                if (!drop) { out.push_back(U'('); out += group; out.push_back(U')'); }
            } else group.push_back(c);
            continue;
        }
        if (depth > 0) group.push_back(c); else out.push_back(c);
    }
    std::string result = encodeUtf8(out);
    while (!result.empty() && (result.back() == ' ')) result.pop_back();
    while (!result.empty() && result.front() == ' ') result.erase(result.begin());
    return result.empty() ? std::string(title) : result;
}

std::vector<SearchVariant> searchVariants(const TrackIdentity &track, const AliasTable &aliases, std::size_t limit) {
    std::vector<SearchVariant> out;
    auto add = [&](std::string title, std::string artist, bool exact) {
        if (title.empty() || artist.empty() || out.size() >= limit) return;
        for (const auto &v : out) if (v.title == title && v.artist == artist) return;
        out.push_back({std::move(title), std::move(artist), exact});
    };
    const std::string clean = searchTitle(track.title);
    add(track.title, track.artist, true);
    add(clean, track.artist, false);
    for (const auto &alias : aliases.aliasesOf(track.artist))
        if (compactKey(alias) != compactKey(track.artist) || alias != track.artist) add(clean, alias, false);
    // Grafia estilizada sem o ponto final (HANABIE. -> HANABIE, 花冷え。 -> 花冷え).
    std::string bare = track.artist;
    for (std::string_view tail : {std::string_view("."), std::string_view("\xE3\x80\x82"), std::string_view("!"), std::string_view("\xEF\xBC\x81")})
        if (bare.size() > tail.size() && bare.compare(bare.size() - tail.size(), tail.size(), tail) == 0) bare.resize(bare.size() - tail.size());
    add(clean, bare, false);
    return out;
}

// Grafias de um mesmo título no acervo: "Romanizado [原題]", "Romanizado - 原題", "原題 (Romanized)".
// Devolve as chaves compactas do texto fora dos grupos, de cada grupo mantido e de cada lado de " - ".
static std::vector<std::string> titleForms(std::string_view title) {
    std::vector<std::string> forms;
    auto add = [&](std::string_view part) {
        const std::string k = compactKey(part);
        if (k.size() >= 4 && std::find(forms.begin(), forms.end(), k) == forms.end()) forms.push_back(k);
    };
    std::vector<std::string> pieces;
    std::string raw(title);
    for (std::size_t at = 0;;) {
        const auto dash = raw.find(" - ", at);
        pieces.push_back(raw.substr(at, dash == std::string::npos ? std::string::npos : dash - at));
        if (dash == std::string::npos) break;
        at = dash + 3;
    }
    for (const auto &piece : pieces) {
        const std::u32string u = decodeUtf8(searchTitle(piece));
        std::u32string outside, group;
        int depth = 0;
        for (char32_t ch : u) {
            const bool open = ch == U'(' || ch == U'[' || ch == 0xFF08 || ch == 0x3010;
            const bool close = ch == U')' || ch == U']' || ch == 0xFF09 || ch == 0x3011;
            if (open) { if (depth++ == 0) group.clear(); continue; }
            if (close && depth > 0) { if (--depth == 0) add(encodeUtf8(group)); continue; }
            (depth > 0 ? group : outside).push_back(ch);
        }
        add(encodeUtf8(outside));
    }
    return forms;
}

MatchVerdict evaluateCandidate(const TrackIdentity &track, const Candidate &c, const AliasTable &aliases, int toleranceMs) {
    MatchVerdict v;
    if (c.artist.empty()) { v.reason = "artist_missing"; return v; }
    bool artistOk = aliases.sameArtist(track.artist, c.artist);
    for (const auto &credit : track.artists) artistOk = artistOk || aliases.sameArtist(credit, c.artist);
    if (!artistOk) { v.reason = "artist_mismatch"; return v; }

    const std::string wanted = compactKey(searchTitle(track.title)), got = compactKey(searchTitle(c.title));
    if (wanted.empty() || got.empty()) { v.reason = "title_missing"; return v; }
    int score = 100;
    if (wanted != got) {
        const std::size_t shortLen = std::min(wanted.size(), got.size()), longLen = std::max(wanted.size(), got.size());
        const bool contained = wanted.find(got) != std::string::npos || got.find(wanted) != std::string::npos;
        if (!contained || shortLen * 10 < longLen * 8) {
            // Outra grafia do mesmo título (romanizado e original lado a lado): vale só igualdade exata de uma das formas.
            bool alias = false;
            const auto mine = titleForms(track.title), theirs = titleForms(c.title);
            for (const auto &a : mine) for (const auto &b : theirs) alias = alias || a == b;
            if (!alias) {
                // Título em kana romanizado pelo catálogo do player ("バリバリBuddy" = "Bari Bari Buddy").
                const std::string ra = romajiKey(searchTitle(track.title)), rb = romajiKey(searchTitle(c.title));
                alias = ra.size() >= 6 && ra == rb && scriptMix(track.title + c.title).kana > 0;
                if (alias) v.reason = "romaji";
            }
            if (!alias) { v.reason = "title_mismatch"; return v; }
            score -= 10;
        } else score -= 15;
    }
    if (((versionTags(track.title) ^ versionTags(c.title)) & kIncompatibleTags) != 0) { v.reason = "version_mismatch"; return v; }
    if (track.durationMs > 0 && c.durationMs > 0) {
        const int diff = std::abs(track.durationMs - c.durationMs);
        if (diff > toleranceMs) { v.reason = "duration"; return v; }
        score -= diff / 250; // 4 pontos por segundo
    }
    if (!track.isrc.empty() && !c.isrc.empty()) score += (compactKey(track.isrc) == compactKey(c.isrc)) ? 40 : -25;
    if (!track.album.empty() && !c.album.empty() && compactKey(searchTitle(track.album)) == compactKey(searchTitle(c.album))) score += 10;
    if (c.synced) score += 20;
    v.accepted = true;
    v.score = score;
    if (v.reason != "romaji") v.reason = "ok";
    return v;
}

namespace {
// Álbum sem "(Explicit)", "(Deluxe)", "- Single"...: só para comparar.
std::string albumKey(std::string_view album) {
    std::string a = searchTitle(album);
    std::u32string u = decodeUtf8(a), out, group;
    int depth = 0;
    for (char32_t ch : u) {
        if (ch == U'(' || ch == U'[' || ch == 0xFF08) { if (depth++ == 0) group.clear(); continue; }
        if ((ch == U')' || ch == U']' || ch == 0xFF09) && depth > 0) {
            if (--depth == 0) {
                const std::string g = " " + foldForCompare(encodeUtf8(group)) + " ";
                if (!(hasWord(g, "explicit") || hasWord(g, "deluxe") || hasWord(g, "clean") || hasWord(g, "edition") || hasWord(g, "expanded")))
                    { out.push_back(U'('); out += group; out.push_back(U')'); }
            }
            continue;
        }
        (depth > 0 ? group : out).push_back(ch);
    }
    return compactKey(encodeUtf8(out));
}
} // namespace

int albumIdentityMatch(const TrackIdentity &track, const std::vector<Candidate> &cands, const AliasTable &aliases) {
    const std::string wantedAlbum = albumKey(track.album);
    if (wantedAlbum.size() < 2 || track.durationMs <= 0) return -1;
    int found = -1;
    std::vector<std::string> titles;
    for (std::size_t i = 0; i < cands.size(); ++i) {
        const Candidate &c = cands[i];
        if (c.durationMs <= 0 || albumKey(c.album) != wantedAlbum) continue;
        bool artistOk = aliases.sameArtist(track.artist, c.artist);
        for (const auto &credit : track.artists) artistOk = artistOk || aliases.sameArtist(credit, c.artist);
        if (!artistOk || std::abs(c.durationMs - track.durationMs) > 2000) continue;
        if (((versionTags(track.title) ^ versionTags(c.title)) & kIncompatibleTags) != 0) continue;
        const std::string key = compactKey(searchTitle(c.title));
        if (std::find(titles.begin(), titles.end(), key) != titles.end()) continue; // mesma faixa repetida (explícita/limpa)
        titles.push_back(key);
        if (found < 0) found = static_cast<int>(i);
    }
    return titles.size() == 1 ? found : -1; // duas faixas do álbum na mesma janela: ambíguo, recusa
}

int pickCatalogCandidate(const TrackIdentity &track, const std::vector<Candidate> &cands, const AliasTable &aliases, std::string &how) {
    int best = -1, bestScore = -1000;
    std::string bestHow;
    for (std::size_t i = 0; i < cands.size(); ++i) {
        const MatchVerdict v = evaluateCandidate(track, cands[i], aliases, 5000);
        if (v.accepted && v.score > bestScore) { best = static_cast<int>(i); bestScore = v.score; bestHow = v.reason == "romaji" ? "romaji" : "title"; }
    }
    if (best >= 0) { how = bestHow; return best; }
    const int album = albumIdentityMatch(track, cands, aliases);
    how = album >= 0 ? "album" : "";
    return album;
}

// ======================================================================== letra
std::string fnv1a64Hex(std::string_view data) {
    std::uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : data) { h ^= c; h *= 1099511628211ULL; }
    char buf[20];
    std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(h));
    return buf;
}

std::string revisionOf(const std::vector<Line> &lines) {
    std::string all;
    for (const auto &l : lines) { all += std::to_string(l.startMs); all.push_back('\x1f'); all += l.text; all.push_back('\x1e'); }
    return fnv1a64Hex(all);
}

namespace {

std::string trim(std::string_view s) {
    std::size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    std::string out(s.substr(a, b - a));
    // Espaço ideográfico nas pontas também sai.
    while (out.size() >= 3 && out.compare(0, 3, "\xE3\x80\x80") == 0) out.erase(0, 3);
    while (out.size() >= 3 && out.compare(out.size() - 3, 3, "\xE3\x80\x80") == 0) out.resize(out.size() - 3);
    return out;
}

// [mm:ss], [mm:ss.x], [mm:ss.xx], [mm:ss.xxx], [mm:ss:xx]
bool readStamp(std::string_view s, std::size_t &pos, int &ms, char open, char close) {
    std::size_t p = pos;
    if (p >= s.size() || s[p] != open) return false;
    ++p;
    int minutes = 0, digits = 0;
    while (p < s.size() && std::isdigit(static_cast<unsigned char>(s[p])) && digits < 3) { minutes = minutes * 10 + (s[p] - '0'); ++p; ++digits; }
    if (!digits || p >= s.size() || s[p] != ':') return false;
    ++p;
    int seconds = 0; digits = 0;
    while (p < s.size() && std::isdigit(static_cast<unsigned char>(s[p])) && digits < 2) { seconds = seconds * 10 + (s[p] - '0'); ++p; ++digits; }
    if (!digits || seconds > 59) return false;
    int fraction = 0;
    if (p < s.size() && (s[p] == '.' || s[p] == ':')) {
        ++p;
        int fd = 0;
        while (p < s.size() && std::isdigit(static_cast<unsigned char>(s[p])) && fd < 3) { fraction = fraction * 10 + (s[p] - '0'); ++p; ++fd; }
        if (!fd) return false;
        fraction *= fd == 1 ? 100 : fd == 2 ? 10 : 1;
    }
    if (p >= s.size() || s[p] != close) return false;
    ms = minutes * 60000 + seconds * 1000 + fraction;
    pos = p + 1;
    return true;
}

} // namespace

namespace {

// Entidades XML/HTML mínimas (&amp; &lt; &gt; &quot; &apos; &#NN; &#xHH;). Desconhecidas ficam como estão.
std::string decodeEntities(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '&') { out.push_back(s[i]); continue; }
        const auto semi = s.find(';', i);
        if (semi == std::string_view::npos || semi - i > 10) { out.push_back('&'); continue; }
        const std::string_view name = s.substr(i + 1, semi - i - 1);
        std::uint32_t cp = 0;
        if (name == "amp") cp = '&'; else if (name == "lt") cp = '<'; else if (name == "gt") cp = '>';
        else if (name == "quot") cp = '"'; else if (name == "apos") cp = '\'';
        else if (name.size() > 1 && name[0] == '#') {
            const bool hex = name[1] == 'x' || name[1] == 'X';
            for (std::size_t k = hex ? 2 : 1; k < name.size(); ++k) {
                const char c = name[k];
                const int d = c >= '0' && c <= '9' ? c - '0' : hex && c >= 'a' && c <= 'f' ? c - 'a' + 10 : hex && c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
                if (d < 0) { cp = 0; break; }
                cp = cp * (hex ? 16 : 10) + static_cast<std::uint32_t>(d);
                if (cp > 0x10FFFF) { cp = 0; break; }
            }
        }
        if (cp == 0 || cp == 0xFFFE || (cp >= 0xD800 && cp <= 0xDFFF)) { out.push_back('&'); continue; }
        json::appendUtf8(out, cp);
        i = semi;
    }
    return out;
}

// "1:02.345", "01:02:03.4", "62.5s", "62.5", "1500ms" -> ms (ou -1).
int ttmlTime(std::string_view t) {
    if (t.empty() || t.size() > 20) return -1;
    if (t.size() > 2 && t.substr(t.size() - 2) == "ms") { try { return std::stoi(std::string(t.substr(0, t.size() - 2))); } catch (...) { return -1; } }
    if (t.back() == 's') t.remove_suffix(1);
    double total = 0, part = 0, frac = 0, scale = 0.1;
    bool inFrac = false, any = false;
    for (char c : t) {
        if (c >= '0' && c <= '9') { any = true; if (inFrac) { frac += (c - '0') * scale; scale /= 10; } else part = part * 10 + (c - '0'); }
        else if (c == ':') { if (inFrac) return -1; total = (total + part) * 60; part = 0; }
        else if (c == '.') { if (inFrac) return -1; inFrac = true; }
        else return -1;
    }
    if (!any) return -1;
    const double ms = (total + part + frac) * 1000.0;
    return ms < 0 || ms > 6 * 3600000.0 ? -1 : static_cast<int>(std::lround(ms));
}

std::string attrOf(std::string_view tag, std::string_view name) {
    std::size_t p = 0;
    while ((p = tag.find(name, p)) != std::string_view::npos) {
        const bool boundary = p == 0 || tag[p - 1] == ' ' || tag[p - 1] == '\t' || tag[p - 1] == '\n';
        std::size_t q = p + name.size();
        while (q < tag.size() && tag[q] == ' ') ++q;
        if (boundary && q < tag.size() && tag[q] == '=') {
            ++q;
            while (q < tag.size() && tag[q] == ' ') ++q;
            if (q < tag.size() && (tag[q] == '"' || tag[q] == '\'')) {
                const char quote = tag[q];
                const auto end = tag.find(quote, q + 1);
                if (end != std::string_view::npos) return decodeEntities(tag.substr(q + 1, end - q - 1));
            }
            return {};
        }
        p += name.size();
    }
    return {};
}

std::string lrcStamp(int ms) {
    char buf[24];
    std::snprintf(buf, sizeof buf, "[%02d:%02d.%02d]", ms / 60000, (ms / 1000) % 60, (ms % 1000) / 10);
    return buf;
}

} // namespace

std::string ttmlToLrc(std::string_view ttml) {
    if (ttml.size() > kMaxLyricBytes * 4) return {};
    // Sem DTD nem entidades externas: documento com <!DOCTYPE ou <!ENTITY é recusado inteiro.
    if (ttml.find("<!DOCTYPE") != std::string_view::npos || ttml.find("<!ENTITY") != std::string_view::npos ||
        ttml.find("<!doctype") != std::string_view::npos) return {};
    const auto body = ttml.find("<body");
    if (body == std::string_view::npos) return {};
    std::string out;
    int lines = 0, depth = 0, skipDepth = -1, pBegin = -1;
    bool inP = false;
    std::string text;
    std::size_t i = body;
    while (i < ttml.size() && lines < static_cast<int>(kMaxLines)) {
        if (ttml[i] != '<') {
            const auto next = ttml.find('<', i);
            const std::string_view chunk = ttml.substr(i, next == std::string_view::npos ? std::string_view::npos : next - i);
            if (inP && skipDepth < 0) {
                std::string piece = decodeEntities(chunk);
                for (char &c : piece) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
                text += piece;
            }
            if (next == std::string_view::npos) break;
            i = next;
            continue;
        }
        const auto close = ttml.find('>', i);
        if (close == std::string_view::npos) return {};
        const std::string_view tag = ttml.substr(i + 1, close - i - 1);
        i = close + 1;
        if (tag.empty() || tag[0] == '!' || tag[0] == '?') continue;
        const bool ending = tag[0] == '/';
        const bool selfClosing = !ending && tag.back() == '/';
        std::string_view name = tag.substr(ending ? 1 : 0);
        name = name.substr(0, name.find_first_of(" \t\n/"));
        if (const auto colon = name.find(':'); colon != std::string_view::npos) name.remove_prefix(colon + 1);
        if (ending) {
            if (depth > 0) --depth;
            if (skipDepth >= 0 && depth < skipDepth) skipDepth = -1;
            if (name == "p" && inP) {
                std::string line = trim(text);
                for (std::size_t k; (k = line.find("  ")) != std::string::npos;) line.erase(k, 1);
                if (pBegin >= 0 && !line.empty()) { out += lrcStamp(pBegin) + line + "\n"; ++lines; }
                inP = false;
                text.clear();
            }
            if (name == "body") break;
            continue;
        }
        if (selfClosing) { if (name == "br" && inP) text.push_back(' '); continue; }
        if (++depth > 64) return {};
        if (name == "p") { inP = true; text.clear(); pBegin = ttmlTime(attrOf(tag, "begin")); continue; }
        if (name == "span" && inP && skipDepth < 0) {
            const std::string role = attrOf(tag, "ttm:role");
            if (role == "x-translation" || role == "x-roman" || role == "x-romanization") skipDepth = depth;
        }
    }
    return out;
}

std::string srtToLrc(std::string_view srt) {
    std::string out;
    std::size_t pos = 0, cues = 0;
    std::string pending;
    int start = -1;
    auto flush = [&] {
        if (start >= 0 && !trim(pending).empty()) { out += lrcStamp(start) + trim(pending) + "\n"; ++cues; }
        pending.clear();
        start = -1;
    };
    auto srtTime = [](std::string_view t) {
        // hh:mm:ss,mmm
        if (t.size() < 12 || t[2] != ':' || t[5] != ':' || (t[8] != ',' && t[8] != '.')) return -1;
        int v[4] = {0, 0, 0, 0};
        const std::size_t at[4] = {0, 3, 6, 9}, len[4] = {2, 2, 2, 3};
        for (int k = 0; k < 4; ++k)
            for (std::size_t j = 0; j < len[k]; ++j) { const char c = t[at[k] + j]; if (c < '0' || c > '9') return -1; v[k] = v[k] * 10 + (c - '0'); }
        if (v[1] > 59 || v[2] > 59) return -1;
        return ((v[0] * 60 + v[1]) * 60 + v[2]) * 1000 + v[3];
    };
    bool any = false;
    while (pos <= srt.size() && cues < kMaxLines) {
        const auto nl = srt.find('\n', pos);
        std::string line = trim(srt.substr(pos, nl == std::string_view::npos ? std::string_view::npos : nl - pos));
        if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF) line.erase(0, 3); // BOM
        const auto arrow = line.find("-->");
        if (arrow != std::string::npos) {
            flush();
            start = srtTime(trim(line.substr(0, arrow)));
            if (start < 0) return {};
            any = true;
        } else if (line.empty()) {
            flush();
        } else if (start >= 0) {
            // Remove marcação simples (<i>, {\an8}).
            std::string clean;
            int angle = 0, brace = 0;
            for (char c : line) {
                if (c == '<') { ++angle; continue; }
                if (c == '>' && angle) { --angle; continue; }
                if (c == '{') { ++brace; continue; }
                if (c == '}' && brace) { --brace; continue; }
                if (!angle && !brace) clean.push_back(c);
            }
            if (!pending.empty()) pending.push_back(' ');
            pending += clean;
        }
        if (nl == std::string_view::npos) break;
        pos = nl + 1;
    }
    flush();
    return any ? out : std::string();
}

ParsedLyrics parseLyrics(std::string_view input) {
    ParsedLyrics out;
    const std::string_view text = input.substr(0, std::min(input.size(), kMaxLyricBytes));
    {
        // TTML (Unison) e SRT (importação) viram LRC antes do parser comum.
        std::size_t lead = 0;
        while (lead < text.size() && (text[lead] == ' ' || text[lead] == '\n' || text[lead] == '\r' || text[lead] == '\t')) ++lead;
        const std::string_view head = text.substr(lead, 200);
        std::string converted;
        if (head.rfind("<?xml", 0) == 0 || head.rfind("<tt", 0) == 0) {
            converted = ttmlToLrc(input);
            if (converted.empty()) return out; // XML recusado (DOCTYPE/entidades) ou sem versos: nunca exibido cru
        } else if (head.find("-->") != std::string_view::npos) converted = srtToLrc(text);
        if (!converted.empty()) return parseLyrics(converted);
    }
    std::vector<std::string> rows;
    {
        std::size_t start = 0;
        while (start <= text.size() && rows.size() < 5000) {
            const std::size_t nl = text.find('\n', start);
            rows.emplace_back(text.substr(start, nl == std::string_view::npos ? std::string_view::npos : nl - start));
            if (nl == std::string_view::npos) break;
            start = nl + 1;
        }
    }
    bool lrc = false;
    for (const auto &row : rows) {
        std::size_t p = 0; int ms = 0;
        const std::string t = trim(row);
        if (readStamp(t, p, ms, '[', ']')) { lrc = true; break; }
    }
    struct Timed { int ms; std::string text; std::size_t order; };
    std::vector<Timed> timed;
    if (lrc) {
        // [offset:+/-ms]: valor positivo adianta a letra (padrão LRC), aplicado a todas as marcas.
        for (const auto &row : rows) {
            const std::string t = trim(row);
            if (t.size() > 8 && (t.compare(0, 8, "[offset:") == 0 || t.compare(0, 8, "[OFFSET:") == 0)) {
                const auto end = t.find(']');
                try { out.offsetMs = std::clamp(std::stoi(t.substr(8, end == std::string::npos ? std::string::npos : end - 8)), -600000, 600000); } catch (...) { out.offsetMs = 0; }
                break;
            }
        }
        for (const auto &row : rows) {
            const std::string t = trim(row);
            std::size_t p = 0; int ms = 0;
            std::vector<int> stamps;
            while (readStamp(t, p, ms, '[', ']')) stamps.push_back(ms);
            if (stamps.empty()) continue; // tags [ar:], [ti:] e linhas soltas sem tempo ficam fora da linha do tempo
            std::string body;
            // LRC estendido: <mm:ss.xx> por palavra vira só texto (tempo da linha preservado).
            for (std::size_t i = p; i < t.size();) {
                std::size_t q = i; int wordMs = 0;
                if (t[i] == '<' && readStamp(t, q, wordMs, '<', '>')) { i = q; out.wordTimesRemoved = true; continue; }
                body.push_back(t[i]);
                ++i;
            }
            body = trim(body);
            for (int s : stamps) timed.push_back({std::max(0, s - out.offsetMs), body, timed.size()});
        }
        std::stable_sort(timed.begin(), timed.end(), [](const Timed &a, const Timed &b) { return a.ms < b.ms; });
        for (const auto &t : timed) {
            if (out.lines.size() >= kMaxLines) break;
            if (t.text.empty() && !out.lines.empty() && out.lines.back().text.empty()) continue;
            if (t.text.empty() && out.lines.empty()) continue;
            Line line;
            line.text = t.text;
            line.startMs = t.ms;
            out.lines.push_back(std::move(line));
        }
        while (!out.lines.empty() && out.lines.back().text.empty() && out.lines.size() > 1 && out.lines[out.lines.size() - 2].text.empty()) out.lines.pop_back();
        for (std::size_t i = 0; i + 1 < out.lines.size(); ++i) out.lines[i].endMs = out.lines[i + 1].startMs;
        out.synced = !out.lines.empty();
    } else {
        for (const auto &row : rows) {
            if (out.lines.size() >= kMaxLines) break;
            Line line;
            line.text = trim(row);
            if (line.text.empty() && (out.lines.empty() || out.lines.back().text.empty())) continue;
            out.lines.push_back(std::move(line));
        }
        while (!out.lines.empty() && out.lines.back().text.empty()) out.lines.pop_back();
    }
    for (std::size_t i = 0; i < out.lines.size(); ++i) out.lines[i].id = "L" + std::to_string(i + 1);
    out.revision = revisionOf(out.lines);
    return out;
}

std::string_view textVerdictId(TextVerdict verdict) {
    switch (verdict) {
    case TextVerdict::Ok: return "ok";
    case TextVerdict::Empty: return "empty";
    case TextVerdict::Instrumental: return "instrumental";
    case TextVerdict::Placeholder: return "placeholder";
    case TextVerdict::Truncated: return "truncated";
    }
    return "ok";
}

TextVerdict classifyLyricsText(std::string_view text) {
    const ParsedLyrics parsed = parseLyrics(text);
    std::string joined;
    int nonEmpty = 0;
    for (const auto &l : parsed.lines) if (!l.text.empty()) { ++nonEmpty; joined += l.text; joined.push_back(' '); }
    const std::string folded = foldForCompare(joined);
    if (folded.empty()) return TextVerdict::Empty;
    const std::string raw(text.substr(0, std::min<std::size_t>(text.size(), 4096)));
    for (std::string_view marker : {"\xE7\xBA\xAF\xE9\x9F\xB3\xE4\xB9\x90\xEF\xBC\x8C\xE8\xAF\xB7\xE6\xAC\xA3\xE8\xB5\x8F", // 纯音乐，请欣赏
                                    "\xE6\xAD\xA4\xE6\xAD\x8C\xE6\x9B\xB2\xE4\xB8\xBA\xE6\xB2\xA1\xE6\x9C\x89\xE5\xA1\xAB\xE8\xAF\x8D"}) // 此歌曲为没有填词
        if (raw.find(marker) != std::string::npos && nonEmpty <= 3) return TextVerdict::Instrumental;
    if (nonEmpty <= 2 && (folded == "instrumental" || folded == "inst" || folded == "instrumental track" || folded == "いんすとぅるめんたる")) return TextVerdict::Instrumental;
    const std::string lower = foldForCompare(raw);
    for (std::string_view marker : {"this lyrics is not for commercial use", "lyrics not available", "no lyrics available", "lyrics not found",
                                    "we are not licensed to display", "we are not in a position to display", "letra nao disponivel", "letra no disponible"})
        if (lower.find(marker) != std::string::npos) return marker.front() == 't' ? TextVerdict::Truncated : TextVerdict::Placeholder;
    for (std::string_view marker : {"\xE6\x9A\x82\xE6\x97\xA0\xE6\xAD\x8C\xE8\xAF\x8D", // 暂无歌词
                                    "\xE6\xAD\x8C\xE8\xA9\x9E\xE3\x81\xAF\xE3\x81\x82\xE3\x82\x8A\xE3\x81\xBE\xE3\x81\x9B\xE3\x82\x93", // 歌詞はありません
                                    "\xEA\xB0\x80\xEC\x82\xAC \xEC\xA4\x80\xEB\xB9\x84\xEC\xA4\x91", // 가사 준비중
                                    "\xEA\xB0\x80\xEC\x82\xAC\xEA\xB0\x80 \xEC\x97\x86\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4"}) // 가사가 없습니다
        if (raw.find(marker) != std::string::npos && nonEmpty <= 3) return TextVerdict::Placeholder;
    if (raw.find("*******") != std::string::npos && lower.find("commercial") != std::string::npos) return TextVerdict::Truncated;
    return TextVerdict::Ok;
}

// ======================================================================== registro
std::string_view activationId(Activation a) {
    switch (a) {
    case Activation::Enabled: return "enabled";
    case Activation::Disabled: return "disabled";
    case Activation::NotConfigured: return "not_configured";
    case Activation::PendingLicense: return "pending_license";
    case Activation::Degraded: return "degraded";
    case Activation::ExternalOnly: return "external_only";
    }
    return "disabled";
}

namespace {
RightsPolicy memoryOnly() { RightsPolicy r; r.cacheAllowed = false; r.maxCacheTtlSeconds = 0; return r; }
RightsPolicy localPolicy() { RightsPolicy r; r.cacheAllowed = false; r.maxCacheTtlSeconds = 0; r.attributionRequired = false; return r; }
RightsPolicy blocked() { RightsPolicy r; r.displayAllowed = false; r.translationAllowed = false; r.thirdPartyProcessingAllowed = false; r.cacheAllowed = false; r.maxCacheTtlSeconds = 0; return r; }
} // namespace

const std::vector<ProviderInfo> &providerRegistry() {
    static const std::vector<ProviderInfo> registry = [] {
        std::vector<ProviderInfo> r;
        auto lyric = [&](std::string_view id, std::string_view label, std::string_view kind, bool implemented, bool def, bool unofficial,
                         int timeout, std::string_view hosts, std::string_view docs, std::string_view note, RightsPolicy rights,
                         std::string_view attribution = {}) {
            ProviderInfo p; p.id = id; p.label = label; p.role = Role::Lyrics; p.kind = kind; p.implemented = implemented;
            p.licenseRequired = !implemented; p.defaultEnabled = def; p.unofficial = unofficial; p.hosts = hosts; p.docsUrl = docs; p.note = note;
            p.rights = rights; p.timeoutMs = timeout; p.attribution = attribution; r.push_back(p);
        };
        auto tr = [&](std::string_view id, std::string_view label, std::string_view kind, bool implemented, bool def, bool unofficial, int timeout,
                      std::string_view hosts, std::string_view docs, std::string_view note) {
            ProviderInfo p; p.id = id; p.label = label; p.role = Role::Translation; p.kind = kind; p.implemented = implemented;
            p.licenseRequired = !implemented; p.defaultEnabled = def; p.unofficial = unofficial; p.timeoutMs = timeout; p.hosts = hosts; p.docsUrl = docs; p.note = note;
            if (!implemented) p.rights = blocked();
            r.push_back(p);
        };
        RightsPolicy unison; unison.maxCacheTtlSeconds = 24 * 3600; // revalida em 1 dia: edições e remoções chegam rápido
        // ---- fontes automáticas de letra (todas sem chave, sem conta e sem configuração)
        lyric("local", "Arquivo local (.lrc/.txt/tag)", "local_user", true, true, false, 0, "", "",
              "Arquivos do próprio usuário. Lidos no aparelho; nunca enviados nem copiados ao backup.", localPolicy());
        lyric("lrclib", "LRCLIB", "community", true, true, false, 4000, "lrclib.net", "https://lrclib.net/docs",
              "API pública e anônima (/api/get e /api/search). Acervo de voluntários; direitos das letras são dos titulares.", RightsPolicy{});
        lyric("unison", "Unison (Better Lyrics)", "community", true, true, false, 4000, "unison.betterlyrics.org", "https://github.com/better-lyrics/unison",
              "Leitura sem chave. Licença comunitária: projetos open source com código público sob licença OSI e letras grátis para todos. Exige crédito ao Unison e a quem enviou.",
              unison, "Letra do Unison");
        lyric("netease", "NetEase Cloud Music", "community", true, true, true, 4000, "music.163.com", "",
              "Herdada da 0.19.0: endpoint não documentado, termos não verificados. Só memória da sessão. Pode ser desligada.", memoryOnly());
        lyric("qqmusic", "QQ Music", "community", true, true, true, 4000, "c.y.qq.com", "",
              "Herdada da 0.19.0: endpoint não documentado, termos não verificados. Só memória da sessão. Pode ser desligada.", memoryOnly());
        lyric("karalyr", "Karalyr", "community", true, true, false, 4000, "www.karalyr.com", "https://www.karalyr.com/docs",
              "API aberta compatível com o LRCLIB, sem chave (letras de karaokê por palavra). Acervo pequeno: 404 é o caso comum.", RightsPolicy{},
              "Letra do Karalyr");
        lyric("kugou", "KuGou", "community", true, true, true, 4000, "lyrics.kugou.com", "",
              "Herdada da 0.19.0: endpoint não documentado, termos não verificados. Só memória da sessão. Pode ser desligada.", memoryOnly());
        lyric("migu", "Migu Music", "community", true, true, true, 4000, "pd.musicapp.migu.cn", "",
              "Herdada da 0.19.0: endpoint não documentado, termos não verificados. Só memória da sessão. Pode ser desligada.", memoryOnly());
        lyric("lyricsovh", "lyrics.ovh", "community", true, true, false, 6000, "api.lyrics.ovh", "https://github.com/NTag/lyrics.ovh",
              "API pública simples, só texto sem tempos e sem catálogo asiático relevante. Só memória da sessão.", memoryOnly());
        // ---- consulta externa (link no navegador; o app não lê essas páginas)
        lyric("utanet", "Uta-Net (歌ネット)", "external", false, false, false, 0, "", "https://www.uta-net.com/",
              "Os termos vedam extração automatizada sem autorização. Só consulta externa.", blocked());
        lyric("utaten", "UtaTen (うたてん)", "external", false, false, false, 0, "", "https://utaten.com/",
              "Fornecimento de dados mediante pedido (utaten.com/publishRequest); sem acesso gratuito confirmado. Só consulta externa.", blocked());

        tr("user_import", "Tradução importada por você", "local_user", true, true, false, 0, "", "",
           "Cole a tradução no editor de letra (uma linha por verso). Fica só neste aparelho.");
        tr("google_web", "Google Tradutor", "google", true, true, true, 6000, "translate.googleapis.com", "https://translate.google.com/",
           "Serviço web do Google Tradutor usado desde versões anteriores, sem chave. Endpoint não documentado e sem garantia de disponibilidade; letras vão em blocos, sem tempos.");
        tr("mymemory", "MyMemory", "translation_memory", true, true, false, 6000, "api.mymemory.translated.net", "https://mymemory.translated.net/doc/spec.php",
           "API pública da Translated, sem chave e sem e-mail: até 5.000 caracteres por dia neste aparelho/IP e 500 bytes por consulta. Só consulta; nada é contribuído.");
        tr("lyricstranslate", "LyricsTranslate", "external", false, false, false, 0, "", "https://lyricstranslate.com/en/faq",
           "Traduções humanas sem API pública de leitura confirmada. Só consulta externa.");
        tr("letras", "Letras.mus.br", "external", false, false, false, 0, "", "https://www.letras.mus.br/",
           "Sem API pública de leitura. Só consulta externa.");
        return r;
    }();
    return registry;
}

const ProviderInfo *findProvider(std::string_view id) {
    for (const auto &p : providerRegistry()) if (p.id == id) return &p;
    return nullptr;
}

Activation activationOf(const ProviderInfo &info, bool userEnabled, bool hasCredential, bool degraded) {
    if (!info.implemented) return Activation::ExternalOnly;
    if (info.needsCredential && !hasCredential) return Activation::NotConfigured;
    if (!userEnabled) return Activation::Disabled;
    if (degraded) return Activation::Degraded;
    return Activation::Enabled;
}

bool hostAllowed(const ProviderInfo &info, std::string_view host) {
    std::string_view hosts = info.hosts;
    while (!hosts.empty()) {
        const auto comma = hosts.find(',');
        const std::string_view h = hosts.substr(0, comma);
        if (!h.empty() && h == host) return true;
        if (comma == std::string_view::npos) break;
        hosts.remove_prefix(comma + 1);
    }
    return false;
}

// ======================================================================== HTTP
std::string_view outcomeId(HttpOutcome::Kind kind) {
    switch (kind) {
    case HttpOutcome::Kind::Ok: return "ok";
    case HttpOutcome::Kind::NotFound: return "not_found";
    case HttpOutcome::Kind::Auth: return "auth";
    case HttpOutcome::Kind::Quota: return "quota";
    case HttpOutcome::Kind::RateLimited: return "rate_limited";
    case HttpOutcome::Kind::Transient: return "transient";
    case HttpOutcome::Kind::Invalid: return "invalid";
    }
    return "invalid";
}

HttpOutcome classifyHttp(int status, std::string_view retryAfter) {
    HttpOutcome o;
    int seconds = 0;
    bool numeric = !retryAfter.empty();
    for (char c : retryAfter) { if (c < '0' || c > '9') { numeric = false; break; } seconds = std::min(86400, seconds * 10 + (c - '0')); }
    if (status >= 200 && status < 300) { o.kind = HttpOutcome::Kind::Ok; return o; }
    if (status == 404) { o.kind = HttpOutcome::Kind::NotFound; return o; }
    if (status == 401 || status == 403) { o.kind = HttpOutcome::Kind::Auth; return o; }
    if (status == 402 || status == 456) { o.kind = HttpOutcome::Kind::Quota; return o; }
    if (status == 429) { o.kind = HttpOutcome::Kind::RateLimited; o.retryable = true; o.retryAfterMs = numeric ? seconds * 1000 : 30000; return o; }
    if (status == 0 || status == 408 || status == 425 || status == 529 || status >= 500) {
        o.kind = HttpOutcome::Kind::Transient; o.retryable = true; o.retryAfterMs = numeric ? seconds * 1000 : 0; return o;
    }
    o.kind = HttpOutcome::Kind::Invalid;
    return o;
}

int backoffMs(int attempt, int retryAfterMs, std::uint32_t jitterSeed) {
    const int base = 1000 << std::clamp(attempt, 0, 5);
    const int jitter = static_cast<int>(jitterSeed % 500u);
    return std::min(60000, std::max(retryAfterMs, base) + jitter);
}

void CircuitBreaker::failure(const HttpOutcome &outcome, std::int64_t nowMs) {
    switch (outcome.kind) {
    case HttpOutcome::Kind::Auth: credentialRejected = true; break;
    case HttpOutcome::Kind::Quota: openUntilMs = nowMs + 3600000; break;
    case HttpOutcome::Kind::RateLimited: openUntilMs = nowMs + std::max(outcome.retryAfterMs, 30000); break;
    case HttpOutcome::Kind::Transient:
        if (++consecutiveFailures >= 3) { openUntilMs = nowMs + 300000; consecutiveFailures = 0; }
        break;
    default: break;
    }
}

// ======================================================================== cache
int civilDays(std::string_view iso) {
    if (iso.size() < 4) return -1;
    auto num = [&](std::size_t pos, std::size_t len, int fallback) {
        if (iso.size() < pos + len) return fallback;
        int v = 0;
        for (std::size_t i = pos; i < pos + len; ++i) { if (iso[i] < '0' || iso[i] > '9') return -1; v = v * 10 + (iso[i] - '0'); }
        return v;
    };
    int y = num(0, 4, -1), m = iso.size() >= 7 ? num(5, 2, 1) : 1, d = iso.size() >= 10 ? num(8, 2, 1) : 1;
    if (y < 1900 || m < 1 || m > 12 || d < 1 || d > 31) return -1;
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = y - era * 400;
    const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

bool isRecentRelease(std::string_view releaseDate, int todayDays) {
    const int days = civilDays(releaseDate);
    return days >= 0 && todayDays >= days - 7 && todayDays - days < 30 && releaseDate.size() >= 7;
}

std::int64_t cacheTtlMs(CacheOutcome outcome, std::string_view releaseDate, int todayDays, int retryAfterMs, const RightsPolicy *policy) {
    constexpr std::int64_t hour = 3600000;
    switch (outcome) {
    case CacheOutcome::Found: {
        std::int64_t ttl = 7 * 24 * hour;
        if (policy) ttl = policy->cacheAllowed ? std::min<std::int64_t>(ttl, std::int64_t(policy->maxCacheTtlSeconds) * 1000) : 0;
        return ttl;
    }
    // Lançamento recente costuma ganhar letra nas fontes comunitárias em poucas horas: tenta de novo antes.
    case CacheOutcome::NotFound: return isRecentRelease(releaseDate, todayDays) ? 30 * 60000 : 6 * hour;
    case CacheOutcome::Transient: return 2 * 60000;
    case CacheOutcome::RateLimited: return std::max(retryAfterMs, 30000);
    case CacheOutcome::Unconfigured: return 0;
    }
    return 0;
}

std::string lyricsCacheKey(const TrackIdentity &t) {
    return "lyr1:" + fnv1a64Hex(compactKey(t.artist) + "\x1f" + compactKey(t.title) + "\x1f" + compactKey(t.album) + "\x1f" + std::to_string(t.durationMs / 2000));
}

std::string translationCacheKey(std::string_view revision, std::string_view target, std::string_view providerId,
                                std::string_view model, std::string_view promptVersion, std::string_view policyVersion) {
    std::string all;
    for (std::string_view part : {revision, target, providerId, model, promptVersion, policyVersion}) { all += part; all.push_back('\x1f'); }
    return "tr1:" + fnv1a64Hex(all);
}

std::string urlEncode(std::string_view text) {
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out.push_back(static_cast<char>(c));
        else { out.push_back('%'); out.push_back(hex[c >> 4]); out.push_back(hex[c & 15]); }
    }
    return out;
}

// ======================================================================== busca
LyricsLookup::LyricsLookup(TrackIdentity track, AliasTable aliases, LookupConfig config)
    : m_track(std::move(track)), m_aliases(std::move(aliases)), m_config(std::move(config)) {
    m_variants = searchVariants(m_track, m_aliases, 4);
    if (m_track.title.empty() || m_track.artist.empty()) { m_step = m_config.legacy ? Step::Legacy : Step::Finished; if (m_step == Step::Finished) finish("not_found", "missing_metadata"); return; }
    m_step = Step::Get;
    if (!m_config.lrclib) advanceFrom(Step::Get);
}

void LyricsLookup::finish(std::string status, std::string detail) {
    m_step = Step::Finished;
    m_done = true;
    m_result.status = std::move(status);
    if (!detail.empty()) m_result.detail = std::move(detail);
}

// Próxima etapa habilitada depois de `step` (pula as fontes desligadas).
void LyricsLookup::advanceFrom(Step step) {
    static const Step order[] = {Step::Get, Step::Unison, Step::Search, Step::NetEase, Step::Qq, Step::Karalyr, Step::Legacy};
    auto enabled = [&](Step s) {
        switch (s) {
        case Step::Get: case Step::Search: return m_config.lrclib;
        case Step::Unison: return m_config.unison;
        case Step::NetEase: return m_config.netease;
        case Step::Qq: return m_config.qqmusic;
        case Step::Karalyr: return m_config.karalyr;
        case Step::Legacy: return true; // decide em next()
        default: return false;
        }
    };
    if (step == Step::NetEaseLyric) step = Step::NetEase;
    if (step == Step::QqLyric) step = Step::Qq;
    bool after = false;
    for (Step s : order) {
        if (after && enabled(s)) { m_step = s; m_stepQueries = 0; return; }
        if (s == step) after = true;
    }
    m_step = Step::Legacy;
}

LyricsLookup::Step LyricsLookup::afterSearch() const { return Step::NetEase; }

std::optional<HttpRequest> LyricsLookup::next() {
    if (m_done || m_awaiting) return std::nullopt;
    auto make = [&](std::string provider, std::string base, std::vector<std::pair<std::string, std::string>> query, Step pending) {
        HttpRequest r;
        r.providerId = std::move(provider);
        r.url = std::move(base);
        char sep = r.url.find('?') == std::string::npos ? '?' : '&';
        for (const auto &[k, v] : query) { r.url.push_back(sep); sep = '&'; r.url += k + "=" + urlEncode(v); }
        r.headers.push_back({"User-Agent", m_config.userAgent});
        r.timeoutMs = m_config.timeoutMs;
        m_pending = pending;
        m_awaiting = true;
        return r;
    };
    const std::string seconds = std::to_string((m_track.durationMs + 500) / 1000);
    // Grafia nativa do artista (花冷え。) para as buscas de catálogos asiáticos.
    std::string native = m_track.artist;
    for (const auto &alias : m_aliases.aliasesOf(m_track.artist)) {
        const ScriptMix mix = scriptMix(alias);
        if (mix.kana + mix.han + mix.hangul > 0) { native = alias; break; }
    }
    while (!m_done) {
        switch (m_step) {
        case Step::Get:
            if (m_track.durationMs > 0 && m_track.durationMs <= 3600000 && !m_variants.empty()) {
                std::vector<std::pair<std::string, std::string>> q{{"track_name", m_variants[0].title}, {"artist_name", m_variants[0].artist}};
                if (!m_track.album.empty()) q.push_back({"album_name", m_track.album});
                q.push_back({"duration", seconds});
                ++m_requests;
                return make("lrclib", "https://lrclib.net/api/get", std::move(q), Step::Get);
            }
            advanceFrom(Step::Get);
            continue;
        case Step::Unison: {
            if (m_stepQueries++ > 0) { advanceFrom(Step::Unison); continue; }
            // Um pedido: o Unison tenta ISRC e depois música + artista (duração ±2 s).
            std::vector<std::pair<std::string, std::string>> q;
            if (!m_track.isrc.empty()) q.push_back({"isrc", m_track.isrc});
            q.push_back({"song", searchTitle(m_track.title)});
            q.push_back({"artist", m_track.artist});
            if (!m_track.album.empty()) q.push_back({"album", m_track.album});
            if (m_track.durationMs > 0) q.push_back({"duration", seconds});
            return make("unison", "https://unison.betterlyrics.org/lyrics", std::move(q), Step::Unison);
        }
        case Step::Search:
            if (m_requests >= m_config.maxRequests) { advanceFrom(Step::Search); continue; }
            if (m_variant < m_variants.size()) {
                const auto &v = m_variants[m_variant++];
                ++m_requests;
                auto r = make("lrclib", "https://lrclib.net/api/search", {{"track_name", v.title}, {"artist_name", v.artist}}, Step::Search);
                r.delayBeforeMs = 250; // LRCLIB recomenda pedidos sequenciais espaçados
                return r;
            }
            if (m_variant == m_variants.size()) {
                // Último recurso no LRCLIB: só o título; o filtro de artista (com apelidos) decide.
                ++m_variant;
                ++m_requests;
                auto r = make("lrclib", "https://lrclib.net/api/search", {{"track_name", searchTitle(m_track.title)}}, Step::Search);
                r.delayBeforeMs = 250;
                return r;
            }
            advanceFrom(Step::Search);
            continue;
        case Step::NetEase: {
            // 1) artista + título; 2) artista (grafia nativa) + álbum, para títulos que o catálogo
            //    publica em japonês/chinês/coreano.
            if (m_stepQueries == 0) { ++m_stepQueries; return make("netease", "https://music.163.com/api/search/get", {{"s", m_track.artist + " " + searchTitle(m_track.title)}, {"type", "1"}, {"limit", "10"}}, Step::NetEase); }
            if (m_stepQueries == 1 && !m_track.album.empty()) { ++m_stepQueries; return make("netease", "https://music.163.com/api/search/get", {{"s", native + " " + searchTitle(m_track.album)}, {"type", "1"}, {"limit", "30"}}, Step::NetEase); }
            advanceFrom(Step::NetEase);
            continue;
        }
        case Step::NetEaseLyric:
            return make("netease", "https://music.163.com/api/song/lyric", {{"id", m_pickedId}, {"lv", "1"}}, Step::NetEaseLyric);
        case Step::Qq: {
            if (m_stepQueries == 0) { ++m_stepQueries; auto r = make("qqmusic", "https://c.y.qq.com/soso/fcgi-bin/client_search_cp", {{"w", m_track.artist + " " + searchTitle(m_track.title)}, {"format", "json"}, {"n", "10"}}, Step::Qq); return r; }
            if (m_stepQueries == 1 && !m_track.album.empty()) { ++m_stepQueries; return make("qqmusic", "https://c.y.qq.com/soso/fcgi-bin/client_search_cp", {{"w", native + " " + searchTitle(m_track.album)}, {"format", "json"}, {"n", "30"}}, Step::Qq); }
            advanceFrom(Step::Qq);
            continue;
        }
        case Step::QqLyric: {
            auto r = make("qqmusic", "https://c.y.qq.com/lyric/fcgi-bin/fcg_query_lyric_new.fcg", {{"songmid", m_pickedId}, {"format", "json"}, {"nobase64", "1"}}, Step::QqLyric);
            r.headers.push_back({"Referer", "https://y.qq.com/"});
            return r;
        }
        case Step::Karalyr: {
            if (m_stepQueries++ > 0 || m_variants.empty()) { advanceFrom(Step::Karalyr); continue; }
            std::vector<std::pair<std::string, std::string>> q{{"track_name", m_variants[0].title}, {"artist_name", m_variants[0].artist}};
            if (!m_track.album.empty()) q.push_back({"album_name", m_track.album});
            if (m_track.durationMs > 0) q.push_back({"duration", seconds});
            auto r = make("karalyr", "https://www.karalyr.com/api/get", std::move(q), Step::Karalyr);
            r.headers.push_back({"X-Karalyr-Client", m_config.userAgent.substr(0, m_config.userAgent.find(' '))});
            return r;
        }
        case Step::Legacy: {
            if (!m_config.legacy) {
                finish(m_result.found ? (m_result.instrumental ? "instrumental" : "ready") : m_rateLimited ? "rate_limited" : m_hadError ? "unavailable" : "not_found");
                return std::nullopt;
            }
            HttpRequest r;
            r.providerId = "legacy";
            r.method = "LEGACY";
            m_pending = Step::Legacy;
            m_awaiting = true;
            return r;
        }
        case Step::Finished:
            return std::nullopt;
        }
    }
    return std::nullopt;
}

void LyricsLookup::acceptText(std::string_view providerId, std::string_view label, std::string text, bool synced, const Candidate &c,
                              int score, std::string_view matchedBy) {
    m_result.found = true;
    m_result.instrumental = c.instrumental;
    m_result.synced = synced && !c.instrumental;
    m_result.providerId = std::string(providerId);
    m_result.providerLabel = std::string(label);
    const ProviderInfo *info = findProvider(providerId);
    m_result.sourceKind = info ? std::string(info->kind) : "community";
    m_result.text = c.instrumental ? std::string() : std::move(text);
    m_result.matchedTitle = c.title;
    m_result.matchedArtist = c.artist;
    m_result.matchedAlbum = c.album;
    m_result.matchedDurationMs = c.durationMs;
    m_result.score = score;
    m_result.matchedBy = std::string(matchedBy);
}

bool LyricsLookup::acceptRecord(const json::Value &rec, std::string_view how, std::string_view provider) {
    if (!rec.isObject()) return false;
    const std::string tag = std::string(provider) + ":" + std::string(how);
    Candidate c;
    c.title = rec["trackName"].str(rec["name"].str());
    c.artist = rec["artistName"].str();
    c.album = rec["albumName"].str();
    c.durationMs = static_cast<int>(std::lround(rec["duration"].num() * 1000));
    const std::string synced = rec["syncedLyrics"].str(), plain = rec["plainLyrics"].str();
    c.synced = !synced.empty();
    c.instrumental = rec["instrumental"].flag();
    c.hasText = c.synced || !plain.empty();
    const MatchVerdict v = evaluateCandidate(m_track, c, m_aliases, c.synced ? 5000 : 8000);
    if (!v.accepted) { m_result.attempts.push_back(tag + ":rejected:" + v.reason); return false; }
    const std::string text = c.synced ? synced : plain;
    if (!c.instrumental) {
        const TextVerdict tv = classifyLyricsText(text);
        if (tv == TextVerdict::Instrumental) c.instrumental = true;
        else if (tv != TextVerdict::Ok) { m_result.attempts.push_back(tag + ":rejected:" + std::string(textVerdictId(tv))); return false; }
    }
    if (m_result.found && v.score <= m_result.score) return true;
    acceptText(provider, provider == "karalyr" ? "Karalyr" : "LRCLIB", text, c.synced, c, v.score, v.reason == "romaji" ? "romaji" : "title");
    return true;
}

bool LyricsLookup::acceptUnison(const json::Value &d) {
    if (!d.isObject()) return false;
    Candidate c;
    c.title = d["song"].str();
    c.artist = d["artist"].str();
    c.album = d["album"].str();
    c.isrc = d["isrc"].str();
    const std::string format = d["format"].str(), syncType = d["syncType"].str(), matchedBy = d["matchedBy"].str();
    const std::string raw = d["lyrics"].str();
    if (raw.empty() || d["hidden"].flag()) { m_result.attempts.push_back("unison:rejected:empty"); return false; }
    std::string lrc = format == "ttml" ? ttmlToLrc(raw) : raw;
    if (format == "ttml") {
        // Duração da obra no <body dur="m:ss.mmm">.
        const auto body = raw.find("<body");
        if (body != std::string::npos) c.durationMs = ttmlTime(attrOf(std::string_view(raw).substr(body, raw.find('>', body) - body), "dur"));
        if (c.durationMs < 0) c.durationMs = 0;
    }
    if (lrc.empty()) { m_result.attempts.push_back("unison:rejected:format"); return false; }
    const ParsedLyrics parsed = parseLyrics(lrc);
    c.synced = parsed.synced && syncType != "plain";
    c.hasText = !parsed.lines.empty();
    // Mesmo ISRC prova a gravação; vídeo vinculado pode ser outra edição: aceita só como texto.
    const bool isrcProof = matchedBy == "isrc" && !m_track.isrc.empty() && compactKey(c.isrc) == compactKey(m_track.isrc);
    MatchVerdict v = evaluateCandidate(m_track, c, m_aliases, c.synced ? 5000 : 8000);
    if (!v.accepted && isrcProof && v.reason != "version_mismatch") { v.accepted = true; v.score = 120; }
    if (!v.accepted) { m_result.attempts.push_back("unison:rejected:" + v.reason); return false; }
    if (matchedBy == "linked_video" && !isrcProof) { c.synced = false; lrc.clear(); for (const auto &l : parsed.lines) if (!l.text.empty()) { lrc += l.text; lrc.push_back('\n'); } }
    const TextVerdict tv = classifyLyricsText(lrc);
    if (tv == TextVerdict::Instrumental) c.instrumental = true;
    else if (tv != TextVerdict::Ok) { m_result.attempts.push_back("unison:rejected:" + std::string(textVerdictId(tv))); return false; }
    acceptText("unison", "Unison", lrc, c.synced, c, v.score, matchedBy.empty() ? "song_artist" : matchedBy);
    const std::string video = d["videoId"].str();
    bool videoOk = !video.empty() && video.size() <= 20;
    for (char ch : video) videoOk = videoOk && (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_');
    m_result.sourceUrl = videoOk ? "https://unison.betterlyrics.org/song/" + video : "https://unison.betterlyrics.org";
    m_result.contributor = d["submitter"]["displayName"].str().substr(0, 80);
    const std::string key = d["submitter"]["keyId"].str();
    bool keyOk = !key.empty() && key.size() <= 128;
    for (char ch : key) keyOk = keyOk && std::isxdigit(static_cast<unsigned char>(ch));
    if (keyOk) m_result.contributorUrl = "https://unison.betterlyrics.org/curator/" + key;
    return true;
}

namespace {
std::vector<Candidate> neteaseCandidates(const json::Value &doc, std::vector<std::string> &ids) {
    std::vector<Candidate> out;
    const json::Value &songs = doc["result"]["songs"];
    for (std::size_t i = 0; i < songs.size() && i < 40; ++i) {
        const json::Value &x = songs.at(i);
        Candidate c;
        c.title = x["name"].str();
        std::string artists;
        for (std::size_t k = 0; k < x["artists"].size() && k < 8; ++k) { if (!artists.empty()) artists += ", "; artists += x["artists"].at(k)["name"].str(); }
        c.artist = artists;
        c.album = x["album"]["name"].str();
        c.durationMs = static_cast<int>(x["duration"].num());
        const double id = x["id"].num();
        if (id <= 0 || c.title.empty()) continue;
        char buf[32];
        std::snprintf(buf, sizeof buf, "%.0f", id);
        ids.push_back(buf);
        out.push_back(std::move(c));
    }
    return out;
}
std::vector<Candidate> qqCandidates(const json::Value &doc, std::vector<std::string> &ids) {
    std::vector<Candidate> out;
    const json::Value &list = doc["data"]["song"]["list"];
    for (std::size_t i = 0; i < list.size() && i < 40; ++i) {
        const json::Value &x = list.at(i);
        Candidate c;
        c.title = decodeEntities(x["songname"].str());
        std::string artists;
        for (std::size_t k = 0; k < x["singer"].size() && k < 8; ++k) { if (!artists.empty()) artists += ", "; artists += x["singer"].at(k)["name"].str(); }
        c.artist = artists;
        c.album = decodeEntities(x["albumname"].str());
        c.durationMs = static_cast<int>(x["interval"].num() * 1000);
        const std::string mid = x["songmid"].str();
        bool ok = !mid.empty() && mid.size() <= 32;
        for (char ch : mid) ok = ok && std::isalnum(static_cast<unsigned char>(ch));
        if (!ok || c.title.empty()) continue;
        ids.push_back(mid);
        out.push_back(std::move(c));
    }
    return out;
}
// Créditos chineses/japoneses no topo da LRC ("作词 : X") não são versos.
std::string dropCreditLines(const std::string &lrc) {
    std::string out;
    std::size_t start = 0;
    while (start <= lrc.size()) {
        const auto nl = lrc.find('\n', start);
        std::string line = lrc.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        std::string body = line;
        while (!body.empty() && body[0] == '[') { const auto e = body.find(']'); if (e == std::string::npos) break; body.erase(0, e + 1); }
        body = trim(body);
        bool credit = false;
        for (std::string_view k : {"\xE4\xBD\x9C\xE8\xAF\x8D", "\xE4\xBD\x9C\xE6\x9B\xB2", "\xE7\xBC\x96\xE6\x9B\xB2", "\xE4\xBD\x9C\xE8\xA9\x9E", "\xE7\xB7\xA8\xE6\x9B\xB2",
                                   "\xE5\x88\xB6\xE4\xBD\x9C\xE4\xBA\xBA", "\xE7\x9B\x91\xE5\x88\xB6", "\xE6\xB7\xB7\xE9\x9F\xB3"}) // 作词 作曲 编曲 作詞 編曲 制作人 监制 混音
            if (body.rfind(std::string(k), 0) == 0 && (body.find(':') != std::string::npos || body.find("\xEF\xBC\x9A") != std::string::npos)) credit = true;
        if (!credit) { out += line; out.push_back('\n'); }
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return out;
}
} // namespace

void LyricsLookup::consume(int status, std::string_view retryAfter, std::string_view body) {
    if (m_done || !m_awaiting) return;
    m_awaiting = false;
    const Step step = m_pending;
    const HttpOutcome o = classifyHttp(status, retryAfter);
    const char *name = step == Step::Get ? "lrclib:get" : step == Step::Search ? "lrclib:search" : step == Step::Unison ? "unison:get"
                     : step == Step::NetEase ? "netease:search" : step == Step::NetEaseLyric ? "netease:lyric" : step == Step::Qq ? "qqmusic:search"
                     : step == Step::QqLyric ? "qqmusic:lyric" : step == Step::Karalyr ? "karalyr:get" : "other";
    m_result.attempts.push_back(std::string(name) + ":" + std::to_string(status));
    auto giveUp = [&] { advanceFrom(step); };
    if (o.kind == HttpOutcome::Kind::RateLimited) {
        m_rateLimited = true;
        m_result.retryAfterMs = std::max(m_result.retryAfterMs, o.retryAfterMs);
        giveUp(); // não insiste nessa fonte durante o Retry-After
        return;
    }
    if (o.kind != HttpOutcome::Kind::Ok) {
        if (o.kind == HttpOutcome::Kind::Transient) m_hadError = true;
        // LRCLIB /api/get sem resultado segue para o Unison; a busca do LRCLIB só desiste em erro transitório.
        if (step == Step::Search && o.kind != HttpOutcome::Kind::Transient) return;
        giveUp();
        return;
    }
    const auto doc = json::parse(body.substr(0, std::min(body.size(), kMaxResponseBytes)));
    if (!doc) { m_hadError = true; if (step != Step::Search) giveUp(); return; }
    switch (step) {
    case Step::Get:
        acceptRecord(*doc, "get");
        if (m_result.found) { finish(m_result.instrumental ? "instrumental" : "ready"); return; }
        giveUp();
        return;
    case Step::Unison:
        if ((*doc)["success"].flag(false) && acceptUnison((*doc)["data"])) { finish(m_result.instrumental ? "instrumental" : "ready"); return; }
        giveUp();
        return;
    case Step::Search:
        if (doc->isArray()) for (std::size_t i = 0; i < doc->size() && i < 40; ++i) acceptRecord(doc->at(i), "search");
        if (m_result.found) finish(m_result.instrumental ? "instrumental" : "ready");
        return;
    case Step::NetEase:
    case Step::Qq: {
        std::vector<std::string> ids;
        const auto cands = step == Step::NetEase ? neteaseCandidates(*doc, ids) : qqCandidates(*doc, ids);
        std::string how;
        const int pick = pickCatalogCandidate(m_track, cands, m_aliases, how);
        if (pick < 0) { m_result.attempts.push_back(std::string(step == Step::NetEase ? "netease" : "qqmusic") + ":no_match:" + std::to_string(cands.size())); return; }
        m_pickedId = ids[static_cast<std::size_t>(pick)];
        m_pickedTitle = cands[static_cast<std::size_t>(pick)].title;
        m_pickedArtist = cands[static_cast<std::size_t>(pick)].artist;
        m_pickedAlbum = cands[static_cast<std::size_t>(pick)].album;
        m_pickedDurationMs = cands[static_cast<std::size_t>(pick)].durationMs;
        m_pickedHow = how;
        m_step = step == Step::NetEase ? Step::NetEaseLyric : Step::QqLyric;
        return;
    }
    case Step::NetEaseLyric:
    case Step::QqLyric: {
        std::string lrc = step == Step::NetEaseLyric ? (*doc)["lrc"]["lyric"].str() : decodeEntities((*doc)["lyric"].str());
        lrc = dropCreditLines(lrc);
        Candidate c;
        c.title = m_pickedTitle; c.artist = m_pickedArtist; c.album = m_pickedAlbum; c.durationMs = m_pickedDurationMs;
        const ParsedLyrics parsed = parseLyrics(lrc);
        c.synced = parsed.synced;
        const TextVerdict tv = classifyLyricsText(lrc);
        const std::string provider = step == Step::NetEaseLyric ? "netease" : "qqmusic";
        if (tv == TextVerdict::Instrumental) c.instrumental = true;
        else if (tv != TextVerdict::Ok) { m_result.attempts.push_back(provider + ":rejected:" + std::string(textVerdictId(tv))); giveUp(); return; }
        acceptText(provider, provider == "netease" ? "NetEase" : "QQ Music", lrc, c.synced, c, 60, m_pickedHow);
        finish(c.instrumental ? "instrumental" : "ready");
        return;
    }
    case Step::Karalyr:
        acceptRecord(*doc, "get", "karalyr");
        if (m_result.found) { finish(m_result.instrumental ? "instrumental" : "ready"); return; }
        giveUp();
        return;
    default:
        giveUp();
        return;
    }
}

void LyricsLookup::consumeLegacy(bool found, bool instrumental, std::string_view providerId, std::string_view providerLabel,
                                 std::string_view synced, std::string_view plain, bool hadNetworkError) {
    if (m_done) return;
    m_awaiting = false;
    m_result.attempts.push_back(std::string("legacy:") + (found ? std::string(providerId) : std::string(hadNetworkError ? "error" : "none")));
    if (found) {
        const std::string text(synced.empty() ? plain : synced);
        TextVerdict tv = instrumental ? TextVerdict::Instrumental : classifyLyricsText(text);
        if (tv == TextVerdict::Ok || tv == TextVerdict::Instrumental) {
            m_result.found = true;
            m_result.instrumental = tv == TextVerdict::Instrumental;
            m_result.synced = !synced.empty() && !m_result.instrumental;
            m_result.providerId = std::string(providerId);
            m_result.providerLabel = std::string(providerLabel);
            const ProviderInfo *info = findProvider(providerId);
            m_result.sourceKind = info ? std::string(info->kind) : "community";
            m_result.text = m_result.instrumental ? std::string() : text;
            m_result.matchedBy = "title";
            finish(m_result.instrumental ? "instrumental" : "ready");
            return;
        }
        m_result.attempts.push_back("legacy:rejected:" + std::string(textVerdictId(tv)));
    }
    if (m_rateLimited && !found) { finish("rate_limited"); return; }
    finish((m_hadError || hadNetworkError) ? "unavailable" : "not_found");
}

void LyricsLookup::expire(std::string_view why) {
    if (m_done) return;
    m_awaiting = false;
    m_result.attempts.push_back("budget:" + std::string(why));
    finish(m_result.found ? (m_result.instrumental ? "instrumental" : "ready") : m_rateLimited ? "rate_limited" : m_hadError ? "unavailable" : "not_found",
           std::string(why));
}

std::string attributionText(const LookupResult &r) {
    if (r.providerId == "unison") return r.contributor.empty() ? std::string("Letra do Unison") : "Letra do Unison \xC2\xB7 enviada por " + r.contributor;
    if (r.providerId == "karalyr") return "Letra do Karalyr";
    return r.providerLabel;
}

// ======================================================================== exibição
std::vector<DisplayLine> alignForDisplay(const std::vector<Line> &lines, const Translation *t) {
    std::vector<DisplayLine> rows(lines.size());
    std::map<std::string, std::size_t> index;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        rows[i].id = lines[i].id;
        rows[i].startMs = lines[i].startMs;
        rows[i].original = lines[i].text;
        rows[i].blockStart = static_cast<int>(i);
        index[lines[i].id] = i;
    }
    if (!t || t->blocks.empty()) return rows;
    std::vector<bool> covered(lines.size(), false);
    for (const auto &block : t->blocks) {
        std::vector<std::size_t> idx;
        for (const auto &id : block.lineIds) { const auto it = index.find(id); if (it != index.end()) idx.push_back(it->second); }
        if (idx.empty() || block.text.empty()) continue;
        std::sort(idx.begin(), idx.end());
        const std::size_t first = idx.front(), last = idx.back();
        rows[last].bilingual = block.text;
        rows[first].only = block.text;
        for (std::size_t k = first; k <= last; ++k) {
            covered[k] = true;
            rows[k].blockStart = static_cast<int>(first);
            if (k != first) rows[k].continuation = true;
        }
    }
    for (std::size_t i = 0; i < rows.size(); ++i) rows[i].gap = !rows[i].original.empty() && !covered[i];
    return rows;
}

int activeRow(const std::vector<DisplayLine> &rows, int originalIndex, ViewMode mode) {
    if (originalIndex < 0 || originalIndex >= static_cast<int>(rows.size())) return originalIndex;
    return mode == ViewMode::TranslationOnly ? rows[static_cast<std::size_t>(originalIndex)].blockStart : originalIndex;
}

// ======================================================================== referências
std::vector<ReferenceLink> referenceLinks(const TrackIdentity &track, std::string_view lyricsLanguage) {
    std::vector<ReferenceLink> out;
    if (track.title.empty()) return out;
    const std::string terms = track.artist + " " + searchTitle(track.title);
    auto search = [&](std::string_view id, std::string_view label, std::string_view site) {
        out.push_back({std::string(id), std::string(label), "https://www.google.com/search?q=" + urlEncode("site:" + std::string(site) + " " + terms)});
    };
    const ScriptMix mix = scriptMix(track.artist + track.title);
    // Idioma desconhecido (letra não encontrada) também mostra as japonesas: títulos romanizados
    // de bandas japonesas não têm kana no nome exibido pelo player.
    if (mix.kana + mix.han > 0 || lyricsLanguage == "ja" || lyricsLanguage.empty() || lyricsLanguage == "und") {
        search("utanet", "Uta-Net (consulta)", "uta-net.com");
        search("utaten", "UtaTen (consulta)", "utaten.com");
    }
    search("genius", "Genius (consulta)", "genius.com");
    search("lyricstranslate", "LyricsTranslate (consulta)", "lyricstranslate.com");
    search("letras", "Letras.mus.br (consulta)", "letras.mus.br");
    return out;
}

} // namespace tonal::lyrics::engine
