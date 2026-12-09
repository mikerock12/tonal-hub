package app.tonal.android;
import android.content.Context;
import org.json.*;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/**
 * Teste ao vivo da tradução no Android (0.25.1): a cadeia do app com a rede real do aparelho, a mesma
 * pilha HTTP do celular. Lê listas de versos de files/lyric-live/*.json (cada uma {"name","lines":[{id,text,time}]}),
 * colocadas por adb só no emulador. Relata apenas metadados: nunca versos ou traduções.
 * Uso: am instrument -w -e action lyricLiveTranslation [-e provider google_web] [-e resetQuota true]
 */
final class LyricLiveTranslation {
    static String run(Context c, String provider, boolean resetQuota) throws Exception {
        File dir = new File(c.getExternalFilesDir(null), "lyric-live");
        File[] files = dir.listFiles((d, n) -> n.endsWith(".json"));
        JSONArray results = new JSONArray();
        if (resetQuota) c.getSharedPreferences("lyrics-settings", Context.MODE_PRIVATE).edit().remove("mymemory.day").remove("mymemory.used").commit();
        if (files != null) {
            java.util.Arrays.sort(files);
            for (File f : files) {
                JSONObject spec = new JSONObject(new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8));
                JSONArray lines = spec.getJSONArray("lines");
                JSONArray providers = null;
                if (!provider.isEmpty()) providers = new JSONArray().put(new JSONObject().put("id", provider).put("enabled", true));
                JSONArray trace = new JSONArray();
                MusicLyrics.Http http = (m, u, h, b, t) -> {
                    long t0 = android.os.SystemClock.elapsedRealtime();
                    WebRequest.Response resp = MusicLyrics.DEFAULT_HTTP.exchange(m, u, h, b, t);
                    try {
                        trace.put(new JSONObject().put("host", new java.net.URI(u).getHost()).put("status", resp.status)
                            .put("ms", android.os.SystemClock.elapsedRealtime() - t0).put("urlLength", u.length()).put("bodyBytes", resp.body.length()).put("timeoutMs", t));
                    } catch (Exception ignored) {}
                    return resp;
                };
                JSONObject r = MusicLyrics.translateLines(c, http, lines, providers, provider);
                r.put("trace", trace);
                r.put("name", spec.optString("name", f.getName())).put("lines", lines.length());
                r.put("myMemoryLeftAfter", LyricSettings.myMemoryLeft(c));
                results.put(r);
            }
        }
        boolean passed = results.length() > 0;
        for (int i = 0; i < results.length(); i++) {
            String s = results.getJSONObject(i).optString("status");
            passed = passed && ("ready".equals(s) || "not_needed".equals(s));
        }
        return new JSONObject().put("passed", passed).put("provider", provider.isEmpty() ? "auto" : provider).put("results", results).toString();
    }
    private LyricLiveTranslation() {}
}
