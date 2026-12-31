#include "playback/PlaybackMemory.hpp"
#include "sync/SyncJson.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <string_view>

namespace tonal::playback {

namespace {

using namespace tonal::sync::json;

bool isAsciiAlnum(unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

bool isSpotifyId22(std::string_view id) {
    if (id.size() != 22) return false;
    for (unsigned char c : id) {
        if (!isAsciiAlnum(c)) return false;
    }
    return true;
}

std::string clipText(std::string_view text, std::size_t maxBytes = kPlaybackMemoryMaxTextBytes) {
    std::string out;
    out.reserve(std::min(text.size(), maxBytes));
    for (unsigned char c : text) {
        if (c == '\0' || c == '\r' || c == '\n') {
            if (!out.empty() && out.back() != ' ') out.push_back(' ');
            continue;
        }
        if (c < 0x20) continue;
        if (out.size() >= maxBytes) break;
        out.push_back(static_cast<char>(c));
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    // Avoid cutting a multibyte UTF-8 sequence in half at the cap.
    while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80) {
        std::size_t lead = out.size() - 1;
        while (lead > 0 && (static_cast<unsigned char>(out[lead]) & 0xC0) == 0x80) --lead;
        const unsigned char first = static_cast<unsigned char>(out[lead]);
        std::size_t expected = 1;
        if ((first & 0xE0) == 0xC0) expected = 2;
        else if ((first & 0xF0) == 0xE0) expected = 3;
        else if ((first & 0xF8) == 0xF0) expected = 4;
        if (out.size() - lead == expected) break;
        out.resize(lead);
        break;
    }
    if (!out.empty()) {
        const unsigned char last = static_cast<unsigned char>(out.back());
        if ((last & 0xC0) == 0xC0) out.pop_back();
    }
    return out;
}

std::string lowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

bool hasSensitiveQueryParam(std::string_view query) {
    std::size_t pos = 0;
    while (pos < query.size()) {
        const std::size_t amp = query.find('&', pos);
        const std::string_view pair = amp == std::string_view::npos
            ? query.substr(pos)
            : query.substr(pos, amp - pos);
        const std::size_t eq = pair.find('=');
        const std::string key = lowerAscii(eq == std::string_view::npos ? pair : pair.substr(0, eq));
        if (key == "t" || key == "s" || key == "p" || key == "u" ||
            key == "password" || key == "pass" || key == "token" ||
            key == "access_token" || key == "refresh_token" || key == "auth" ||
            key == "authorization" || key == "client_id" || key == "client_secret" ||
            key == "api_key" || key == "apikey" || key == "key" ||
            key == "sig" || key == "signature" || key == "secret") {
            return true;
        }
        if (amp == std::string_view::npos) break;
        pos = amp + 1;
    }
    return false;
}

std::string sanitizeLocalFile(std::string_view path) {
    std::string out = clipText(path, kPlaybackMemoryMaxUrlBytes);
    if (out.empty()) return {};
    if (out.find("..") != std::string::npos) return {};
    const std::string low = lowerAscii(out);
    if (low.starts_with("http://") || low.starts_with("https://") ||
        low.starts_with("javascript:") || low.starts_with("data:")) {
        return {};
    }
    return out;
}

int clampInt(std::int64_t value, int lo, int hi) {
    if (value < lo) return lo;
    if (value > hi) return hi;
    return static_cast<int>(value);
}

std::string sanitizeMode(std::string_view mode, std::string_view app) {
    if (mode == "spotify" || mode == "local" || mode == "indie") return std::string(mode);
    return app == "indie" ? "indie" : "spotify";
}

std::string sanitizeApp(std::string_view app) {
    if (app == "indie") return "indie";
    return "tonalify";
}

std::string sanitizeRepeat(std::string_view repeat) {
    if (repeat == "context" || repeat == "track") return std::string(repeat);
    return "off";
}

MemoryTrack sanitizeTrack(const MemoryTrack &in, std::string_view mode) {
    MemoryTrack out;
    out.provider = clipText(in.provider, 64);
    out.uri = clipText(in.uri, 256);
    out.id = clipText(in.id, 256);
    out.title = clipText(in.title);
    out.artist = clipText(in.artist);
    out.album = clipText(in.album);
    out.albumId = clipText(in.albumId, 128);
    out.albumUri = clipText(in.albumUri, 256);
    out.coverUrl = sanitizeRemoteUrl(in.coverUrl, false);
    out.coverUrlLarge = sanitizeRemoteUrl(in.coverUrlLarge, false);
    if (out.coverUrlLarge.empty()) out.coverUrlLarge = out.coverUrl;
    if (out.coverUrl.empty()) out.coverUrl = out.coverUrlLarge;
    out.genre = clipText(in.genre, 128);
    out.localFile = sanitizeLocalFile(in.localFile);
    out.server = sanitizeRemoteUrl(in.server, false);
    out.account = clipText(in.account, 128);
    out.durationMs = clampInt(in.durationMs, 0, kPlaybackMemoryMaxPositionMs);
    out.year = clampInt(in.year, 0, 3000);
    out.playable = in.playable;
    out.mixExternal = in.mixExternal;
    out.queueAdded = in.queueAdded;
    out.contextIndex = in.contextIndex >= 0 ? std::min(in.contextIndex, 100000) : -1;

    for (const auto &credit : in.artistCredits) {
        if (out.artistCredits.size() >= kPlaybackMemoryMaxCredits) break;
        ArtistCredit clean;
        clean.name = clipText(credit.name, 256);
        clean.id = clipText(credit.id, 128);
        clean.uri = clipText(credit.uri, 256);
        if (!clean.name.empty() || !clean.id.empty()) out.artistCredits.push_back(std::move(clean));
    }

    if (mode == "spotify") {
        if (out.provider.empty()) out.provider = "Spotify";
        if (out.id.empty() && !out.uri.empty()) out.id = out.uri;
        // Never persist external stream URLs on Spotify items.
        out.stream.clear();
        out.server.clear();
        out.account.clear();
    } else if (mode == "local") {
        out.provider = "Local";
        if (out.id.empty()) out.id = out.localFile;
        out.stream.clear();
        out.server.clear();
        out.account.clear();
    } else {
        // Indie mode: never persist signed OpenSubsonic or credential-bearing stream URLs.
        const std::string lowProvider = lowerAscii(out.provider);
        if (lowProvider == "opensubsonic" || lowProvider == "spotify" || lowProvider == "jamendo") {
            out.stream.clear();
        } else {
            out.stream = sanitizeRemoteUrl(in.stream, true);
        }
    }
    return out;
}

void appendTrackJson(std::string &out, const MemoryTrack &t) {
    out.push_back('{');
    bool first = true;
    auto sep = [&] {
        if (!first) out.push_back(',');
        first = false;
    };
    auto str = [&](const char *k, const std::string &v) {
        if (v.empty()) return;
        sep();
        appendString(out, k);
        out.push_back(':');
        appendString(out, v);
    };
    auto num = [&](const char *k, std::int64_t v) {
        sep();
        appendString(out, k);
        out.push_back(':');
        out += std::to_string(v);
    };
    auto flag = [&](const char *k, bool v) {
        sep();
        appendString(out, k);
        out += v ? ":true" : ":false";
    };

    str("provider", t.provider);
    str("uri", t.uri);
    str("id", t.id);
    str("title", t.title);
    str("artist", t.artist);
    if (!t.artistCredits.empty()) {
        sep();
        out += "\"artistCredits\":[";
        for (std::size_t i = 0; i < t.artistCredits.size(); ++i) {
            if (i) out.push_back(',');
            out += "{\"name\":";
            appendString(out, t.artistCredits[i].name);
            if (!t.artistCredits[i].id.empty()) {
                out += ",\"id\":";
                appendString(out, t.artistCredits[i].id);
            }
            if (!t.artistCredits[i].uri.empty()) {
                out += ",\"uri\":";
                appendString(out, t.artistCredits[i].uri);
            }
            out.push_back('}');
        }
        out.push_back(']');
    }
    str("album", t.album);
    str("albumId", t.albumId);
    str("albumUri", t.albumUri);
    str("coverUrl", t.coverUrl);
    if (!t.coverUrlLarge.empty() && t.coverUrlLarge != t.coverUrl) str("coverUrlLarge", t.coverUrlLarge);
    str("genre", t.genre);
    str("localFile", t.localFile);
    str("stream", t.stream);
    str("server", t.server);
    str("account", t.account);
    if (t.durationMs > 0) num("durationMs", t.durationMs);
    if (t.year > 0) num("year", t.year);
    if (!t.playable) flag("playable", false);
    if (t.mixExternal) flag("mixExternal", true);
    if (t.queueAdded != 0) num("queueAdded", t.queueAdded);
    if (t.contextIndex >= 0) num("contextIndex", t.contextIndex);
    out.push_back('}');
}

bool parseArtistCredits(Scanner &s, std::vector<ArtistCredit> &credits) {
    if (!s.eat('[')) return false;
    if (s.eat(']')) return true;
    std::string key, value;
    do {
        if (!s.eat('{')) return false;
        ArtistCredit credit;
        if (!s.eat('}')) {
            do {
                if (!s.string(key) || !s.eat(':')) return false;
                if (key == "name") {
                    if (!s.string(credit.name)) return false;
                } else if (key == "id") {
                    if (!s.string(credit.id)) return false;
                } else if (key == "uri") {
                    if (!s.string(credit.uri)) return false;
                } else {
                    std::string_view ignored;
                    if (!s.raw(ignored, 2)) return false;
                }
            } while (s.eat(','));
            if (!s.eat('}')) return false;
        }
        if (credits.size() < kPlaybackMemoryMaxCredits) credits.push_back(std::move(credit));
    } while (s.eat(','));
    return s.eat(']');
}

bool parseTrackJson(Scanner &s, MemoryTrack &t) {
    if (!s.eat('{')) return false;
    if (s.eat('}')) return true;
    std::string key;
    std::int64_t number = 0;
    do {
        if (!s.string(key) || !s.eat(':')) return false;
        if (key == "provider") {
            if (!s.string(t.provider)) return false;
        } else if (key == "uri") {
            if (!s.string(t.uri)) return false;
        } else if (key == "id") {
            if (!s.string(t.id)) return false;
        } else if (key == "title") {
            if (!s.string(t.title)) return false;
        } else if (key == "artist") {
            if (!s.string(t.artist)) return false;
        } else if (key == "artistCredits") {
            if (!parseArtistCredits(s, t.artistCredits)) return false;
        } else if (key == "album") {
            if (!s.string(t.album)) return false;
        } else if (key == "albumId") {
            if (!s.string(t.albumId)) return false;
        } else if (key == "albumUri") {
            if (!s.string(t.albumUri)) return false;
        } else if (key == "coverUrl") {
            if (!s.string(t.coverUrl)) return false;
        } else if (key == "coverUrlLarge") {
            if (!s.string(t.coverUrlLarge)) return false;
        } else if (key == "genre") {
            if (!s.string(t.genre)) return false;
        } else if (key == "localFile") {
            if (!s.string(t.localFile)) return false;
        } else if (key == "stream") {
            if (!s.string(t.stream)) return false;
        } else if (key == "server") {
            if (!s.string(t.server)) return false;
        } else if (key == "account") {
            if (!s.string(t.account)) return false;
        } else if (key == "durationMs") {
            if (!s.integer(number)) return false;
            t.durationMs = clampInt(number, 0, kPlaybackMemoryMaxPositionMs);
        } else if (key == "year") {
            if (!s.integer(number)) return false;
            t.year = clampInt(number, 0, 3000);
        } else if (key == "playable") {
            if (!s.boolean(t.playable)) return false;
        } else if (key == "mixExternal") {
            if (!s.boolean(t.mixExternal)) return false;
        } else if (key == "queueAdded") {
            if (!s.integer(t.queueAdded)) return false;
        } else if (key == "contextIndex") {
            if (!s.integer(number)) return false;
            t.contextIndex = clampInt(number, -1, 100000);
        } else {
            std::string_view ignored;
            if (!s.raw(ignored, 1)) return false;
        }
    } while (s.eat(','));
    return s.eat('}');
}

}  // namespace

bool isSpotifyTrackUri(std::string_view uri) {
    constexpr std::string_view kPrefix = "spotify:track:";
    return uri.starts_with(kPrefix) && isSpotifyId22(uri.substr(kPrefix.size()));
}

bool isSpotifyPlayableUri(std::string_view uri) {
    if (isSpotifyTrackUri(uri)) return true;
    constexpr std::string_view kEp = "spotify:episode:";
    return uri.starts_with(kEp) && isSpotifyId22(uri.substr(kEp.size()));
}

std::string canonicalContextUri(std::string_view uri) {
    std::string s = clipText(uri, 256);
    if (s.empty()) return {};
    if (s.starts_with("spotify:internal:") || s == "spotify:web-api") return {};
    if (s.starts_with("spotify:user:")) {
        const std::size_t pl = s.find(":playlist:");
        if (pl != std::string::npos) {
            const std::string_view id = std::string_view(s).substr(pl + 10);
            if (isSpotifyId22(id)) return "spotify:playlist:" + std::string(id);
            return {};
        }
        if (s.ends_with(":collection") && s.size() > std::string_view("spotify:user::collection").size()) {
            return s;
        }
        return {};
    }
    if (s.starts_with("spotify:playlist:")) {
        return isSpotifyId22(std::string_view(s).substr(17)) ? s : std::string{};
    }
    if (s.starts_with("spotify:album:")) {
        return isSpotifyId22(std::string_view(s).substr(14)) ? s : std::string{};
    }
    if (s.starts_with("spotify:artist:")) {
        return isSpotifyId22(std::string_view(s).substr(15)) ? s : std::string{};
    }
    if (s.starts_with("spotify:show:")) {
        return isSpotifyId22(std::string_view(s).substr(13)) ? s : std::string{};
    }
    return {};
}

bool isSpotifyContextUri(std::string_view uri) {
    return !canonicalContextUri(uri).empty();
}

std::string inferContextType(std::string_view contextUri, std::string_view mode,
                             std::string_view existingType) {
    if (mode == "local") return "local";
    if (contextUri.starts_with("spotify:album:")) return "album";
    if (contextUri.starts_with("spotify:playlist:")) return "playlist";
    if (contextUri.starts_with("spotify:artist:")) return "artist";
    if (contextUri.starts_with("spotify:show:")) return "show";
    if (contextUri.starts_with("spotify:user:") && contextUri.ends_with(":collection")) return "liked";
    const std::string clean = clipText(existingType, 32);
    if (clean == "album" || clean == "playlist" || clean == "liked" ||
        clean == "artist" || clean == "queue" || clean == "local" || clean == "show") {
        return clean;
    }
    return mode == "indie" ? "queue" : "";
}

std::string sanitizeRemoteUrl(std::string_view url, bool allowStreamQuery) {
    std::string out = clipText(url, kPlaybackMemoryMaxUrlBytes);
    if (out.empty()) return {};
    if (!out.starts_with("https://")) return {};
    const std::size_t authorityEnd = out.find_first_of("/?#", 8);
    const std::string_view authority = authorityEnd == std::string_view::npos
        ? std::string_view(out).substr(8)
        : std::string_view(out).substr(8, authorityEnd - 8);
    if (authority.empty() || authority.find('@') != std::string_view::npos) return {};
    const std::size_t q = out.find('?');
    if (q != std::string::npos) {
        const std::size_t hash = out.find('#', q);
        const std::string_view query = hash == std::string_view::npos
            ? std::string_view(out).substr(q + 1)
            : std::string_view(out).substr(q + 1, hash - q - 1);
        if (!allowStreamQuery) {
            if (hasSensitiveQueryParam(query)) return {};
        } else if (hasSensitiveQueryParam(query)) {
            return {};
        }
    }
    return out;
}

bool MemoryTrack::validForMode(std::string_view mode) const {
    if (mode == "spotify") return isSpotifyPlayableUri(uri);
    if (mode == "local") return !localFile.empty();
    // indie
    if (!playable) return false;
    if (!localFile.empty()) return true;
    return !provider.empty() && (!id.empty() || !stream.empty());
}

bool MemoryTrack::matchesIdentity(const MemoryTrack &other, std::string_view mode) const {
    if (mode == "spotify") return !uri.empty() && uri == other.uri;
    if (mode == "local") return !localFile.empty() && localFile == other.localFile;
    if (!localFile.empty() || !other.localFile.empty()) return localFile == other.localFile;
    return provider == other.provider && !id.empty() && id == other.id;
}

bool PlaybackSnapshot::valid() const {
    return schemaVersion == kPlaybackMemorySchemaVersion &&
           (app == "tonalify" || app == "indie") &&
           (mode == "spotify" || mode == "local" || mode == "indie") &&
           current.validForMode(mode);
}

PlaybackSnapshot sanitizePlaybackMemory(const PlaybackSnapshot &in) {
    PlaybackSnapshot out;
    out.schemaVersion = kPlaybackMemorySchemaVersion;
    out.app = sanitizeApp(in.app);
    out.mode = sanitizeMode(in.mode, out.app);
    out.savedAtMs = std::max<std::int64_t>(0, in.savedAtMs);
    out.contextUri = out.mode == "spotify" ? canonicalContextUri(in.contextUri) : clipText(in.contextUri, 256);
    out.contextType = inferContextType(out.contextUri, out.mode, in.contextType);
    out.contextTitle = clipText(in.contextTitle);
    out.shuffle = out.mode == "spotify" && in.shuffle;
    out.repeatMode = out.mode == "spotify" ? sanitizeRepeat(in.repeatMode) : "off";
    out.mixRandom = out.mode == "spotify" && in.mixRandom;
    out.mixDiscovery = out.mode == "spotify" && in.mixDiscovery;
    out.queueOrdered = in.queueOrdered;
    out.current = sanitizeTrack(in.current, out.mode);

    if (!out.current.validForMode(out.mode)) {
        out.queue.clear();
        out.queueIndex = 0;
        out.positionMs = 0;
        return out;
    }

    if (out.contextTitle.empty() && out.contextType == "album" && !out.current.album.empty()) {
        out.contextTitle = out.current.album;
    }

    // Filter queue entries and locate current track.
    std::vector<MemoryTrack> cleaned;
    cleaned.reserve(std::min<std::size_t>(in.queue.size(), static_cast<std::size_t>(kQueueMaxEntries) + 64));
    int mappedIndex = -1;
    for (std::size_t i = 0; i < in.queue.size(); ++i) {
        MemoryTrack item = sanitizeTrack(in.queue[i], out.mode);
        if (!item.validForMode(out.mode)) continue;
        if (static_cast<int>(i) == in.queueIndex && item.matchesIdentity(out.current, out.mode)) {
            mappedIndex = static_cast<int>(cleaned.size());
        }
        cleaned.push_back(std::move(item));
    }

    if (mappedIndex < 0) {
        for (std::size_t i = 0; i < cleaned.size(); ++i) {
            if (cleaned[i].matchesIdentity(out.current, out.mode)) {
                mappedIndex = static_cast<int>(i);
                break;
            }
        }
    }

    if (cleaned.empty()) {
        cleaned.push_back(out.current);
        mappedIndex = 0;
    } else if (mappedIndex < 0) {
        cleaned.insert(cleaned.begin(), out.current);
        mappedIndex = 0;
    } else {
        // Keep the richest metadata on the current track entry.
        const MemoryTrack &atCursor = cleaned[static_cast<std::size_t>(mappedIndex)];
        if (out.current.title.empty()) out.current.title = atCursor.title;
        if (out.current.artist.empty()) out.current.artist = atCursor.artist;
        if (out.current.artistCredits.empty()) out.current.artistCredits = atCursor.artistCredits;
        if (out.current.album.empty()) out.current.album = atCursor.album;
        if (out.current.albumId.empty()) out.current.albumId = atCursor.albumId;
        if (out.current.albumUri.empty()) out.current.albumUri = atCursor.albumUri;
        if (out.current.coverUrl.empty()) out.current.coverUrl = atCursor.coverUrl;
        if (out.current.coverUrlLarge.empty()) out.current.coverUrlLarge = atCursor.coverUrlLarge;
        if (out.current.durationMs <= 0) out.current.durationMs = atCursor.durationMs;
        if (out.current.contextIndex < 0) out.current.contextIndex = atCursor.contextIndex;
        cleaned[static_cast<std::size_t>(mappedIndex)] = out.current;
    }

    // Cap queue to kQueueMaxEntries (500), prioritizing current and upcoming tracks
    // while retaining previous tracks when room allows.
    if (static_cast<int>(cleaned.size()) > kQueueMaxEntries) {
        const int total = static_cast<int>(cleaned.size());
        const int upcoming = total - mappedIndex;
        int start = 0;
        if (upcoming >= kQueueMaxEntries) {
            start = mappedIndex;
        } else {
            const int prevBudget = kQueueMaxEntries - upcoming;
            start = std::max(0, mappedIndex - prevBudget);
        }
        const int count = std::min(kQueueMaxEntries, total - start);
        out.queue.assign(cleaned.begin() + start, cleaned.begin() + start + count);
        out.queueIndex = mappedIndex - start;
    } else {
        out.queue = std::move(cleaned);
        out.queueIndex = mappedIndex;
    }

    // Any discovery or manual queue insertion means the running queue differs from the raw context.
    if (out.mode == "spotify") {
        for (const auto &item : out.queue) {
            if (item.mixExternal || item.queueAdded != 0) {
                out.queueOrdered = true;
                break;
            }
        }
        if (out.mixRandom || out.mixDiscovery || out.contextUri.empty()) {
            out.queueOrdered = true;
        }
    } else {
        out.queueOrdered = true;
    }

    const int maxPos = out.current.durationMs > 0 ? out.current.durationMs : kPlaybackMemoryMaxPositionMs;
    out.positionMs = clampInt(in.positionMs, 0, maxPos);
    return out;
}

std::string serializePlaybackMemory(const PlaybackSnapshot &in) {
    const PlaybackSnapshot snap = sanitizePlaybackMemory(in);
    if (!snap.valid()) return {};

    std::string out;
    out.reserve(512 + snap.queue.size() * 256);
    out += "{\"schemaVersion\":";
    out += std::to_string(snap.schemaVersion);
    out += ",\"app\":";
    appendString(out, snap.app);
    out += ",\"mode\":";
    appendString(out, snap.mode);
    out += ",\"savedAtMs\":";
    out += std::to_string(snap.savedAtMs);
    if (!snap.contextUri.empty()) {
        out += ",\"contextUri\":";
        appendString(out, snap.contextUri);
    }
    if (!snap.contextType.empty()) {
        out += ",\"contextType\":";
        appendString(out, snap.contextType);
    }
    if (!snap.contextTitle.empty()) {
        out += ",\"contextTitle\":";
        appendString(out, snap.contextTitle);
    }
    out += ",\"positionMs\":";
    out += std::to_string(snap.positionMs);
    out += ",\"queueIndex\":";
    out += std::to_string(snap.queueIndex);
    out += ",\"queueOrdered\":";
    out += snap.queueOrdered ? "true" : "false";
    if (snap.shuffle) out += ",\"shuffle\":true";
    if (snap.repeatMode != "off") {
        out += ",\"repeatMode\":";
        appendString(out, snap.repeatMode);
    }
    if (snap.mixRandom) out += ",\"mixRandom\":true";
    if (snap.mixDiscovery) out += ",\"mixDiscovery\":true";
    out += ",\"current\":";
    appendTrackJson(out, snap.current);
    out += ",\"queue\":[";
    for (std::size_t i = 0; i < snap.queue.size(); ++i) {
        if (i) out.push_back(',');
        appendTrackJson(out, snap.queue[i]);
    }
    out += "]}";
    if (out.size() > kPlaybackMemoryMaxBytes) return {};
    return out;
}

std::optional<PlaybackSnapshot> parsePlaybackMemory(std::string_view json) {
    if (json.empty() || json.size() > kPlaybackMemoryMaxBytes) return std::nullopt;
    Scanner s(json);
    if (!s.eat('{')) return std::nullopt;
    if (s.eat('}')) return std::nullopt;

    PlaybackSnapshot snap;
    bool hasSchema = false;
    bool hasCurrent = false;
    std::string key;
    std::int64_t number = 0;

    do {
        if (!s.string(key) || !s.eat(':')) return std::nullopt;
        if (key == "schemaVersion") {
            if (!s.integer(number) || number != kPlaybackMemorySchemaVersion) return std::nullopt;
            snap.schemaVersion = static_cast<int>(number);
            hasSchema = true;
        } else if (key == "app") {
            if (!s.string(snap.app)) return std::nullopt;
        } else if (key == "mode") {
            if (!s.string(snap.mode)) return std::nullopt;
        } else if (key == "savedAtMs") {
            if (!s.integer(snap.savedAtMs)) return std::nullopt;
        } else if (key == "contextUri") {
            if (!s.string(snap.contextUri)) return std::nullopt;
        } else if (key == "contextType") {
            if (!s.string(snap.contextType)) return std::nullopt;
        } else if (key == "contextTitle") {
            if (!s.string(snap.contextTitle)) return std::nullopt;
        } else if (key == "positionMs") {
            if (!s.integer(number)) return std::nullopt;
            snap.positionMs = clampInt(number, 0, kPlaybackMemoryMaxPositionMs);
        } else if (key == "queueIndex") {
            if (!s.integer(number)) return std::nullopt;
            snap.queueIndex = clampInt(number, 0, kQueueMaxEntries);
        } else if (key == "queueOrdered") {
            if (!s.boolean(snap.queueOrdered)) return std::nullopt;
        } else if (key == "shuffle") {
            if (!s.boolean(snap.shuffle)) return std::nullopt;
        } else if (key == "repeatMode") {
            if (!s.string(snap.repeatMode)) return std::nullopt;
        } else if (key == "mixRandom") {
            if (!s.boolean(snap.mixRandom)) return std::nullopt;
        } else if (key == "mixDiscovery") {
            if (!s.boolean(snap.mixDiscovery)) return std::nullopt;
        } else if (key == "current") {
            if (!parseTrackJson(s, snap.current)) return std::nullopt;
            hasCurrent = true;
        } else if (key == "queue") {
            if (!s.eat('[')) return std::nullopt;
            if (!s.eat(']')) {
                do {
                    MemoryTrack track;
                    if (!parseTrackJson(s, track)) return std::nullopt;
                    if (static_cast<int>(snap.queue.size()) < kQueueMaxEntries + 64) {
                        snap.queue.push_back(std::move(track));
                    }
                } while (s.eat(','));
                if (!s.eat(']')) return std::nullopt;
            }
        } else {
            std::string_view ignored;
            if (!s.raw(ignored, 1)) return std::nullopt;
        }
    } while (s.eat(','));

    if (!s.eat('}') || !s.atEnd() || !hasSchema || !hasCurrent) return std::nullopt;

    PlaybackSnapshot clean = sanitizePlaybackMemory(snap);
    if (!clean.valid()) return std::nullopt;
    return clean;
}

ResumePlan buildResumePlan(const PlaybackSnapshot &snapshot) {
    ResumePlan plan;
    const PlaybackSnapshot snap = sanitizePlaybackMemory(snapshot);
    if (!snap.valid()) return plan;

    int pos = std::max(0, snap.positionMs);
    if (snap.current.durationMs > 5000 && pos >= snap.current.durationMs - 1000) {
        pos = 0;
    }
    plan.positionMs = pos;
    plan.repeatMode = snap.repeatMode;

    if (snap.mode == "local") {
        plan.kind = ResumePlan::Kind::LocalFile;
        plan.localFile = snap.current.localFile;
        plan.offsetIndex = snap.queueIndex;
        return plan;
    }

    if (snap.mode == "indie") {
        plan.kind = !snap.current.localFile.empty() ? ResumePlan::Kind::LocalFile : ResumePlan::Kind::IndieStream;
        plan.localFile = snap.current.localFile;
        plan.offsetIndex = snap.queueIndex;
        return plan;
    }

    // Spotify playback resume plan.
    plan.trackUri = snap.current.uri;
    std::vector<std::string> uris;
    uris.reserve(snap.queue.size());
    int mappedIndex = -1;
    int occurrences = 0;
    for (std::size_t i = 0; i < snap.queue.size() && static_cast<int>(uris.size()) < kQueueMaxEntries; ++i) {
        if (!isSpotifyPlayableUri(snap.queue[i].uri)) continue;
        if (snap.queue[i].uri == snap.current.uri) ++occurrences;
        if (static_cast<int>(i) == snap.queueIndex) mappedIndex = static_cast<int>(uris.size());
        uris.push_back(snap.queue[i].uri);
    }

    const bool hasCollectionContext =
        !snap.contextUri.empty() &&
        (snap.contextUri.starts_with("spotify:album:") ||
         snap.contextUri.starts_with("spotify:playlist:") ||
         (snap.contextUri.starts_with("spotify:user:") && snap.contextUri.ends_with(":collection")));

    if (!snap.queueOrdered && hasCollectionContext) {
        plan.kind = ResumePlan::Kind::Context;
        plan.contextUri = snap.contextUri;
        plan.shuffle = snap.shuffle;
        plan.uris = std::move(uris);
        if (occurrences > 1 && snap.current.contextIndex >= 0) {
            plan.offsetIndex = snap.current.contextIndex;
            plan.useOffsetIndex = true;
        } else {
            plan.offsetIndex = snap.current.contextIndex >= 0 ? snap.current.contextIndex
                                                              : std::max(0, mappedIndex);
            plan.useOffsetIndex = false;
        }
        return plan;
    }

    if (!uris.empty()) {
        if (mappedIndex < 0) {
            uris.insert(uris.begin(), snap.current.uri);
            if (static_cast<int>(uris.size()) > kQueueMaxEntries) uris.resize(kQueueMaxEntries);
            mappedIndex = 0;
        }
        plan.kind = ResumePlan::Kind::Queue;
        plan.uris = std::move(uris);
        plan.offsetIndex = mappedIndex;
        plan.useOffsetIndex = true;
        plan.shuffle = false;
        return plan;
    }

    plan.kind = ResumePlan::Kind::SingleTrack;
    plan.uris = {snap.current.uri};
    plan.offsetIndex = 0;
    return plan;
}

std::string androidRestoreCommand(const PlaybackSnapshot &snapshot) {
    const ResumePlan plan = buildResumePlan(snapshot);
    if (plan.kind == ResumePlan::Kind::Context) {
        return "restore|" + std::to_string(plan.positionMs) + "|" + plan.trackUri +
               "|context|" + std::to_string(std::max(0, plan.offsetIndex)) + "|" + plan.contextUri;
    }
    if (plan.kind == ResumePlan::Kind::Queue && !plan.uris.empty()) {
        std::string joined;
        joined.reserve(plan.uris.size() * 37);
        for (std::size_t i = 0; i < plan.uris.size(); ++i) {
            if (i) joined.push_back(',');
            joined += plan.uris[i];
        }
        return "restore|" + std::to_string(plan.positionMs) + "|" + plan.trackUri +
               "|queue|" + std::to_string(std::max(0, plan.offsetIndex)) + "|" + joined;
    }
    if (plan.kind == ResumePlan::Kind::SingleTrack) {
        return "restore|" + std::to_string(plan.positionMs) + "|" + plan.trackUri + "|" + plan.trackUri;
    }
    return {};
}

bool shouldPreserveRestoredState(bool restoredPending, bool remotePlaying) {
    return restoredPending && !remotePlaying;
}

bool spotifyWindowBlocksEditing(bool deviceQueueKnown, bool windowPartial) {
    return windowPartial && !deviceQueueKnown;
}

int nearestOccurrence(const std::vector<MemoryTrack> &queue, int cursor, const MemoryTrack &track,
                      std::string_view mode) {
    const int size = static_cast<int>(queue.size());
    if (size == 0) return -1;
    const int from = std::clamp(cursor, 0, size - 1);
    for (int distance = 0; distance < size; ++distance) {
        for (const int at : {from + distance, from - distance}) {
            if (at >= 0 && at < size && queue[static_cast<std::size_t>(at)].matchesIdentity(track, mode)) return at;
        }
    }
    return -1;
}

PlaybackSnapshot mergePlaybackMemory(const std::optional<PlaybackSnapshot> &saved,
                                     const PlaybackSnapshot &fresh, QueueOrigin origin) {
    const PlaybackSnapshot next = sanitizePlaybackMemory(fresh);
    if (origin == QueueOrigin::Known || !saved || !next.valid()) return next;
    const PlaybackSnapshot previous = sanitizePlaybackMemory(*saved);
    if (!previous.valid() || previous.app != next.app || previous.mode != next.mode) return next;
    if (origin == QueueOrigin::Unknown && !next.contextUri.empty() && next.contextUri != previous.contextUri)
        return next;

    PlaybackSnapshot out = previous;
    out.savedAtMs = next.savedAtMs;
    out.positionMs = next.positionMs;
    if (origin == QueueOrigin::Unknown) {
        out.shuffle = next.shuffle;
        out.repeatMode = next.repeatMode;
        if (!next.contextTitle.empty()) out.contextTitle = next.contextTitle;
    }
    int at = nearestOccurrence(previous.queue, previous.queueIndex, next.current, next.mode);
    if (at < 0 && previous.queue.size() < 2) {
        out.queue = {next.current};
        out.current = next.current;
        at = 0;
    } else if (at < 0) {
        // Fora da lista: só a fila explícita consegue retomar nesse ponto.
        out.queueOrdered = true;
        at = previous.queueIndex + 1;
        out.queue.insert(out.queue.begin() + at, next.current);
        out.current = next.current;
    } else {
        const MemoryTrack &row = previous.queue[static_cast<std::size_t>(at)];
        if (row.title.empty()) {
            out.queue[static_cast<std::size_t>(at)].title = next.current.title;
            out.queue[static_cast<std::size_t>(at)].artist = next.current.artist;
        }
        out.current = out.queue[static_cast<std::size_t>(at)];
    }
    out.queueIndex = at;
    return sanitizePlaybackMemory(out);
}

}  // namespace tonal::playback
