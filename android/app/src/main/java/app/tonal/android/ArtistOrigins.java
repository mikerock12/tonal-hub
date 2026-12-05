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
 * (src/queue/ArtistOrigins.cpp). 0.22.1: batches through the shared 1.25 s throttle — one URL lookup
 * for up to 25 Spotify links, one search by MusicBrainz id for the linked artists, and a name search
 * only for artists without a link, accepted only when exactly one entry has that name (homonyms stay
 * without origin). A busy service (503/429) is retried after the shared back-off. Private, discardable cache in cacheDir, outside the backup: up to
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
    private final Set<String> active = new HashSet<>();
    private int sinceSave;
    static final int LINK_BATCH = 25;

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
        failed.removeAll(ids); // a new request (queue opened or changed) retries what the service did not answer
        if (!running) { running = true; worker.execute(this::run); }
    }

    /** Background fill when the queue changes, without taking over the queue window's request. */
    synchronized void prefetch(List<String[]> artists) {
        if (listener != null) return;
        request(artists, null);
    }

    synchronized boolean busy() { return !active.isEmpty() || !pending.isEmpty(); }

    /** Detaches the queue window; the queue's artists keep loading in the background (light, low priority). */
    synchronized void stop(Runnable changed) {
        if (listener == changed) listener = null;
    }

    synchronized Origin origin(String artistId) {
        Origin o = cache.get(artistId);
        return o != null && o.found ? o : null;
    }

    synchronized String status() {
        if (wanted.isEmpty()) return "";
        int known = 0, found = 0, missing = 0;
        for (String id : wanted) { Origin o = cache.get(id); if (o == null) { if (failed.contains(id)) missing++; continue; } known++; if (o.found) found++; }
        return statusText(wanted.size(), known, found, missing, busy());
    }

    /** Same text as Windows (ArtistOrigins::updateStatus). */
    static String statusText(int total, int known, int found, int failed, boolean busy) {
        if (total <= 0) return "";
        if (busy) return "Origem e gênero (MusicBrainz): " + (known * 100 / total) + "% · " + known + " de " + total + " artistas da fila consultados…";
        return "Origem e gênero conhecidos para " + found + " de " + total + " artistas da fila (MusicBrainz)."
                + (failed > 0 ? " " + failed + (failed == 1 ? " artista ficou" : " artistas ficaram") + " sem resposta do serviço; nova tentativa ao reabrir a fila." : "");
    }

    /** Origins of every credited artist of a track, merged for the search index (countries split by ';'). */
    static final class Combined {
        final String genres, cities, countries;
        private final String detail;
        Combined(String genres, String cities, String countries, String detail) { this.genres = genres; this.cities = cities; this.countries = countries; this.detail = detail; }
        String detail() { return detail; }
    }

    /** Adds the credited artists to {@code wanted} ({id, name}) and merges the known origins. */
    static Combined combine(ArtistOrigins origins, JSONArray credits, List<String[]> wanted) {
        LinkedHashSet<String> genres = new LinkedHashSet<>(), cities = new LinkedHashSet<>(), countries = new LinkedHashSet<>(), countryNames = new LinkedHashSet<>();
        String firstCity = "";
        for (int a = 0; credits != null && a < credits.length() && a < 8; a++) {
            JSONObject credit = credits.optJSONObject(a);
            String id = credit == null ? "" : credit.optString("id");
            if (id.isEmpty()) continue;
            if (wanted != null) wanted.add(new String[]{id, credit.optString("name")});
            Origin o = origins == null ? null : origins.origin(id);
            if (o == null) continue;
            for (String g : o.genres.split(", ")) if (!g.isEmpty()) genres.add(g);
            for (String c : o.city.split("; ")) if (!c.isEmpty()) { cities.add(c); if (firstCity.isEmpty()) firstCity = c; }
            if (!o.country.isEmpty() && countries.add(o.country)) {
                String pt = QueueSearchNative.countryName(o.country);
                countryNames.add(pt == null || pt.isEmpty() ? o.country : pt);
            }
        }
        ArrayList<String> detail = new ArrayList<>();
        if (!firstCity.isEmpty()) detail.add(firstCity);
        if (!countryNames.isEmpty()) detail.add(String.join(" / ", countryNames));
        ArrayList<String> g = new ArrayList<>(genres);
        if (!g.isEmpty()) detail.add(g.size() > 1 ? g.get(0) + ", " + g.get(1) : g.get(0));
        return new Combined(String.join(", ", genres), String.join("; ", cities), String.join(";", countries), String.join(" · ", detail));
    }

    private void run() {
        if (!loaded) { load(); loaded = true; notifyChanged(); }
        while (true) {
            ArrayList<String> batch = new ArrayList<>();
            Map<String, String> batchNames = new HashMap<>();
            synchronized (this) {
                long now = System.currentTimeMillis();
                while (!pending.isEmpty() && batch.size() < LINK_BATCH) {
                    String next = pending.iterator().next();
                    pending.remove(next);
                    Origin o = cache.get(next);
                    if ((o == null || !o.fresh(now)) && !failed.contains(next)) { batch.add(next); batchNames.put(next, names.get(next)); }
                }
                if (batch.isEmpty()) { running = false; active.clear(); break; }
                active.addAll(batch);
            }
            Set<String> delivered = new HashSet<>();
            try { lookupBatch(batch, batchNames, (id, origin) -> { delivered.add(id); deliver(id, origin); }); }
            catch (InterruptedException e) { synchronized (this) { running = false; active.clear(); } return; }
            catch (Exception ignored) { /* undelivered ids are marked below */ }
            synchronized (this) {
                for (String id : batch) if (!delivered.contains(id)) failed.add(id);
                active.removeAll(batch);
            }
            save();
            notifyChanged();
        }
        save();
        notifyChanged();
    }

    interface Sink { void accept(String id, Origin origin); }

    private void deliver(String id, Origin result) {
        synchronized (this) {
            cache.put(id, result);
            active.remove(id);
            while (cache.size() > MAX) {
                String oldest = null; long at = Long.MAX_VALUE;
                for (Map.Entry<String, Origin> e : cache.entrySet())
                    if (e.getValue().at < at && !wanted.contains(e.getKey())) { at = e.getValue().at; oldest = e.getKey(); }
                if (oldest == null) break;
                cache.remove(oldest);
            }
            dirty = true;
        }
        if (++sinceSave >= 25) { sinceSave = 0; save(); }
        notifyChanged();
    }

    private void notifyChanged() {
        main.post(() -> { Runnable l; synchronized (this) { l = listener; } if (l != null) l.run(); });
    }

    /** MusicBrainz through the shared throttle; a busy service (503/429) or a dropped connection is retried twice. */
    private static JSONObject mb(String path) throws Exception {
        for (int attempt = 0; ; attempt++) {
            try { return WebRequest.musicBrainz(path); }
            catch (WebRequest.Failure f) { if (attempt >= 2 || !(f.code == 429 || f.code == 503 || f.code >= 500)) throw f; }
            catch (java.io.IOException e) { if (attempt >= 2) throw e; }
        }
    }

    /** {spotify artist id → MusicBrainz ids} from one /url lookup with several resources (absent = no link). */
    static Map<String, Set<String>> parseLinks(JSONObject response) {
        Map<String, Set<String>> out = new HashMap<>();
        if (response == null) return out;
        JSONArray urls = response.optJSONArray("urls");
        if (urls == null && response.has("resource")) urls = new JSONArray().put(response);
        if (urls == null) return out;
        for (int i = 0; i < urls.length(); i++) {
            JSONObject url = urls.optJSONObject(i);
            if (url == null) continue;
            String resource = url.optString("resource");
            int at = resource.lastIndexOf("/artist/");
            if (at < 0) continue;
            String id = resource.substring(at + 8);
            int cut = id.indexOf('?');
            if (cut >= 0) id = id.substring(0, cut);
            Set<String> mbids = out.computeIfAbsent(id, k -> new LinkedHashSet<>());
            JSONArray relations = url.optJSONArray("relations");
            if (relations != null) for (int r = 0; r < relations.length(); r++) {
                JSONObject rel = relations.optJSONObject(r);
                JSONObject artist = rel == null ? null : rel.optJSONObject("artist");
                if (artist != null && !artist.optString("id").isEmpty()) mbids.add(artist.optString("id"));
            }
        }
        return out;
    }

    /** {MusicBrainz id → artist} from an arid search. */
    static Map<String, JSONObject> parseArtists(JSONObject search) {
        Map<String, JSONObject> out = new HashMap<>();
        JSONArray artists = search == null ? null : search.optJSONArray("artists");
        if (artists != null) for (int i = 0; i < artists.length(); i++) {
            JSONObject a = artists.optJSONObject(i);
            if (a != null && !a.optString("id").isEmpty()) out.put(a.optString("id"), a);
        }
        return out;
    }

    static String linkPath(List<String> ids) {
        StringBuilder path = new StringBuilder("url?");
        for (String id : ids) path.append("resource=").append(WebRequest.encode("https://open.spotify.com/artist/" + id)).append('&');
        return path.append("inc=artist-rels&fmt=json").toString();
    }

    static String aridPath(java.util.Collection<String> mbids) {
        StringBuilder q = new StringBuilder();
        for (String mbid : mbids) { if (q.length() > 0) q.append(" OR "); q.append("arid:").append(mbid); }
        return "artist/?fmt=json&limit=100&query=" + WebRequest.encode(q.toString());
    }

    private void lookupBatch(List<String> batch, Map<String, String> names, Sink sink) throws Exception {
        Map<String, Set<String>> links;
        try { links = parseLinks(mb(linkPath(batch))); }
        catch (WebRequest.Failure f) { if (f.code != 404) throw f; links = new HashMap<>(); }
        long now = System.currentTimeMillis();
        Map<String, String> linked = new java.util.LinkedHashMap<>();
        ArrayList<String> byName = new ArrayList<>();
        for (String id : batch) {
            Set<String> mbids = links.get(id);
            if (mbids == null || mbids.isEmpty()) byName.add(id);
            else if (mbids.size() > 1) sink.accept(id, new Origin(names.get(id), "", "", "", now, false)); // ambiguous link: abstain
            else linked.put(id, mbids.iterator().next());
        }
        if (!linked.isEmpty()) {
            Map<String, JSONObject> artists = parseArtists(mb(aridPath(new LinkedHashSet<>(linked.values()))));
            for (Map.Entry<String, String> e : linked.entrySet()) {
                JSONObject artist = artists.get(e.getValue());
                if (artist == null) artist = mb("artist/" + e.getValue() + "?fmt=json&inc=genres+tags"); // merged id or not indexed yet
                sink.accept(e.getKey(), fromArtist(artist, names.get(e.getKey()), System.currentTimeMillis()));
            }
        }
        for (String id : byName) {
            String name = names.get(id);
            JSONObject search = mb("artist/?fmt=json&limit=10&query=" + WebRequest.encode("artist:\"" + name.replace("\"", "") + "\""));
            JSONObject unique = uniqueByName(search, name);
            sink.accept(id, unique == null ? new Origin(name, "", "", "", System.currentTimeMillis(), false) : fromArtist(unique, name, System.currentTimeMillis()));
        }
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
