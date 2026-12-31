package app.tonal.android;

import android.content.Context;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Memória de reprodução local (Tonalify e IndieTonal).
 * Delega validação, sanitização, limites (500 faixas) e plano de retomada ao núcleo C++ compartilhado
 * (PlaybackMemoryNative -> src/playback/PlaybackMemory.cpp). Gravação atômica fora da thread de áudio.
 */
final class PlaybackMemory {
    static final int SCHEMA_VERSION = 1;
    static final int MAX_BYTES = 2 * 1024 * 1024;
    private static final String TONALIFY_FILE = "playback-memory-tonalify.json";
    private static final String INDIE_FILE = "playback-memory-indie.json";

    private static final ExecutorService IO = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "TonalPlaybackMemory");
        t.setPriority(Thread.MIN_PRIORITY);
        return t;
    });

    /** Origem da fila de uma gravação (mesmos valores do núcleo C++ mergePlaybackMemory). */
    static final int QUEUE_UNKNOWN = 0, QUEUE_KNOWN = 1, QUEUE_ADVANCE = 2;

    // Gravações da tela, do serviço e do fechamento disputam o mesmo arquivo: vale a pedida por último.
    private static final Object FILE_LOCK = new Object();
    private static final java.util.concurrent.atomic.AtomicLong ORDER = new java.util.concurrent.atomic.AtomicLong();
    private static final java.util.HashMap<String, Long> WRITTEN = new java.util.HashMap<>();

    private static void store(File file, boolean immediate, java.util.function.Supplier<String> payload) {
        long order = ORDER.incrementAndGet();
        Runnable work = () -> {
            synchronized (FILE_LOCK) {
                Long last = WRITTEN.get(file.getPath());
                if (last != null && last > order) return;
                String text = payload.get();
                if (text == null || text.isEmpty()) return;
                WRITTEN.put(file.getPath(), order);
                writeAtomic(file, text);
            }
        };
        if (immediate) work.run();
        else IO.execute(work);
    }

    private static void erase(File file) {
        synchronized (FILE_LOCK) {
            WRITTEN.put(file.getPath(), ORDER.incrementAndGet());
            file.delete();
            new File(file.getParentFile(), file.getName() + ".tmp").delete();
        }
    }

    /** Só a música atual é conhecida: a fila salva continua, com o cursor nela (regra no C++). */
    static String merge(String saved, String fresh, int origin) {
        if (!PlaybackMemoryNative.READY || origin == QUEUE_KNOWN || saved.isEmpty() || fresh.isEmpty()) return fresh;
        String merged = PlaybackMemoryNative.mergeJson(saved, fresh, origin);
        return merged.isEmpty() ? fresh : merged;
    }

    static final class TonalifySnapshot {
        String mode = "spotify"; // "spotify" | "local"
        JSONObject currentTrack; // formato Web API Spotify ou track local
        final ArrayList<JSONObject> queue = new ArrayList<>();
        int queueIndex;
        boolean queueOrdered;
        String contextUri = "";
        String contextType = "";
        String contextTitle = "";
        int positionMs;
        boolean shuffle;
        int repeatMode = RepeatMode.OFF;
        boolean mixRandom;
        boolean mixDiscovery;
        String restoreCommand = "";
        String localFile = "";
    }

    static final class IndieSnapshot {
        final ArrayList<IndieCatalog.Item> queue = new ArrayList<>();
        int queueIndex;
        int positionMs;
        String contextTitle = "";
        String contextType = "";
    }

    private PlaybackMemory() {}

    static File tonalifyFile(Context context) {
        return new File(context.getFilesDir(), TONALIFY_FILE);
    }

    static File indieFile(Context context) {
        return new File(context.getFilesDir(), INDIE_FILE);
    }

    static String repeatName(int mode) {
        if (mode == RepeatMode.QUEUE) return "context";
        if (mode == RepeatMode.TRACK) return "track";
        return "off";
    }

    static int repeatValue(String name) {
        if ("context".equals(name)) return RepeatMode.QUEUE;
        if ("track".equals(name)) return RepeatMode.TRACK;
        return RepeatMode.OFF;
    }

    static JSONObject spotifyItemToMemoryTrack(JSONObject item) {
        JSONObject out = new JSONObject();
        if (item == null) return out;
        try {
            out.put("provider", "Spotify");
            String uri = item.optString("uri");
            out.put("uri", uri);
            out.put("id", uri);
            out.put("title", item.optString("name", item.optString("title")));
            JSONArray artists = item.optJSONArray("artists");
            if (artists != null && artists.length() > 0) {
                JSONArray credits = new JSONArray();
                StringBuilder names = new StringBuilder();
                for (int i = 0; i < artists.length(); i++) {
                    JSONObject a = artists.optJSONObject(i);
                    if (a == null) continue;
                    String name = a.optString("name");
                    if (!name.isEmpty()) {
                        if (names.length() > 0) names.append(", ");
                        names.append(name);
                    }
                    JSONObject credit = new JSONObject();
                    credit.put("name", name);
                    if (!a.optString("id").isEmpty()) credit.put("id", a.optString("id"));
                    if (!a.optString("uri").isEmpty()) credit.put("uri", a.optString("uri"));
                    credits.put(credit);
                }
                out.put("artist", names.toString());
                out.put("artistCredits", credits);
            } else {
                out.put("artist", item.optString("artist"));
            }
            JSONObject album = item.optJSONObject("album");
            if (album != null) {
                out.put("album", album.optString("name"));
                out.put("albumId", album.optString("id"));
                out.put("albumUri", album.optString("uri"));
                String release = album.optString("release_date");
                if (release.length() >= 4) {
                    try { out.put("year", Integer.parseInt(release.substring(0, 4))); } catch (NumberFormatException ignored) {}
                }
                String art = Artwork.url(item);
                if (!art.isEmpty()) {
                    out.put("coverUrl", art);
                    out.put("coverUrlLarge", art);
                }
            } else {
                out.put("album", item.optString("album"));
                out.put("albumId", item.optString("albumId"));
                String art = item.optString("image", item.optString("coverUrl"));
                if (!art.isEmpty()) {
                    out.put("coverUrl", art);
                    out.put("coverUrlLarge", art);
                }
            }
            out.put("durationMs", item.has("duration_ms") ? item.optInt("duration_ms") : item.optInt("durationMs"));
            out.put("playable", item.optBoolean("is_playable", item.optBoolean("playable", true)));
            if (item.optBoolean("_mixExternal") || item.optBoolean("mixExternal")) out.put("mixExternal", true);
            long added = item.has("_queueAdded") ? item.optLong("_queueAdded") : item.optLong("queueAdded");
            if (added != 0) out.put("queueAdded", added);
            if (item.has("_contextIndex")) out.put("contextIndex", item.optInt("_contextIndex", -1));
        } catch (JSONException ignored) {}
        return out;
    }

    static JSONObject memoryTrackToSpotifyItem(JSONObject mem, boolean mixRandom, boolean mixDiscovery) {
        JSONObject item = new JSONObject();
        if (mem == null) return item;
        try {
            item.put("uri", mem.optString("uri"));
            item.put("name", mem.optString("title"));
            item.put("duration_ms", mem.optInt("durationMs"));
            JSONArray artists = new JSONArray();
            JSONArray credits = mem.optJSONArray("artistCredits");
            if (credits != null && credits.length() > 0) {
                for (int i = 0; i < credits.length(); i++) {
                    JSONObject c = credits.optJSONObject(i);
                    if (c == null) continue;
                    JSONObject a = new JSONObject();
                    a.put("name", c.optString("name"));
                    if (!c.optString("id").isEmpty()) a.put("id", c.optString("id"));
                    if (!c.optString("uri").isEmpty()) a.put("uri", c.optString("uri"));
                    artists.put(a);
                }
            } else if (!mem.optString("artist").isEmpty()) {
                artists.put(new JSONObject().put("name", mem.optString("artist")));
            }
            item.put("artists", artists);
            JSONObject album = new JSONObject();
            album.put("name", mem.optString("album"));
            if (!mem.optString("albumId").isEmpty()) album.put("id", mem.optString("albumId"));
            if (!mem.optString("albumUri").isEmpty()) album.put("uri", mem.optString("albumUri"));
            if (mem.optInt("year") > 0) album.put("release_date", String.valueOf(mem.optInt("year")));
            String cover = mem.optString("coverUrlLarge", mem.optString("coverUrl"));
            if (!cover.isEmpty()) {
                album.put("images", new JSONArray().put(new JSONObject().put("url", cover)));
            }
            item.put("album", album);
            if (mem.optBoolean("mixExternal")) item.put("_mixExternal", true);
            if (mem.optLong("queueAdded") != 0) item.put("_queueAdded", mem.optLong("queueAdded"));
            if (mem.has("contextIndex") && mem.optInt("contextIndex", -1) >= 0) {
                item.put("_contextIndex", mem.optInt("contextIndex"));
            }
            if (mixRandom) item.put("_mixRandomEnabled", true);
            if (mixDiscovery) item.put("_mixDiscoveryEnabled", true);
        } catch (JSONException ignored) {}
        return item;
    }

    static JSONObject indieItemToMemoryTrack(IndieCatalog.Item item) {
        JSONObject out = new JSONObject();
        if (item == null) return out;
        try {
            out.put("provider", item.source == null ? "" : item.source);
            out.put("id", item.id == null ? "" : item.id);
            out.put("title", item.title == null ? "" : item.title);
            out.put("artist", item.artist == null ? "" : item.artist);
            out.put("album", item.album == null ? "" : item.album);
            out.put("coverUrl", item.image == null ? "" : item.image);
            out.put("coverUrlLarge", item.image == null ? "" : item.image);
            out.put("genre", item.genre == null ? "" : item.genre);
            out.put("stream", item.stream == null ? "" : item.stream);
            out.put("server", item.server == null ? "" : item.server);
            out.put("account", item.account == null ? "" : item.account);
            out.put("durationMs", Math.max(0, item.duration));
            out.put("playable", item.playable);
        } catch (JSONException ignored) {}
        return out;
    }

    static IndieCatalog.Item memoryTrackToIndieItem(JSONObject mem) {
        IndieCatalog.Item item = new IndieCatalog.Item(
                mem.optString("provider"), mem.optString("id"), "track", mem.optString("title"));
        item.artist = mem.optString("artist");
        item.album = mem.optString("album");
        item.image = mem.optString("coverUrlLarge", mem.optString("coverUrl"));
        item.genre = mem.optString("genre");
        item.stream = mem.optString("stream");
        item.server = mem.optString("server");
        item.account = mem.optString("account");
        item.duration = mem.optInt("durationMs");
        item.playable = mem.optBoolean("playable", true);
        return item;
    }

    static String buildTonalifyJson(JSONObject currentTrack,
                                    List<JSONObject> queue,
                                    int queueIndex,
                                    boolean queueOrdered,
                                    String contextUri,
                                    String contextTitle,
                                    int positionMs,
                                    boolean shuffle,
                                    int repeatMode,
                                    boolean mixRandom,
                                    boolean mixDiscovery) {
        if (currentTrack == null || currentTrack.optString("uri").isEmpty()) return "";
        try {
            JSONObject root = new JSONObject();
            root.put("schemaVersion", SCHEMA_VERSION);
            root.put("app", "tonalify");
            root.put("mode", "spotify");
            root.put("savedAtMs", System.currentTimeMillis());
            if (contextUri != null && !contextUri.isEmpty()) root.put("contextUri", contextUri);
            if (contextTitle != null && !contextTitle.isEmpty()) root.put("contextTitle", contextTitle);
            root.put("positionMs", Math.max(0, positionMs));
            root.put("queueIndex", Math.max(0, queueIndex));
            root.put("queueOrdered", queueOrdered);
            root.put("shuffle", shuffle);
            root.put("repeatMode", repeatName(repeatMode));
            root.put("mixRandom", mixRandom);
            root.put("mixDiscovery", mixDiscovery);
            root.put("current", spotifyItemToMemoryTrack(currentTrack));
            JSONArray arr = new JSONArray();
            if (queue != null && !queue.isEmpty()) {
                for (JSONObject row : queue) arr.put(spotifyItemToMemoryTrack(row));
            } else {
                arr.put(spotifyItemToMemoryTrack(currentTrack));
            }
            root.put("queue", arr);
            return normalize(root.toString());
        } catch (JSONException ignored) {
            return "";
        }
    }

    static String buildTonalifyLocalJson(File file, String title, int durationMs, int positionMs) {
        if (file == null || !file.isFile()) return "";
        try {
            JSONObject track = new JSONObject();
            track.put("provider", "Local");
            track.put("id", file.getAbsolutePath());
            track.put("title", title == null || title.isEmpty() ? file.getName() : title);
            track.put("localFile", file.getAbsolutePath());
            track.put("durationMs", Math.max(0, durationMs));
            track.put("playable", true);

            JSONObject root = new JSONObject();
            root.put("schemaVersion", SCHEMA_VERSION);
            root.put("app", "tonalify");
            root.put("mode", "local");
            root.put("savedAtMs", System.currentTimeMillis());
            root.put("contextType", "local");
            root.put("contextTitle", track.optString("title"));
            root.put("positionMs", Math.max(0, positionMs));
            root.put("queueIndex", 0);
            root.put("queueOrdered", true);
            root.put("current", track);
            root.put("queue", new JSONArray().put(track));
            return normalize(root.toString());
        } catch (JSONException ignored) {
            return "";
        }
    }

    static String buildIndieJson(List<IndieCatalog.Item> queue, int queueIndex, long positionMs, String contextTitle) {
        if (queue == null || queue.isEmpty() || queueIndex < 0 || queueIndex >= queue.size()) return "";
        IndieCatalog.Item current = queue.get(queueIndex);
        if (current == null || !current.playable) return "";
        try {
            JSONObject root = new JSONObject();
            root.put("schemaVersion", SCHEMA_VERSION);
            root.put("app", "indie");
            root.put("mode", "indie");
            root.put("savedAtMs", System.currentTimeMillis());
            if (contextTitle != null && !contextTitle.isEmpty()) root.put("contextTitle", contextTitle);
            root.put("positionMs", (int) Math.max(0, Math.min(Integer.MAX_VALUE, positionMs)));
            root.put("queueIndex", queueIndex);
            root.put("queueOrdered", true);
            root.put("current", indieItemToMemoryTrack(current));
            JSONArray arr = new JSONArray();
            for (IndieCatalog.Item item : queue) arr.put(indieItemToMemoryTrack(item));
            root.put("queue", arr);
            return normalize(root.toString());
        } catch (JSONException ignored) {
            return "";
        }
    }

    private static String normalize(String raw) {
        if (raw == null || raw.isEmpty()) return "";
        if (PlaybackMemoryNative.READY) {
            return PlaybackMemoryNative.normalizeJson(raw);
        }
        return raw;
    }

    private static String computeRestoreCommand(String normalizedJson, JSONObject parsed) {
        if (PlaybackMemoryNative.READY) {
            return PlaybackMemoryNative.restoreCommand(normalizedJson);
        }
        // Fallback só para testes unitários na JVM host sem libtonal_muse.so.
        String mode = parsed.optString("mode");
        if (!"spotify".equals(mode)) return "";
        JSONObject current = parsed.optJSONObject("current");
        if (current == null) return "";
        String uri = current.optString("uri");
        if (uri.isEmpty()) return "";
        int duration = current.optInt("durationMs");
        int pos = Math.max(0, parsed.optInt("positionMs"));
        if (duration > 5000 && pos >= duration - 1000) pos = 0;
        boolean ordered = parsed.optBoolean("queueOrdered");
        String ctx = parsed.optString("contextUri");
        int idx = Math.max(0, parsed.optInt("queueIndex"));
        if (!ordered && (ctx.startsWith("spotify:album:") || ctx.startsWith("spotify:playlist:"))) {
            return "restore|" + pos + "|" + uri + "|context|" + idx + "|" + ctx;
        }
        JSONArray queue = parsed.optJSONArray("queue");
        if (queue != null && queue.length() > 0) {
            StringBuilder uris = new StringBuilder();
            for (int i = 0; i < queue.length() && i < 500; i++) {
                JSONObject row = queue.optJSONObject(i);
                if (row == null) continue;
                String u = row.optString("uri");
                if (!u.startsWith("spotify:track:") && !u.startsWith("spotify:episode:")) continue;
                if (uris.length() > 0) uris.append(',');
                uris.append(u);
            }
            if (uris.length() > 0) {
                return "restore|" + pos + "|" + uri + "|queue|" + idx + "|" + uris;
            }
        }
        return "restore|" + pos + "|" + uri + "|" + uri;
    }

    static void writeAtomic(File target, String payload) {
        if (target == null || payload == null || payload.isEmpty()) return;
        byte[] bytes = payload.getBytes(StandardCharsets.UTF_8);
        if (bytes.length > MAX_BYTES) return;
        File parent = target.getParentFile();
        if (parent != null && !parent.exists()) parent.mkdirs();
        File tmp = new File(target.getParentFile(), target.getName() + ".tmp");
        try (FileOutputStream out = new FileOutputStream(tmp)) {
            out.write(bytes);
            out.getFD().sync();
        } catch (IOException ignored) {
            tmp.delete();
            return;
        }
        if (!tmp.renameTo(target)) {
            if (target.delete() && tmp.renameTo(target)) return;
            tmp.delete();
        }
    }

    private static String readBounded(File target) {
        if (target == null || !target.isFile()) return "";
        long len = target.length();
        if (len <= 0 || len > MAX_BYTES) return "";
        try {
            return new String(Files.readAllBytes(target.toPath()), StandardCharsets.UTF_8);
        } catch (IOException ignored) {
            return "";
        }
    }

    static void saveTonalify(Context context,
                             JSONObject currentTrack,
                             List<JSONObject> queue,
                             int queueIndex,
                             boolean queueOrdered,
                             String contextUri,
                             String contextTitle,
                             int positionMs,
                             boolean shuffle,
                             int repeatMode,
                             boolean mixRandom,
                             boolean mixDiscovery,
                             int origin,
                             boolean immediate) {
        String payload = buildTonalifyJson(currentTrack, queue, queueIndex, queueOrdered,
                contextUri, contextTitle, positionMs, shuffle, repeatMode, mixRandom, mixDiscovery);
        if (payload.isEmpty()) return;
        File file = tonalifyFile(context);
        store(file, immediate, () -> origin == QUEUE_KNOWN ? payload : merge(readBounded(file), payload, origin));
    }

    static void saveTonalifyLocal(Context context, File localFile, String title, int durationMs, int positionMs, boolean immediate) {
        String payload = buildTonalifyLocalJson(localFile, title, durationMs, positionMs);
        if (payload.isEmpty()) return;
        File file = tonalifyFile(context);
        store(file, immediate, () -> payload);
    }

    /**
     * Serviço em segundo plano (tela fechada): atualiza a faixa e a posição sem perder a fila salva.
     * track é a linha da faixa no formato da Web API (motor ou biblioteca) e pode ser null.
     */
    static void updateTonalifyPosition(Context context, String uri, int positionMs, JSONObject track, boolean immediate) {
        if (uri == null || uri.isEmpty()) return;
        File file = tonalifyFile(context);
        JSONObject row = track != null && uri.equals(track.optString("uri")) ? spotifyItemToMemoryTrack(track) : new JSONObject();
        store(file, immediate, () -> advance(readBounded(file), uri, positionMs, row));
    }

    static String advance(String saved, String uri, int positionMs, JSONObject row) {
        if (saved.isEmpty()) return "";
        try {
            JSONObject obj = new JSONObject(saved);
            if (!"spotify".equals(obj.optString("mode"))) return "";
            if (row.length() == 0) row.put("provider", "Spotify").put("uri", uri).put("id", uri);
            JSONObject fresh = new JSONObject().put("schemaVersion", SCHEMA_VERSION).put("app", "tonalify").put("mode", "spotify")
                    .put("savedAtMs", System.currentTimeMillis()).put("positionMs", Math.max(0, positionMs)).put("queueIndex", 0)
                    .put("current", row).put("queue", new JSONArray().put(row));
            String text = fresh.toString(), merged = merge(saved, text, QUEUE_ADVANCE);
            return merged.equals(text) ? "" : merged;
        } catch (JSONException ignored) {
            return "";
        }
    }

    static String savedTonalify(Context context) {
        synchronized (FILE_LOCK) { return readBounded(tonalifyFile(context)); }
    }

    static TonalifySnapshot loadTonalify(Context context) {
        return parseTonalify(readBounded(tonalifyFile(context)));
    }

    static TonalifySnapshot parseTonalify(String raw) {
        if (raw == null || raw.isEmpty()) return null;
        String normalized = normalize(raw);
        if (normalized.isEmpty()) return null;
        try {
            JSONObject obj = new JSONObject(normalized);
            if (obj.optInt("schemaVersion") != SCHEMA_VERSION || !"tonalify".equals(obj.optString("app"))) return null;
            JSONObject cur = obj.optJSONObject("current");
            if (cur == null) return null;
            TonalifySnapshot snap = new TonalifySnapshot();
            snap.mode = obj.optString("mode", "spotify");
            snap.contextUri = obj.optString("contextUri");
            snap.contextType = obj.optString("contextType");
            snap.contextTitle = obj.optString("contextTitle");
            snap.positionMs = Math.max(0, obj.optInt("positionMs"));
            snap.queueIndex = Math.max(0, obj.optInt("queueIndex"));
            snap.queueOrdered = obj.optBoolean("queueOrdered");
            snap.shuffle = obj.optBoolean("shuffle");
            snap.repeatMode = repeatValue(obj.optString("repeatMode", "off"));
            snap.mixRandom = obj.optBoolean("mixRandom");
            snap.mixDiscovery = obj.optBoolean("mixDiscovery");
            if ("local".equals(snap.mode)) {
                snap.localFile = cur.optString("localFile");
                if (snap.localFile.isEmpty()) return null;
                snap.currentTrack = cur;
                return snap;
            }
            snap.currentTrack = memoryTrackToSpotifyItem(cur, snap.mixRandom, snap.mixDiscovery);
            if (snap.currentTrack.optString("uri").isEmpty()) return null;
            JSONArray q = obj.optJSONArray("queue");
            if (q != null) {
                for (int i = 0; i < q.length(); i++) {
                    JSONObject row = q.optJSONObject(i);
                    if (row != null) snap.queue.add(memoryTrackToSpotifyItem(row, snap.mixRandom, snap.mixDiscovery));
                }
            }
            if (snap.queue.isEmpty()) {
                snap.queue.add(snap.currentTrack);
                snap.queueIndex = 0;
            } else if (snap.queueIndex >= snap.queue.size()) {
                snap.queueIndex = 0;
            }
            snap.restoreCommand = computeRestoreCommand(normalized, obj);
            return snap.restoreCommand.isEmpty() ? null : snap;
        } catch (JSONException ignored) {
            return null;
        }
    }

    static void clearTonalify(Context context) {
        erase(tonalifyFile(context));
    }

    static void saveIndie(Context context, List<IndieCatalog.Item> queue, int queueIndex, long positionMs, String contextTitle, boolean immediate) {
        String payload = buildIndieJson(queue, queueIndex, positionMs, contextTitle);
        if (payload.isEmpty()) return;
        File file = indieFile(context);
        store(file, immediate, () -> payload);
    }

    static IndieSnapshot loadIndie(Context context) {
        return parseIndie(readBounded(indieFile(context)));
    }

    static IndieSnapshot parseIndie(String raw) {
        if (raw == null || raw.isEmpty()) return null;
        String normalized = normalize(raw);
        if (normalized.isEmpty()) return null;
        try {
            JSONObject obj = new JSONObject(normalized);
            if (obj.optInt("schemaVersion") != SCHEMA_VERSION || !"indie".equals(obj.optString("app"))) return null;
            JSONArray q = obj.optJSONArray("queue");
            if (q == null || q.length() == 0) return null;
            IndieSnapshot snap = new IndieSnapshot();
            for (int i = 0; i < q.length(); i++) {
                JSONObject row = q.optJSONObject(i);
                if (row == null) continue;
                IndieCatalog.Item item = memoryTrackToIndieItem(row);
                if (item.playable) snap.queue.add(item);
            }
            if (snap.queue.isEmpty()) return null;
            snap.queueIndex = Math.max(0, Math.min(obj.optInt("queueIndex"), snap.queue.size() - 1));
            snap.positionMs = Math.max(0, obj.optInt("positionMs"));
            snap.contextTitle = obj.optString("contextTitle");
            snap.contextType = obj.optString("contextType");
            return snap;
        } catch (JSONException ignored) {
            return null;
        }
    }

    static void clearIndie(Context context) {
        erase(indieFile(context));
    }
}
