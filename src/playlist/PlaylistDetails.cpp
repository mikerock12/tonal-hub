#include "playlist/PlaylistDetails.hpp"

#include <cstdint>
#include <cstdlib>

namespace tonal::playlist::details {
namespace {

void appendUtf8(std::string &out, std::uint32_t cp) {
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return;
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xF0 | (cp >> 18));
        out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

// Entidade em text[i] (que é '&'); devolve o tamanho consumido ou 0 se não for uma entidade conhecida.
std::size_t entity(std::string_view text, std::size_t i, std::string &out) {
    const std::size_t end = text.find(';', i);
    if (end == std::string_view::npos || end - i > 10) return 0;
    const std::string_view name = text.substr(i + 1, end - i - 1);
    static const struct { std::string_view name; std::string_view value; } named[] = {
        {"amp", "&"}, {"quot", "\""}, {"apos", "'"}, {"lt", "<"}, {"gt", ">"}, {"nbsp", " "}};
    for (const auto &n : named)
        if (name == n.name) { out += n.value; return end - i + 1; }
    if (name.size() >= 2 && name[0] == '#') {
        const bool hex = name[1] == 'x' || name[1] == 'X';
        const std::string digits(name.substr(hex ? 2 : 1));
        if (digits.empty() || digits.size() > 7) return 0;
        char *stop = nullptr;
        const unsigned long cp = std::strtoul(digits.c_str(), &stop, hex ? 16 : 10);
        if (!stop || *stop != '\0') return 0;
        appendUtf8(out, std::uint32_t(cp));
        return end - i + 1;
    }
    return 0;
}

}  // namespace

std::string displayText(std::string_view raw) {
    // 1) tags fora; 2) entidades decodificadas; 3) controles e quebras viram espaço; 4) espaços únicos.
    std::string decoded;
    decoded.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size();) {
        if (raw[i] == '<') {
            const std::size_t close = raw.find('>', i);
            if (close != std::string_view::npos) { i = close + 1; continue; }
        }
        if (raw[i] == '&') {
            if (const std::size_t used = entity(raw, i, decoded)) { i += used; continue; }
        }
        decoded += raw[i++];
    }
    std::string out;
    out.reserve(decoded.size());
    bool space = false;
    for (std::size_t i = 0; i < decoded.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(decoded[i]);
        // U+00A0 (C2 A0) e U+2028/U+2029 (E2 80 A8/A9) também viram espaço.
        bool blank = c < 0x20 || c == 0x7F || c == ' ';
        std::size_t width = 1;
        if (c == 0xC2 && i + 1 < decoded.size() && static_cast<unsigned char>(decoded[i + 1]) == 0xA0) { blank = true; width = 2; }
        if (c == 0xE2 && i + 2 < decoded.size() && static_cast<unsigned char>(decoded[i + 1]) == 0x80 &&
            (static_cast<unsigned char>(decoded[i + 2]) == 0xA8 || static_cast<unsigned char>(decoded[i + 2]) == 0xA9)) { blank = true; width = 3; }
        if (blank) {
            space = !out.empty();
            i += width - 1;
            continue;
        }
        if (space) { out += ' '; space = false; }
        out += decoded[i];
    }
    return out;
}

std::string cleanLine(std::string_view text, std::size_t limit) {
    const std::string line = displayText(text);
    std::size_t count = 0, cut = line.size();
    for (std::size_t i = 0; i < line.size(); ++i) {
        if ((static_cast<unsigned char>(line[i]) & 0xC0) == 0x80) continue;  // continuação UTF-8
        if (count == limit) { cut = i; break; }
        ++count;
    }
    std::string out = line.substr(0, cut);
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

}  // namespace tonal::playlist::details
