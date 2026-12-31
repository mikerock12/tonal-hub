#include "playback/PlaybackMemory.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace tonal::playback;

int g_checks = 0;

void require(bool condition, const char *message) {
    ++g_checks;
    if (!condition) {
        std::cerr << "FAIL [" << g_checks << "]: " << message << "\n";
        std::exit(1);
    }
}

std::string makeSpotifyId(int n) {
    std::string s = std::to_string(n);
    while (s.size() < 22) s = "0" + s;
    return s.substr(s.size() - 22);
}

MemoryTrack spotifyTrack(int n, const std::string &title, const std::string &artist = "Band",
                         const std::string &album = "Album", int durationMs = 210000) {
    MemoryTrack t;
    t.provider = "Spotify";
    t.uri = "spotify:track:" + makeSpotifyId(n);
    t.id = t.uri;
    t.title = title;
    t.artist = artist;
    t.artistCredits.push_back({artist, makeSpotifyId(1000 + n), "spotify:artist:" + makeSpotifyId(1000 + n)});
    t.album = album;
    t.albumId = makeSpotifyId(2000 + n);
    t.albumUri = "spotify:album:" + t.albumId;
    t.coverUrl = "https://i.scdn.co/image/cover" + std::to_string(n);
    t.coverUrlLarge = "https://i.scdn.co/image/cover_lg_" + std::to_string(n);
    t.durationMs = durationMs;
    t.year = 1994;
    t.playable = true;
    return t;
}

}  // namespace

int main() {
    // 1. Spotify album context round-trip + ResumePlan::Kind::Context + Android restore command.
    {
        PlaybackSnapshot snap;
        snap.app = "tonalify";
        snap.mode = "spotify";
        snap.savedAtMs = 1765100000000LL;
        snap.contextUri = "spotify:album:" + makeSpotifyId(900);
        snap.contextTitle = "Live Through This";
        snap.positionMs = 64250;
        snap.queueIndex = 2;
        snap.queueOrdered = false;
        snap.shuffle = true;
        snap.repeatMode = "context";
        for (int i = 0; i < 6; ++i) snap.queue.push_back(spotifyTrack(i, "Song " + std::to_string(i)));
        snap.current = snap.queue[2];

        const std::string json = serializePlaybackMemory(snap);
        require(!json.empty(), "album snapshot serializes");
        const auto parsed = parsePlaybackMemory(json);
        require(parsed.has_value(), "album snapshot parses");
        require(parsed->app == "tonalify" && parsed->mode == "spotify", "app and mode preserved");
        require(parsed->contextUri == snap.contextUri, "album contextUri preserved");
        require(parsed->contextType == "album", "album contextType inferred");
        require(parsed->contextTitle == "Live Through This", "album contextTitle preserved");
        require(parsed->positionMs == 64250, "exact position preserved");
        require(parsed->queue.size() == 6 && parsed->queueIndex == 2, "full album queue and cursor preserved");
        require(!parsed->queueOrdered, "unmodified album remains context-driven");
        require(parsed->shuffle && parsed->repeatMode == "context", "shuffle and repeat preserved");

        const ResumePlan plan = buildResumePlan(*parsed);
        require(plan.kind == ResumePlan::Kind::Context, "unmodified album resumes by context");
        require(plan.contextUri == snap.contextUri, "plan carries contextUri");
        require(plan.trackUri == snap.current.uri, "plan carries trackUri");
        require(plan.positionMs == 64250, "plan carries exact positionMs");
        require(plan.shuffle && plan.repeatMode == "context", "plan carries shuffle and repeat");

        const std::string cmd = androidRestoreCommand(*parsed);
        require(cmd == "restore|64250|" + snap.current.uri + "|context|2|" + snap.contextUri,
                "android context restore command exact");
    }

    // 2. Spotify playlist with Descoberta 2+1 / manual addition -> forced queueOrdered + Kind::Queue.
    {
        PlaybackSnapshot snap;
        snap.app = "tonalify";
        snap.mode = "spotify";
        snap.savedAtMs = 1765100001000LL;
        snap.contextUri = "spotify:user:alice:playlist:" + makeSpotifyId(777);
        snap.contextTitle = "Treino Pesado";
        snap.positionMs = 91000;
        snap.queueIndex = 1;
        snap.queueOrdered = false;  // should be upgraded to true because of mixExternal
        snap.repeatMode = "track";
        snap.mixDiscovery = true;
        snap.queue.push_back(spotifyTrack(10, "Original 1"));
        snap.queue.push_back(spotifyTrack(11, "Original 2"));
        auto ext = spotifyTrack(12, "Discovery 1", "New Band");
        ext.mixExternal = true;
        snap.queue.push_back(ext);
        auto manual = spotifyTrack(13, "Manual Added");
        manual.queueAdded = 1;
        snap.queue.push_back(manual);
        snap.current = snap.queue[1];

        const auto parsed = parsePlaybackMemory(serializePlaybackMemory(snap));
        require(parsed.has_value(), "discovery queue parses");
        require(parsed->contextUri == "spotify:playlist:" + makeSpotifyId(777),
                "legacy user playlist uri canonicalized");
        require(parsed->contextType == "playlist", "playlist type inferred");
        require(parsed->queueOrdered, "mixExternal/mixDiscovery forces ordered queue");
        require(parsed->queue[2].mixExternal, "mixExternal preserved");
        require(parsed->queue[3].queueAdded == 1, "queueAdded preserved");

        const ResumePlan plan = buildResumePlan(*parsed);
        require(plan.kind == ResumePlan::Kind::Queue, "modified queue resumes as ordered queue");
        require(plan.uris.size() == 4 && plan.offsetIndex == 1 && plan.useOffsetIndex,
                "ordered queue preserves previous + current + discovery + manual");
        require(plan.positionMs == 91000 && plan.repeatMode == "track" && !plan.shuffle,
                "ordered queue preserves position and repeat without reshuffling");

        const std::string cmd = androidRestoreCommand(*parsed);
        require(cmd.rfind("restore|91000|" + snap.current.uri + "|queue|1|", 0) == 0,
                "android queue restore command keeps exact cursor");
    }

    // 3. Duplicate track in unmodified playlist uses contextIndex offset.
    {
        PlaybackSnapshot snap;
        snap.app = "tonalify";
        snap.mode = "spotify";
        snap.contextUri = "spotify:playlist:" + makeSpotifyId(555);
        snap.queueOrdered = false;
        auto a = spotifyTrack(20, "Repeat Me");
        a.contextIndex = 0;
        auto b = spotifyTrack(21, "Middle");
        b.contextIndex = 1;
        auto c = spotifyTrack(20, "Repeat Me");
        c.contextIndex = 2;
        snap.queue = {a, b, c};
        snap.queueIndex = 2;
        snap.current = c;
        snap.positionMs = 15000;

        const ResumePlan plan = buildResumePlan(snap);
        require(plan.kind == ResumePlan::Kind::Context, "duplicate playlist resumes context");
        require(plan.useOffsetIndex && plan.offsetIndex == 2, "duplicate track picks exact contextIndex");
    }

    // 4. Queue > 500 entries is bounded to kQueueMaxEntries (500) keeping current + upcoming.
    {
        PlaybackSnapshot snap;
        snap.app = "tonalify";
        snap.mode = "spotify";
        snap.queueOrdered = true;
        for (int i = 0; i < 650; ++i) snap.queue.push_back(spotifyTrack(i, "Track " + std::to_string(i)));
        snap.queueIndex = 120;
        snap.current = snap.queue[120];
        snap.positionMs = 30000;

        const auto clean = sanitizePlaybackMemory(snap);
        require(static_cast<int>(clean.queue.size()) == kQueueMaxEntries, "queue capped at 500");
        require(clean.queueIndex >= 0 && clean.queueIndex < kQueueMaxEntries, "queueIndex valid after cap");
        require(clean.queue[static_cast<std::size_t>(clean.queueIndex)].uri == snap.current.uri,
                "current track stays at queueIndex after cap");
        // Upcoming count from 120 to 649 is 530 >= 500 -> window starts at 120 (index 0).
        require(clean.queueIndex == 0, "prioritizes upcoming tracks when >= 500 remain");
    }

    // 5. Near-end position resets to 0 on resume, mid-track stays exact.
    {
        PlaybackSnapshot snap;
        snap.app = "tonalify";
        snap.mode = "spotify";
        snap.current = spotifyTrack(40, "Ending", "Band", "Alb", 180000);
        snap.positionMs = 179600;
        const ResumePlan plan = buildResumePlan(snap);
        require(plan.positionMs == 0, "within 1s of track end resumes from 0");
    }

    // 6. Security & privacy sanitization: never persist credentials, tokens, userInfo, or path traversal.
    {
        PlaybackSnapshot snap;
        snap.app = "indie";
        snap.mode = "indie";
        snap.contextTitle = "Show 1995";
        snap.positionMs = 45000;
        MemoryTrack sub;
        sub.provider = "OpenSubsonic";
        sub.id = "song-99";
        sub.title = "Bandcamp Track";
        sub.artist = "Indie Band";
        sub.server = "https://music.example.com";
        sub.account = "maicon";
        sub.stream = "https://music.example.com/rest/stream.view?u=maicon&t=secretmd5&s=salt&id=song-99";
        sub.coverUrl = "https://user:pass@music.example.com/cover.jpg";
        sub.playable = true;

        MemoryTrack audius;
        audius.provider = "Audius";
        audius.id = "aud-123";
        audius.title = "Public Track";
        audius.artist = "Artist";
        audius.stream = "https://api.audius.co/v1/tracks/aud-123/stream?app_name=IndieTonal";
        audius.coverUrl = "https://creatornode.audius.co/art.jpg";
        audius.playable = true;

        MemoryTrack badToken;
        badToken.provider = "Internet Archive";
        badToken.id = "arch-1";
        badToken.title = "Leak Test";
        badToken.stream = "https://archive.org/download/x/y.mp3?access_token=topsecret";
        badToken.playable = true;

        MemoryTrack jamendo;
        jamendo.provider = "Jamendo";
        jamendo.id = "jam-1";
        jamendo.title = "Jam Track";
        jamendo.stream = "https://prod-1.storage.jamendo.com/track.mp3?client_id=abc";
        jamendo.playable = true;

        snap.queue = {sub, audius, badToken, jamendo};
        snap.queueIndex = 0;
        snap.current = sub;

        const std::string json = serializePlaybackMemory(snap);
        require(json.find("secretmd5") == std::string::npos, "OpenSubsonic token never serialized");
        require(json.find("user:pass") == std::string::npos, "URL userInfo never serialized");
        require(json.find("topsecret") == std::string::npos, "access_token query never serialized");
        require(json.find("client_id") == std::string::npos, "Jamendo client_id never serialized");

        const auto parsed = parsePlaybackMemory(json);
        require(parsed.has_value(), "sanitized indie queue parses");
        require(parsed->queue[0].stream.empty(), "OpenSubsonic stream stripped");
        require(parsed->queue[0].server == "https://music.example.com" && parsed->queue[0].account == "maicon",
                "OpenSubsonic non-secret server/account kept for identity check");
        require(parsed->queue[1].stream == audius.stream, "public Audius stream preserved");
        require(parsed->queue[2].stream.empty(), "query with access_token stripped");
        require(parsed->queue[3].stream.empty(), "Jamendo stream stripped (re-fetched via id)");

        const ResumePlan plan = buildResumePlan(*parsed);
        require(plan.kind == ResumePlan::Kind::IndieStream && plan.positionMs == 45000 && plan.offsetIndex == 0,
                "indie resume plan keeps stream mode, position, and index");
    }

    // 7. Local file traversal rejected; valid local file accepted.
    {
        PlaybackSnapshot bad;
        bad.app = "tonalify";
        bad.mode = "local";
        bad.current.provider = "Local";
        bad.current.localFile = "C:/Music/../../secret.flac";
        require(serializePlaybackMemory(bad).empty(), "path traversal rejected");

        PlaybackSnapshot good;
        good.app = "tonalify";
        good.mode = "local";
        good.positionMs = 12000;
        good.current.provider = "Local";
        good.current.title = "demo.flac";
        good.current.localFile = "C:/Music/demo.flac";
        good.current.durationMs = 120000;
        const auto parsed = parsePlaybackMemory(serializePlaybackMemory(good));
        require(parsed.has_value() && parsed->mode == "local", "valid local file saved and parsed");
        const ResumePlan plan = buildResumePlan(*parsed);
        require(plan.kind == ResumePlan::Kind::LocalFile && plan.localFile == "C:/Music/demo.flac" &&
                    plan.positionMs == 12000,
                "local resume plan carries path and position");
    }

    // 8. Corrupt, wrong schema, internal contexts, and oversized JSON rejected cleanly.
    {
        require(!parsePlaybackMemory("").has_value(), "empty rejected");
        require(!parsePlaybackMemory("{broken").has_value(), "malformed rejected");
        require(!parsePlaybackMemory("{\"schemaVersion\":99,\"app\":\"tonalify\",\"mode\":\"spotify\",\"current\":{\"uri\":\"spotify:track:0000000000000000000001\"}}").has_value(),
                "future/wrong schemaVersion rejected");
        std::string huge(kPlaybackMemoryMaxBytes + 16, ' ');
        require(!parsePlaybackMemory(huge).has_value(), "oversized payload rejected");
        require(canonicalContextUri("spotify:internal:autoplay").empty(), "internal context rejected");
        require(canonicalContextUri("spotify:web-api").empty(), "web-api context rejected");
    }

    // 9. Restored state preservation rule.
    {
        require(shouldPreserveRestoredState(true, false), "preserve restored when remote paused/204");
        require(!shouldPreserveRestoredState(true, true), "adopt live playback when remote is playing");
        require(!shouldPreserveRestoredState(false, false), "do not preserve when not restored");
    }

    // 10. A queue this device already accepted is not locked by a partial Spotify window.
    {
        require(!spotifyWindowBlocksEditing(true, true), "known device queue stays editable");
        require(!spotifyWindowBlocksEditing(true, false), "known complete queue stays editable");
        require(spotifyWindowBlocksEditing(false, true), "unknown partial window stays locked");
        require(!spotifyWindowBlocksEditing(false, false), "complete unknown window is editable");
    }

    // 11. 0.29.0: gravar só a música atual não apaga a fila salva.
    {
        const auto queueOf = [](int count, int index, int position) {
            PlaybackSnapshot s;
            s.app = "tonalify";
            s.mode = "spotify";
            s.contextUri = "spotify:playlist:" + makeSpotifyId(700);
            s.contextTitle = "Estrada";
            s.positionMs = position;
            s.queueIndex = index;
            for (int i = 0; i < count; ++i) s.queue.push_back(spotifyTrack(i, "Song " + std::to_string(i)));
            s.current = s.queue[static_cast<std::size_t>(index)];
            return s;
        };
        const auto alone = [](const MemoryTrack &track, const std::string &context, int position) {
            PlaybackSnapshot s;
            s.app = "tonalify";
            s.mode = "spotify";
            s.contextUri = context;
            s.positionMs = position;
            s.current = track;
            s.queue = {track};
            return s;
        };
        const PlaybackSnapshot saved = queueOf(40, 12, 91000);
        // Tela reaberta com a música tocando: o app só conhece a música atual.
        const auto reopened = mergePlaybackMemory(saved, alone(saved.queue[12], "", 95000), QueueOrigin::Unknown);
        require(reopened.queue.size() == 40 && reopened.queueIndex == 12, "reopened screen keeps the whole queue");
        require(reopened.positionMs == 95000 && reopened.contextUri == saved.contextUri, "reopened screen updates only the position");
        const auto advanced = mergePlaybackMemory(saved, alone(spotifyTrack(14, "Song 14"), "", 3000), QueueOrigin::Advance);
        require(advanced.queue.size() == 40 && advanced.queueIndex == 14 && advanced.positionMs == 3000, "background advance moves the cursor");
        const auto back = mergePlaybackMemory(saved, alone(spotifyTrack(11, "Song 11"), saved.contextUri, 0), QueueOrigin::Unknown);
        require(back.queue.size() == 40 && back.queueIndex == 11, "previous track keeps the queue");
        const auto guest = mergePlaybackMemory(saved, alone(spotifyTrack(90, "Guest"), "", 0), QueueOrigin::Unknown);
        require(guest.queue.size() == 41 && guest.queueIndex == 13 && guest.queue[13].title == "Guest" && guest.queueOrdered,
                "a guest song enters after the current one");
        require(guest.queue[12].title == "Song 12" && guest.queue[14].title == "Song 13", "guest song keeps its neighbours");
        const auto other = mergePlaybackMemory(saved, alone(spotifyTrack(90, "Other"), "spotify:album:" + makeSpotifyId(5), 0), QueueOrigin::Unknown);
        require(other.queue.size() == 1 && other.contextUri == "spotify:album:" + makeSpotifyId(5), "another context replaces the memory");
        const auto chosen = mergePlaybackMemory(saved, alone(saved.queue[12], "", 0), QueueOrigin::Known);
        require(chosen.queue.size() == 1 && chosen.positionMs == 0, "a chosen single song is written as is");
        require(mergePlaybackMemory(std::nullopt, alone(saved.queue[3], "", 10), QueueOrigin::Unknown).queue.size() == 1, "nothing saved yet");
        PlaybackSnapshot full = queueOf(kQueueMaxEntries, 499, 10);
        const auto capped = mergePlaybackMemory(full, alone(spotifyTrack(900, "Late"), "", 0), QueueOrigin::Advance);
        require(static_cast<int>(capped.queue.size()) == kQueueMaxEntries && capped.queue[static_cast<std::size_t>(capped.queueIndex)].title == "Late",
                "insertion respects the 500 limit");
        // Repetidas: vale a ocorrência mais próxima do cursor.
        PlaybackSnapshot twice = queueOf(10, 7, 0);
        twice.queue[1] = twice.queue[8] = spotifyTrack(50, "Twice");
        require(nearestOccurrence(twice.queue, 7, spotifyTrack(50, "Twice"), "spotify") == 8, "nearest repeated song ahead");
        require(nearestOccurrence(twice.queue, 2, spotifyTrack(50, "Twice"), "spotify") == 1, "nearest repeated song behind");
        require(nearestOccurrence(twice.queue, 3, spotifyTrack(77, "None"), "spotify") == -1, "absent song");
    }

    std::cout << "PLAYBACK_MEMORY_CHECKS_PASS (" << g_checks << " checks)\n";
    return 0;
}
