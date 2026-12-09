package app.tonal.android;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.SystemClock;
import java.util.HashMap;
import org.json.*;

/**
 * Preferências do motor de letras (0.24.0): modo de exibição (Original, Original + tradução, Só tradução),
 * fonte de tradução escolhida, fontes ligadas, modelos e chaves de API. Chaves ficam cifradas pelo
 * Android Keystore em Secrets("lyrics"), nunca no backup, no log ou de volta na tela.
 * Os mesmos valores servem ao Tonalify e ao IndieTonal (processos diferentes, mesmo app).
 */
final class LyricSettings {
    static final String ORIGINAL = "original", BILINGUAL = "bilingual", TRANSLATION_ONLY = "translation_only";
    private static final String PREFS = "lyrics-settings";
    private static final Object lock = new Object();
    private static final HashMap<String, JSONObject> failures = new HashMap<>(); // id -> estado do circuito (regra no núcleo C++)

    private static SharedPreferences prefs(Context c) { return c.getApplicationContext().getSharedPreferences(PREFS, 0); }

    /** Modo salvo; na primeira abertura migra a antiga tradução automática (ligada por padrão) para bilíngue. */
    static String viewMode(Context c, boolean existingUser) {
        SharedPreferences p = prefs(c);
        String stored = p.getString("viewMode", "");
        if (isMode(stored)) return stored;
        String mode = existingUser ? BILINGUAL : ORIGINAL;
        if (LyricsNative.READY) {
            JSONObject args = new JSONObject();
            MusicStore.put(args, "stored", stored);
            MusicStore.put(args, "legacy", existingUser ? 1 : -1);
            String migrated = LyricsNative.call("migrateViewMode", args).optString("mode");
            if (isMode(migrated)) mode = migrated;
        }
        p.edit().putString("viewMode", mode).apply();
        return mode;
    }
    static boolean isMode(String m) { return ORIGINAL.equals(m) || BILINGUAL.equals(m) || TRANSLATION_ONLY.equals(m); }
    static void setViewMode(Context c, String mode) { if (isMode(mode)) prefs(c).edit().putString("viewMode", mode).apply(); }
    static String manualProvider(Context c) { return prefs(c).getString("manual", ""); }
    static void setManualProvider(Context c, String id) { prefs(c).edit().putString("manual", id == null ? "" : id).apply(); }

    private static JSONObject keys(Context c) { JSONObject k = new Secrets(c, "lyrics").load(); return k == null ? new JSONObject() : k; }
    static boolean hasKey(Context c, String id) { return !keys(c).optString(id).isEmpty(); }
    static boolean setKey(Context c, String id, String key) {
        if (key == null || key.trim().isEmpty() || key.length() > 512) return false;
        synchronized (lock) {
            try { JSONObject k = keys(c); k.put(id, key.trim()); new Secrets(c, "lyrics").save(k); failures.remove(id); return true; }
            catch (Exception e) { return false; }
        }
    }
    static void clearKey(Context c, String id) {
        synchronized (lock) {
            try { JSONObject k = keys(c); k.remove(id); new Secrets(c, "lyrics").save(k); } catch (Exception ignored) {}
            failures.remove(id);
        }
    }
    static boolean enabled(Context c, String id, boolean fallback) { return prefs(c).getBoolean("enabled." + id, fallback); }
    static void setEnabled(Context c, String id, boolean on) { prefs(c).edit().putBoolean("enabled." + id, on).apply(); synchronized (lock) { failures.remove(id); } }
    static String model(Context c, String id) {
        String m = prefs(c).getString("model." + id, "");
        return m.isEmpty() && "anthropic".equals(id) ? "claude-opus-5-5" : m;
    }
    static void setModel(Context c, String id, String model) { prefs(c).edit().putString("model." + id, model == null ? "" : model.trim().substring(0, Math.min(100, model.trim().length()))).apply(); }

    // Disjuntor simples: três falhas de rede/servidor seguidas pausam a fonte por 5 minutos.
    static boolean degraded(String id) {
        synchronized (lock) {
            JSONObject f = failures.get(id);
            return f != null && (f.optBoolean("credentialRejected") || f.optLong("openUntilMs") > SystemClock.elapsedRealtime());
        }
    }
    /** Pausa por fonte: 3 transitórias = 5 min, quota = 1 h, 429 = Retry-After (mín. 30 s), chave recusada até trocar. */
    static void report(String id, String outcome, long retryAfterMs) {
        if (id == null || id.isEmpty() || outcome == null) return;
        synchronized (lock) {
            JSONObject state = failures.get(id);
            JSONObject args = new JSONObject();
            try {
                if (state != null) { args.put("failures", state.optInt("failures")); args.put("openUntilMs", state.optLong("openUntilMs")); args.put("credentialRejected", state.optBoolean("credentialRejected")); }
                args.put("outcome", outcome).put("retryAfterMs", retryAfterMs).put("nowMs", SystemClock.elapsedRealtime());
            } catch (JSONException e) { return; }
            JSONObject next = LyricsNative.call("breaker", args);
            if (!next.has("failures")) return;
            if (next.optInt("failures") == 0 && !next.optBoolean("open")) failures.remove(id); else failures.put(id, next);
        }
    }

    /** Registro do núcleo com o estado deste aparelho (ligada, chave guardada, pausada). */
    static JSONArray registry(Context c) {
        JSONObject state = new JSONObject();
        JSONObject base = LyricsNative.call("registry", new JSONObject());
        JSONArray all = base.optJSONArray("providers");
        if (all == null) return new JSONArray();
        for (int i = 0; i < all.length(); i++) {
            JSONObject p = all.optJSONObject(i);
            String id = p.optString("id");
            JSONObject s = new JSONObject();
            MusicStore.put(s, "enabled", enabled(c, id, p.optBoolean("defaultEnabled")));
            MusicStore.put(s, "hasCredential", !p.optBoolean("needsCredential") || hasKey(c, id));
            MusicStore.put(s, "degraded", degraded(id));
            MusicStore.put(state, id, s);
        }
        JSONObject args = new JSONObject();
        MusicStore.put(args, "state", state);
        JSONArray out = LyricsNative.call("registry", args).optJSONArray("providers");
        return out == null ? new JSONArray() : out;
    }

    static JSONArray translationProviders(Context c) {
        JSONArray out = new JSONArray();
        JSONArray all = registry(c);
        for (int i = 0; i < all.length(); i++) {
            JSONObject p = all.optJSONObject(i);
            if (!"translation".equals(p.optString("role"))) continue;
            String id = p.optString("id");
            MusicStore.put(p, "enabled", enabled(c, id, p.optBoolean("implemented")));
            MusicStore.put(p, "hasKey", p.optBoolean("needsCredential") && hasKey(c, id));
            MusicStore.put(p, "model", model(c, id));
            MusicStore.put(p, "needsModel", "openai".equals(id) || "anthropic".equals(id) || "gemini".equals(id));
            out.put(p);
        }
        return out;
    }

    /** Fontes para a cadeia de tradução: só ligadas, com chave quando exigem, e fora do disjuntor. */
    static JSONArray chainProviders(Context c, JSONArray attemptsOut) {
        JSONArray out = new JSONArray();
        JSONObject k = keys(c);
        JSONArray all = registry(c);
        for (int i = 0; i < all.length(); i++) {
            JSONObject p = all.optJSONObject(i);
            if (!"translation".equals(p.optString("role")) || !p.optBoolean("implemented")) continue;
            String id = p.optString("id");
            if (!enabled(c, id, true)) continue;
            String key = k.optString(id);
            if (p.optBoolean("needsCredential") && key.isEmpty()) continue;
            if (degraded(id)) { if (attemptsOut != null) attemptsOut.put(id + ":circuit_open"); continue; }
            JSONObject e = new JSONObject();
            MusicStore.put(e, "id", id);
            MusicStore.put(e, "apiKey", key);
            MusicStore.put(e, "model", model(c, id));
            MusicStore.put(e, "enabled", true);
            out.put(e);
        }
        return out;
    }

    static String hostsOf(JSONArray registry, String providerId) {
        for (int i = 0; i < registry.length(); i++) {
            JSONObject p = registry.optJSONObject(i);
            if (providerId.equals(p.optString("id"))) return p.optString("hosts");
        }
        return "";
    }
    static boolean hostAllowed(String hosts, String host) {
        if (host == null) return false;
        for (String h : hosts.split(",")) if (!h.isEmpty() && h.equals(host)) return true;
        return false;
    }

    private LyricSettings() {}
}
