package app.tonal.android;

import org.json.*;
import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.text.Normalizer;
import java.util.*;

/**
 * 5+ alternative lyric providers used as automatic fallbacks when LRCLIB does not find a track:
 *   0. Local sidecar (.lrc / .txt next to local audio file)
 *   1. LRCLIB (primary, handled in MusicLyrics)
 *   2. NetEase Cloud Music (synced LRC)
 *   3. KuGou (synced LRC, base64 UTF-8)
 *   4. QQ Music (synced LRC, Referer https://y.qq.com/)
 *   5. Migu Music (synced LRC via lyricUrl)
 *   6. lyrics.ovh (plain text)
 *
 * Never logs lyric content. Bounded response size (256 KiB) and 7 s timeout per call.
 */
final class LyricsProviders {
    static final int MAX_BYTES = 256 * 1024;
    static final int TIMEOUT_MS = 7000;
    private static final double MAX_DURATION_DIFF_SEC = 8.0;

    static final class Match {
        final String providerId, providerLabel, syncedLyrics, plainLyrics;
        final boolean synced;
        Match(String id, String label, String syncedLyrics, String plainLyrics) {
            this.providerId = id;
            this.providerLabel = label;
            this.syncedLyrics = syncedLyrics == null ? "" : syncedLyrics;
            this.plainLyrics = plainLyrics == null ? "" : plainLyrics;
            this.synced = !this.syncedLyrics.isEmpty();
        }
        String text() { return synced ? syncedLyrics : plainLyrics; }
        String statusLabel() { return providerLabel + (synced ? " • letra sincronizada" : " • rolagem manual"); }
    }

    interface HttpGet {
        String fetch(String url, String referer) throws Exception;
    }

    static final HttpGet DEFAULT_HTTP = (address, referer) -> {
        URL u = new URL(address);
        if (!"https".equals(u.getProtocol())) throw new IOException("HTTPS required");
        HttpURLConnection conn = (HttpURLConnection) u.openConnection();
        conn.setConnectTimeout(TIMEOUT_MS);
        conn.setReadTimeout(TIMEOUT_MS);
        conn.setRequestProperty("User-Agent", "TonalHub/0.19.0 (https://github.com/mikerock12/tonal-hub)");
        if (referer != null && !referer.isEmpty()) conn.setRequestProperty("Referer", referer);
        int code = conn.getResponseCode();
        if (code != 200) throw new IOException("HTTP " + code);
        try (InputStream in = conn.getInputStream(); ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            byte[] buf = new byte[4096];
            int n, total = 0;
            while ((n = in.read(buf)) != -1) {
                total += n;
                if (total > MAX_BYTES) throw new IOException("Response too large");
                out.write(buf, 0, n);
            }
            return new String(out.toByteArray(), StandardCharsets.UTF_8);
        } finally {
            conn.disconnect();
        }
    };

    static String cleanTrackName(String name) {
        if (name == null) return "";
        int dash = name.indexOf(" - ");
        if (dash > 0) name = name.substring(0, dash);
        return name.replaceAll("(?i)\\s*[\\(\\[](feat\\.?|ft\\.?|with|remaster(?:ed)?|live|deluxe|radio edit)[^\\)\\]]*[\\)\\]]", "").trim();
    }

    static String norm(String text) {
        if (text == null) return "";
        String n = Normalizer.normalize(text, Normalizer.Form.NFD).replaceAll("\\p{M}+", "");
        return n.toLowerCase(Locale.ROOT).replaceAll("[^\\p{L}\\p{N}]+", " ").trim();
    }

    static boolean artistMatches(String wanted, String candidate) {
        String w = norm(wanted), c = norm(candidate);
        if (w.isEmpty() || c.isEmpty()) return false;
        return w.equals(c) || (w.length() >= 3 && (c.contains(w) || w.contains(c)));
    }

    static boolean titleMatches(String wanted, String candidate) {
        String w = norm(cleanTrackName(wanted)), c = norm(cleanTrackName(candidate));
        if (w.isEmpty() || c.isEmpty()) return false;
        return w.equals(c) || (w.length() >= 4 && (c.startsWith(w + " ") || w.startsWith(c + " ")));
    }

    static boolean hasTimestamps(String text) {
        return text != null && text.matches("(?s).*\\[\\d{1,3}:\\d{1,2}(?:[.:]\\d{1,3})?\\].*");
    }

    static boolean hasUsableLyrics(String text) {
        if (text == null || text.isEmpty()) return false;
        int lines = 0, chars = 0;
        for (String raw : text.split("\n")) {
            String l = raw.trim();
            if (l.isEmpty() || l.matches("(?i)^\\[(ti|ar|al|by|offset|re|ve):.*\\]$")) continue;
            l = l.replaceAll("\\[\\d{1,3}:\\d{1,2}(?:[.:]\\d{1,3})?\\]", "").trim();
            if (l.isEmpty()) continue;
            if (l.startsWith("作词") || l.startsWith("作曲") || l.startsWith("编曲")
                    || l.startsWith("歌曲名") || l.startsWith("歌手名")) continue;
            lines++;
            chars += l.length();
        }
        return lines >= 2 && chars >= 16;
    }

    static String unescapeHtml(String s) {
        if (s == null) return "";
        return s.replace("&apos;", "'").replace("&#39;", "'").replace("&#58;", ":")
            .replace("&#10;", "\n").replace("&#13;", "").replace("&quot;", "\"")
            .replace("&amp;", "&").replace("&lt;", "<").replace("&gt;", ">");
    }

    static Match tryLocalSidecar(String localFilePath) {
        if (localFilePath == null || localFilePath.isEmpty()) return null;
        File f = new File(localFilePath);
        if (!f.isFile()) return null;
        String name = f.getName();
        int dot = name.lastIndexOf('.');
        String base = dot > 0 ? name.substring(0, dot) : name;
        File dir = f.getParentFile();
        if (dir == null) return null;
        for (String ext : new String[]{".lrc", ".txt"}) {
            File side = new File(dir, base + ext);
            if (!side.isFile() || side.length() <= 0 || side.length() > MAX_BYTES) continue;
            try {
                String text = new String(java.nio.file.Files.readAllBytes(side.toPath()), StandardCharsets.UTF_8).trim();
                if (!hasUsableLyrics(text)) continue;
                String label = ".lrc".equals(ext) ? "Arquivo local (.lrc)" : "Arquivo local (.txt)";
                return hasTimestamps(text) ? new Match("local", label, text, "") : new Match("local", label, "", text);
            } catch (Exception ignored) {}
        }
        return null;
    }

    static String pickNetEaseId(String json, String title, String artist, int durationMs) throws JSONException {
        JSONArray songs = new JSONObject(json).optJSONObject("result") != null
            ? new JSONObject(json).optJSONObject("result").optJSONArray("songs") : null;
        if (songs == null) return "";
        String bestId = ""; double bestDiff = Double.MAX_VALUE;
        for (int i = 0; i < songs.length(); i++) {
            JSONObject o = songs.optJSONObject(i); if (o == null) continue;
            if (!titleMatches(title, o.optString("name"))) continue;
            JSONArray arts = o.optJSONArray("artists"); boolean artOk = false;
            if (arts != null) for (int j = 0; j < arts.length(); j++)
                if (artistMatches(artist, arts.optJSONObject(j).optString("name"))) { artOk = true; break; }
            if (!artOk) continue;
            double dur = o.optDouble("duration", 0) / 1000.0;
            double diff = durationMs > 0 && dur > 0 ? Math.abs(dur - durationMs / 1000.0) : 0;
            if (durationMs > 0 && dur > 0 && diff > MAX_DURATION_DIFF_SEC) continue;
            if (diff < bestDiff) { bestDiff = diff; bestId = String.valueOf(o.optLong("id")); }
        }
        return bestId;
    }

    static Match parseNetEaseLyric(String json) throws JSONException {
        JSONObject lrcObj = new JSONObject(json).optJSONObject("lrc");
        String lrc = lrcObj == null ? "" : lrcObj.optString("lyric", "").trim();
        if (!hasUsableLyrics(lrc)) return null;
        return hasTimestamps(lrc) ? new Match("netease", "NetEase", lrc, "") : new Match("netease", "NetEase", "", lrc);
    }

    static String[] pickKuGou(String json, String title, String artist, int durationMs) throws JSONException {
        JSONArray cands = new JSONObject(json).optJSONArray("candidates");
        if (cands == null) return null;
        String[] best = null; double bestDiff = Double.MAX_VALUE;
        for (int i = 0; i < cands.length(); i++) {
            JSONObject o = cands.optJSONObject(i); if (o == null) continue;
            if (!titleMatches(title, o.optString("song")) || !artistMatches(artist, o.optString("singer"))) continue;
            double dur = o.optDouble("duration", 0) / 1000.0;
            double diff = durationMs > 0 && dur > 0 ? Math.abs(dur - durationMs / 1000.0) : 0;
            if (durationMs > 0 && dur > 0 && diff > MAX_DURATION_DIFF_SEC) continue;
            String id = o.optString("id"), key = o.optString("accesskey");
            if (!id.isEmpty() && !key.isEmpty() && diff < bestDiff) { bestDiff = diff; best = new String[]{id, key}; }
        }
        return best;
    }

    static Match parseKuGouDownload(String json) throws JSONException {
        String encoded = new JSONObject(json).optString("content", "");
        if (encoded.isEmpty()) return null;
        String lrc = new String(Base64.getDecoder().decode(encoded), StandardCharsets.UTF_8).trim();
        if (!hasUsableLyrics(lrc)) return null;
        return hasTimestamps(lrc) ? new Match("kugou", "KuGou", lrc, "") : new Match("kugou", "KuGou", "", lrc);
    }

    static String pickQqMid(String json, String title, String artist, int durationMs) throws JSONException {
        JSONObject data = new JSONObject(json).optJSONObject("data");
        JSONObject song = data == null ? null : data.optJSONObject("song");
        JSONArray list = song == null ? null : song.optJSONArray("list");
        if (list == null) return "";
        String bestMid = ""; double bestDiff = Double.MAX_VALUE;
        for (int i = 0; i < list.length(); i++) {
            JSONObject o = list.optJSONObject(i); if (o == null) continue;
            if (!titleMatches(title, o.optString("songname"))) continue;
            JSONArray singers = o.optJSONArray("singer"); boolean artOk = false;
            if (singers != null) for (int j = 0; j < singers.length(); j++)
                if (artistMatches(artist, singers.optJSONObject(j).optString("name"))) { artOk = true; break; }
            if (!artOk) continue;
            double dur = o.optDouble("interval", 0);
            double diff = durationMs > 0 && dur > 0 ? Math.abs(dur - durationMs / 1000.0) : 0;
            if (durationMs > 0 && dur > 0 && diff > MAX_DURATION_DIFF_SEC) continue;
            String mid = o.optString("songmid");
            if (!mid.isEmpty() && diff < bestDiff) { bestDiff = diff; bestMid = mid; }
        }
        return bestMid;
    }

    static Match parseQqLyric(String json) throws JSONException {
        String lrc = unescapeHtml(new JSONObject(json).optString("lyric", "")).trim();
        if (!hasUsableLyrics(lrc)) return null;
        return hasTimestamps(lrc) ? new Match("qqmusic", "QQ Music", lrc, "") : new Match("qqmusic", "QQ Music", "", lrc);
    }

    static String pickMiguUrl(String json, String title, String artist) throws JSONException {
        JSONObject data = new JSONObject(json).optJSONObject("songResultData");
        JSONArray list = data == null ? null : data.optJSONArray("result");
        if (list == null) return "";
        for (int i = 0; i < list.length(); i++) {
            JSONObject o = list.optJSONObject(i); if (o == null) continue;
            if (!titleMatches(title, o.optString("name"))) continue;
            JSONArray singers = o.optJSONArray("singers"); boolean artOk = false;
            if (singers != null) for (int j = 0; j < singers.length(); j++)
                if (artistMatches(artist, singers.optJSONObject(j).optString("name"))) { artOk = true; break; }
            if (!artOk) continue;
            String url = o.optString("lyricUrl", "").trim();
            if (url.startsWith("https://")) return url;
        }
        return "";
    }

    static Match parseMiguLyric(String text) {
        String lrc = text == null ? "" : text.trim();
        if (!hasUsableLyrics(lrc)) return null;
        return hasTimestamps(lrc) ? new Match("migu", "Migu", lrc, "") : new Match("migu", "Migu", "", lrc);
    }

    static Match parseLyricsOvh(String json) throws JSONException {
        String plain = new JSONObject(json).optString("lyrics", "").trim();
        if (!hasUsableLyrics(plain)) return null;
        return new Match("lyricsovh", "lyrics.ovh", "", plain);
    }

    private static String enc(String s) {
        try { return URLEncoder.encode(s == null ? "" : s, "UTF-8").replace("+", "%20"); }
        catch (UnsupportedEncodingException e) { return ""; }
    }

    /** Executes enabled alternative providers sequentially on the worker thread. */
    static Match searchAlternatives(String title, String artist, int durationMs, LivingConfig cfg,
                                    HttpGet http, java.util.function.Consumer<String> onStatus) {
        return searchAlternatives(title, artist, durationMs, cfg, http, onStatus, false);
    }

    /** engineCatalogs = NetEase e QQ Music já consultados pelo motor compartilhado (0.25.0): não repete. */
    static Match searchAlternatives(String title, String artist, int durationMs, LivingConfig cfg,
                                    HttpGet http, java.util.function.Consumer<String> onStatus, boolean engineCatalogs) {
        String cleanTitle = cleanTrackName(title), cleanArtist = artist == null ? "" : artist.trim();
        if (cleanTitle.isEmpty() || cleanArtist.isEmpty()) return null;

        if (cfg.lyricNetease && !engineCatalogs) {
            if (onStatus != null) onStatus.accept("Buscando letra em fonte alternativa (NetEase)…");
            try {
                String search = http.fetch("https://music.163.com/api/search/get?s=" + enc(cleanArtist + " " + cleanTitle) + "&type=1&limit=5", null);
                String id = pickNetEaseId(search, title, artist, durationMs);
                if (!id.isEmpty()) {
                    Match m = parseNetEaseLyric(http.fetch("https://music.163.com/api/song/lyric?id=" + id + "&lv=1&tv=-1", null));
                    if (m != null) return m;
                }
            } catch (Exception ignored) {}
        }

        if (cfg.lyricKugou) {
            if (onStatus != null) onStatus.accept("Buscando letra em fonte alternativa (KuGou)…");
            try {
                String q = "https://lyrics.kugou.com/search?ver=1&man=yes&client=pc&keyword=" + enc(cleanArtist + " - " + cleanTitle)
                    + (durationMs > 0 ? "&duration=" + durationMs : "");
                String[] cand = pickKuGou(http.fetch(q, null), title, artist, durationMs);
                if (cand != null) {
                    String dl = "https://lyrics.kugou.com/download?ver=1&client=pc&id=" + enc(cand[0])
                        + "&accesskey=" + enc(cand[1]) + "&fmt=lrc&charset=utf8";
                    Match m = parseKuGouDownload(http.fetch(dl, null));
                    if (m != null) return m;
                }
            } catch (Exception ignored) {}
        }

        if (cfg.lyricQqMusic && !engineCatalogs) {
            if (onStatus != null) onStatus.accept("Buscando letra em fonte alternativa (QQ Music)…");
            try {
                String search = http.fetch("https://c.y.qq.com/soso/fcgi-bin/client_search_cp?w=" + enc(cleanArtist + " " + cleanTitle) + "&format=json&n=5", null);
                String mid = pickQqMid(search, title, artist, durationMs);
                if (!mid.isEmpty()) {
                    String lr = http.fetch("https://c.y.qq.com/lyric/fcgi-bin/fcg_query_lyric_new.fcg?songmid=" + enc(mid) + "&format=json&nobase64=1", "https://y.qq.com/");
                    Match m = parseQqLyric(lr);
                    if (m != null) return m;
                }
            } catch (Exception ignored) {}
        }

        if (cfg.lyricMigu) {
            if (onStatus != null) onStatus.accept("Buscando letra em fonte alternativa (Migu)…");
            try {
                String search = http.fetch("https://pd.musicapp.migu.cn/MIGUM3.0/v1.0/content/search_all.do?text="
                    + enc(cleanArtist + " " + cleanTitle) + "&pageNo=1&pageSize=5&searchSwitch=%7B%22song%22%3A1%7D", null);
                String url = pickMiguUrl(search, title, artist);
                if (!url.isEmpty()) {
                    Match m = parseMiguLyric(http.fetch(url, null));
                    if (m != null) return m;
                }
            } catch (Exception ignored) {}
        }

        if (cfg.lyricOvh) {
            if (onStatus != null) onStatus.accept("Buscando letra em fonte alternativa (lyrics.ovh)…");
            try {
                String body = http.fetch("https://api.lyrics.ovh/v1/" + enc(cleanArtist) + "/" + enc(cleanTitle), null);
                Match m = parseLyricsOvh(body);
                if (m != null) return m;
            } catch (Exception ignored) {}
        }

        return null;
    }

    private LyricsProviders() {}
}
