package app.tonal.android;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * 0.22.0: city, country and genres of the queue's artists, for the queue search. Same rules as Windows
 * (src/queue/ArtistOrigins.cpp): MusicBrainz one artist at a time through the shared 1.25 s throttle,
 * identity by the Spotify→MusicBrainz link, name search only when exactly one entry has that name
 * (homonyms stay without origin). Private, discardable cache in cacheDir, outside the backup: up to
 * 5,000 artists, 180 days (30 days for "not found"). Network and disk run on one background thread.
 */
final class ArtistOrigins {
    static final class Origin {
        final String name, genres, city, country;
        final long at;
        final boolean found;
        Origin(String name, String genres, String city, String country, long at, boolean found) {
            this.name = name; this.genres = genres; this.city = city; this.country = country; this.at = at; this.found = found;
        }
        boolean fresh(long now) { return at > 0 && now - at < (found ? FOUND_TTL : MISSING_TTL); }
    }

    private static final long DAY = 86_400_000L, FOUND_TTL = 180 * DAY, MISSING_TTL = 30 * DAY;
    private static final int MAX = 5000;
    private static ArtistOrigins instance;

    static synchronized ArtistOrigins get(Context context) {
        if (instance == null) instance = new ArtistOrigins(new File(context.getApplicationContext().getCacheDir(), "artist-origins.json"));
        return instance;
    }

    private final File file;
    private final ExecutorService worker = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "tonal-artist-origins");
        t.setDaemon(true);
        t.setPriority(Thread.MIN_PRIORITY);
        return t;
    });
    private final Handler main = new Handler(Looper.getMainLooper());
    private final Map<String, Origin> cache = new HashMap<>();
    private final Set<String> failed = new HashSet<>();
    private final LinkedHashSet<String> pending = new LinkedHashSet<>();
    private final Map<String, String> names = new HashMap<>();
    private List<String> wanted = new ArrayList<>();
    private Runnable listener;
    private boolean running, loaded, dirty;
    private String active;
    private int sinceSave;

    private ArtistOrigins(File file) { this.file = file; }

    /** Queue artists in queue order ({id, name}); replaces the previous request. Listener runs on the main thread. */
    synchronized void request(List<String[]> artists, Runnable changed) {
        listener = changed;
        pending.clear();
        ArrayList<String> ids = new ArrayList<>();
        for (String[] a : artists) {
            if (a == null || a.length < 2 || a[0] == null || a[0].isEmpty() || a[1] == null || a[1].isEmpty()) continue;
            if (ids.contains(a[0])) continue;
            ids.add(a[0]);
            names.put(a[0], a[1].length() > 200 ? a[1].substring(0, 200) : a[1]);
            pending.add(a[0]);
        }
        wanted = ids;
        if (!running) { running = true; worker.execute(this::run); }
    }

    /** Stops asking for more artists (the one in flight finishes and is cached). */
    synchronized void stop(Runnable changed) {
        if (listener == changed) listener = null;
        pending.clear();
    }

    synchronized Origin origin(String artistId) {
        Origin o = cache.get(artistId);
        return o != null && o.found ? o : null;
    }

    synchronized String status() {
        if (wanted.isEmpty()) return "";
        int known = 0, found = 0;
        for (String id : wanted) { Origin o = cache.get(id); if (o == null) continue; known++; if (o.found) found++; }
        boolean busy = active != null || !pending.isEmpty();
        return busy ? "Origem e gênero (MusicBrainz): " + known + " de " + wanted.size() + " artistas da fila consultados…"
                    : "Origem e gênero conhecidos para " + found + " de " + wanted.size() + " artistas da fila (MusicBrainz).";
    }

    private void run() {
        if (!loaded) { load(); loaded = true; notifyChanged(); }
        while (true) {
            String id, name;
            synchronized (this) {
                id = null;
                long now = System.currentTimeMillis();
                while (!pending.isEmpty()) {
                    String next = pending.iterator().next();
                    pending.remove(next);
                    Origin o = cache.get(next);
                    if ((o == null || !o.fresh(now)) && !failed.contains(next)) { id = next; break; }
                }
                if (id == null) { running = false; active = null; break; }
                name = names.get(id);
                active = id;
            }
            Origin result;
            try { result = lookup(id, name); }
            catch (InterruptedException e) { synchronized (this) { running = false; active = null; } return; }
            catch (Exception e) { synchronized (this) { failed.add(id); } notifyChanged(); continue; }
            synchronized (this) {
                cache.put(id, result);
                while (cache.size() > MAX) {
                    String oldest = null; long at = Long.MAX_VALUE;
                    for (Map.Entry<String, Origin> e : cache.entrySet())
                        if (e.getValue().at < at && !wanted.contains(e.getKey())) { at = e.getValue().at; oldest = e.getKey(); }
                    if (oldest == null) break;
                    cache.remove(oldest);
                }
                dirty = true;
            }
            if (++sinceSave >= 10) { sinceSave = 0; save(); }
            notifyChanged();
        }
        save();
        notifyChanged();
    }

    private void notifyChanged() {
        main.post(() -> { Runnable l; synchronized (this) { l = listener; } if (l != null) l.run(); });
    }

    private Origin lookup(String id, String name) throws Exception {
        long now = System.currentTimeMillis();
        Set<String> mbids = new LinkedHashSet<>();
        try {
            JSONObject link = WebRequest.musicBrainz("url?resource=" + WebRequest.encode("https://open.spotify.com/artist/" + id) + "&inc=artist-rels&fmt=json");
            JSONArray relations = link.optJSONArray("relations");
            if (relations != null) for (int i = 0; i < relations.length(); i++) {
                JSONObject artist = relations.optJSONObject(i) == null ? null : relations.optJSONObject(i).optJSONObject("artist");
                if (artist != null && !artist.optString("id").isEmpty()) mbids.add(artist.optString("id"));
            }
        } catch (WebRequest.Failure f) {
            if (f.code != 404) throw f;
        }
        if (mbids.size() > 1) return new Origin(name, "", "", "", now, false);
        if (mbids.size() == 1)
            return fromArtist(WebRequest.musicBrainz("artist/" + mbids.iterator().next() + "?fmt=json&inc=genres+tags"), name, now);
        JSONObject search = WebRequest.musicBrainz("artist/?fmt=json&limit=10&query=" + WebRequest.encode("artist:\"" + name.replace("\"", "") + "\""));
        JSONObject unique = uniqueByName(search, name);
        return unique == null ? new Origin(name, "", "", "", now, false) : fromArtist(unique, name, now);
    }

    static JSONObject uniqueByName(JSONObject search, String name) {
        String key = QueueSearchNative.fold(name);
        if (key == null || key.isEmpty()) return null;
        JSONArray artists = search == null ? null : search.optJSONArray("artists");
        JSONObject found = null;
        if (artists != null) for (int i = 0; i < artists.length(); i++) {
            JSONObject a = artists.optJSONObject(i);
            if (a == null || !key.equals(QueueSearchNative.fold(a.optString("name")))) continue;
            if (found != null && !found.optString("id").equals(a.optString("id"))) return null; // homonyms: abstain
            found = a;
        }
        return found;
    }

    static Origin fromArtist(JSONObject artist, String name, long now) {
        JSONObject area = artist.optJSONObject("area"), begin = artist.optJSONObject("begin-area");
        String country = artist.optString("country", "");
        if (country.isEmpty() && area != null) {
            JSONArray codes = area.optJSONArray("iso-3166-1-codes");
            if (codes != null && codes.length() > 0) country = codes.optString(0);
            if (country.isEmpty() && "Country".equals(area.optString("type"))) country = area.optString("name");
        }
        ArrayList<String> places = new ArrayList<>();
        if (begin != null && !begin.optString("name").isEmpty()) places.add(begin.optString("name"));
        if (area != null && !"Country".equals(area.optString("type")) && !area.optString("name").isEmpty() && !places.contains(area.optString("name")))
            places.add(area.optString("name"));
        String genres = "";
        try {
            JSONArray g = artist.optJSONArray("genres"), t = artist.optJSONArray("tags");
            int gn = g == null ? 0 : g.length(), tn = t == null ? 0 : t.length();
            String[] gNames = new String[gn], tNames = new String[tn];
            int[] gCounts = new int[gn], tCounts = new int[tn];
            for (int i = 0; i < gn; i++) { JSONObject o = g.optJSONObject(i); gNames[i] = o == null ? "" : o.optString("name"); gCounts[i] = o == null ? 0 : o.optInt("count"); }
            for (int i = 0; i < tn; i++) { JSONObject o = t.optJSONObject(i); tNames[i] = o == null ? "" : o.optString("name"); tCounts[i] = o == null ? 0 : o.optInt("count"); }
            genres = LivingNative.extractMusicBrainzGenres(gNames, gCounts, tNames, tCounts);
        } catch (RuntimeException ignored) {}
        return new Origin(name, cut(genres, 200), cut(String.join("; ", places), 200), cut(country, 80), now, true);
    }

    private static String cut(String s, int n) { return s == null ? "" : s.length() > n ? s.substring(0, n) : s; }

    private void load() {
        try {
            if (!file.isFile() || file.length() > 4 * 1024 * 1024) return;
            JSONObject artists = new JSONObject(new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8)).optJSONObject("artists");
            if (artists == null) return;
            long now = System.currentTimeMillis();
            synchronized (this) {
                for (java.util.Iterator<String> it = artists.keys(); it.hasNext() && cache.size() < MAX; ) {
                    String id = it.next();
                    JSONObject o = artists.optJSONObject(id);
                    if (o == null) continue;
                    Origin r = new Origin(cut(o.optString("n"), 200), cut(o.optString("g"), 200), cut(o.optString("c"), 200),
                            cut(o.optString("k"), 80), o.optLong("t"), o.optBoolean("f"));
                    if (r.fresh(now) && !cache.containsKey(id)) cache.put(id, r);
                }
            }
        } catch (Exception ignored) {
            // Discardable cache: a damaged file only means asking MusicBrainz again.
        }
    }

    private void save() {
        JSONObject artists = new JSONObject();
        synchronized (this) {
            if (!dirty) return;
            dirty = false;
            try {
                for (Map.Entry<String, Origin> e : cache.entrySet()) {
                    Origin o = e.getValue();
                    artists.put(e.getKey(), new JSONObject().put("n", o.name).put("g", o.genres).put("c", o.city).put("k", o.country).put("t", o.at).put("f", o.found));
                }
            } catch (Exception ignored) { return; }
        }
        File temp = new File(file.getPath() + ".tmp");
        try (FileOutputStream out = new FileOutputStream(temp)) {
            out.write(new JSONObject().put("version", 1).put("artists", artists).toString().getBytes(StandardCharsets.UTF_8));
            out.getFD().sync();
        } catch (Exception e) { temp.delete(); return; }
        if (!temp.renameTo(file)) temp.delete();
    }
}
