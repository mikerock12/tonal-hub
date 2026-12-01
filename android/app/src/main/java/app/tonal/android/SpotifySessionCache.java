package app.tonal.android;

import java.net.URI;
import java.nio.charset.StandardCharsets;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;
import java.util.function.LongSupplier;

/**
 * Bounded, credential-free session GET cache for Spotify Web API catalog and
 * library responses. Never caches real-time playback/queue/device state or
 * general search results, and provides stale-while-429 fallback when Spotify
 * quota or rate limits are active.
 */
final class SpotifySessionCache {
    private static final String HEADER = "TONAL_SCACHE_1";
    private static final int MAX_ENTRIES = 64;
    private static final int MAX_ENTRY_BYTES = 128 * 1024;
    private static final int MAX_TOTAL_BYTES = 2 * 1024 * 1024;
    private static final long STALE_MAX_MS = 7L * 86_400_000L;

    private static final class Entry {
        final String json;
        final long savedAt;
        final long ttlMs;
        final int byteLen;

        Entry(String json, long savedAt, long ttlMs, int byteLen) {
            this.json = json;
            this.savedAt = savedAt;
            this.ttlMs = ttlMs;
            this.byteLen = byteLen;
        }
    }

    private final LongSupplier clock;
    private final LinkedHashMap<String, Entry> entries = new LinkedHashMap<>(MAX_ENTRIES, 0.75f, true);
    private int epoch;
    private int totalBytes;
    private boolean dirty;

    SpotifySessionCache() {
        this(System::currentTimeMillis);
    }

    SpotifySessionCache(LongSupplier clock) {
        this.clock = clock;
    }

    static String pathOf(String url) {
        if (url == null || !url.startsWith("https://api.spotify.com/v1/")) return "";
        try {
            String path = URI.create(url).getPath();
            return path == null ? "" : path;
        } catch (IllegalArgumentException ignored) {
            return "";
        }
    }

    /** Fresh cache TTL in milliseconds for cacheable GET endpoints, or 0 if uncacheable. */
    static long freshTtlMs(String url) {
        String path = pathOf(url);
        if (path.isEmpty()) return 0;
        // Real-time player, queue, device state, and ad-hoc searches are never cached here.
        if (path.equals("/v1/me/player") || path.equals("/v1/me/player/queue")
                || path.equals("/v1/me/player/devices") || path.equals("/v1/search")) {
            return 0;
        }
        if (path.equals("/v1/me/playlists") || path.equals("/v1/me/albums")
                || path.equals("/v1/me/tracks") || path.equals("/v1/me/player/recently-played")
                || path.equals("/v1/me/library/contains")) {
            return 300_000L; // 5 min
        }
        if (path.equals("/v1/me/following")) {
            return 600_000L; // 10 min
        }
        if (path.startsWith("/v1/me/top/")) {
            return 1_800_000L; // 30 min
        }
        if (path.matches("/v1/albums/[A-Za-z0-9]+(/tracks)?")) {
            return 600_000L; // 10 min
        }
        if (path.matches("/v1/playlists/[A-Za-z0-9]+(/(items|tracks))?")) {
            return 600_000L; // 10 min
        }
        if (path.matches("/v1/artists/[A-Za-z0-9]+/albums")) {
            return 600_000L; // 10 min
        }
        if (path.matches("/v1/artists/[A-Za-z0-9]+")) {
            return 900_000L; // 15 min
        }
        return 0;
    }

    synchronized int epoch() {
        return epoch;
    }

    synchronized String cachedFresh(String url) {
        return lookup(url, false);
    }

    synchronized String cachedStale(String url) {
        return lookup(url, true);
    }

    private String lookup(String url, boolean allowStale) {
        if (freshTtlMs(url) <= 0) return null;
        Entry entry = entries.get(url);
        if (entry == null) return null;
        long age = clock.getAsLong() - entry.savedAt;
        if (age < 0 || age > STALE_MAX_MS) {
            entries.remove(url);
            totalBytes -= entry.byteLen;
            dirty = true;
            return null;
        }
        if (!allowStale && age >= entry.ttlMs) return null;
        return entry.json;
    }

    synchronized boolean remember(String url, String json) {
        return remember(url, json, epoch);
    }

    synchronized boolean remember(String url, String json, int expectedEpoch) {
        if (expectedEpoch != epoch || url == null || json == null) return false;
        if (url.indexOf('\t') >= 0 || url.indexOf('\n') >= 0 || url.indexOf('\r') >= 0) return false;
        long ttl = freshTtlMs(url);
        if (ttl <= 0) return false;
        int byteLen = json.getBytes(StandardCharsets.UTF_8).length;
        if (byteLen <= 0 || byteLen > MAX_ENTRY_BYTES) return false;
        Entry old = entries.remove(url);
        if (old != null) totalBytes -= old.byteLen;

        long now = clock.getAsLong();
        pruneExpired(now);
        while ((entries.size() >= MAX_ENTRIES || totalBytes + byteLen > MAX_TOTAL_BYTES) && !entries.isEmpty()) {
            Iterator<Map.Entry<String, Entry>> it = entries.entrySet().iterator();
            Map.Entry<String, Entry> eldest = it.next();
            it.remove();
            totalBytes -= eldest.getValue().byteLen;
        }
        entries.put(url, new Entry(json, now, ttl, byteLen));
        totalBytes += byteLen;
        dirty = true;
        return true;
    }

    private void pruneExpired(long now) {
        Iterator<Map.Entry<String, Entry>> it = entries.entrySet().iterator();
        while (it.hasNext()) {
            Entry e = it.next().getValue();
            long age = now - e.savedAt;
            if (age < 0 || age > STALE_MAX_MS) {
                it.remove();
                totalBytes -= e.byteLen;
                dirty = true;
            }
        }
    }

    synchronized boolean invalidateForMutation(String method, String url) {
        if (method == null || url == null) return false;
        String verb = method.toUpperCase(Locale.ROOT);
        if (verb.equals("GET") || verb.equals("HEAD")) return false;
        String path = pathOf(url);
        if (path.isEmpty()) return false;
        boolean changed = false;
        String playlistPrefix = null;
        if (path.startsWith("/v1/playlists/")) {
            String[] parts = path.split("/", -1);
            if (parts.length > 3 && !parts[3].isEmpty()) {
                playlistPrefix = "/v1/playlists/" + parts[3];
            }
        }
        Iterator<Map.Entry<String, Entry>> it = entries.entrySet().iterator();
        while (it.hasNext()) {
            Map.Entry<String, Entry> item = it.next();
            String entryPath = pathOf(item.getKey());
            boolean drop = false;
            if (path.startsWith("/v1/me/library")) {
                drop = entryPath.equals("/v1/me/library/contains")
                        || entryPath.equals("/v1/me/tracks")
                        || entryPath.equals("/v1/me/albums")
                        || entryPath.equals("/v1/me/following")
                        || entryPath.equals("/v1/me/playlists");
            } else if (path.equals("/v1/me/playlists")) {
                drop = entryPath.equals("/v1/me/playlists")
                        || entryPath.equals("/v1/me/player/recently-played");
            } else if (playlistPrefix != null) {
                drop = entryPath.equals(playlistPrefix)
                        || entryPath.startsWith(playlistPrefix + "/")
                        || entryPath.equals("/v1/me/playlists")
                        || entryPath.equals("/v1/me/player/recently-played");
            }
            if (drop) {
                totalBytes -= item.getValue().byteLen;
                it.remove();
                changed = true;
            }
        }
        if (changed) dirty = true;
        return changed;
    }

    synchronized void clear() {
        epoch++;
        entries.clear();
        totalBytes = 0;
        dirty = true;
    }

    synchronized boolean takeDirty() {
        boolean was = dirty;
        dirty = false;
        return was;
    }

    synchronized String serialize() {
        long now = clock.getAsLong();
        pruneExpired(now);
        StringBuilder out = new StringBuilder();
        out.append(HEADER).append('\n');
        for (Map.Entry<String, Entry> item : entries.entrySet()) {
            Entry e = item.getValue();
            out.append(item.getKey()).append('\t')
               .append(e.savedAt).append('\t')
               .append(e.ttlMs).append('\t')
               .append(e.json.length()).append('\n')
               .append(e.json).append('\n');
        }
        return out.toString();
    }

    synchronized void restore(String raw) {
        if (raw == null || !raw.startsWith(HEADER + "\n")) return;
        entries.clear();
        totalBytes = 0;
        long now = clock.getAsLong();
        int pos = HEADER.length() + 1;
        int len = raw.length();
        while (pos < len && entries.size() < MAX_ENTRIES) {
            int nl = raw.indexOf('\n', pos);
            if (nl < 0) break;
            String meta = raw.substring(pos, nl);
            pos = nl + 1;
            String[] fields = meta.split("\t", -1);
            if (fields.length != 4) break;
            String url = fields[0];
            long savedAt, ttlMs;
            int charLen;
            try {
                savedAt = Long.parseLong(fields[1]);
                ttlMs = Long.parseLong(fields[2]);
                charLen = Integer.parseInt(fields[3]);
            } catch (NumberFormatException bad) {
                break;
            }
            if (charLen <= 0 || pos + charLen > len) break;
            String body = raw.substring(pos, pos + charLen);
            pos += charLen;
            if (pos < len && raw.charAt(pos) == '\n') pos++;
            long expectedTtl = freshTtlMs(url);
            long age = now - savedAt;
            if (expectedTtl <= 0 || age < 0 || age > STALE_MAX_MS) continue;
            int byteLen = body.getBytes(StandardCharsets.UTF_8).length;
            if (byteLen > MAX_ENTRY_BYTES || totalBytes + byteLen > MAX_TOTAL_BYTES) continue;
            Entry prev = entries.remove(url);
            if (prev != null) totalBytes -= prev.byteLen;
            entries.put(url, new Entry(body, savedAt, ttlMs > 0 ? Math.min(ttlMs, expectedTtl) : expectedTtl, byteLen));
            totalBytes += byteLen;
        }
        dirty = false;
    }
}
