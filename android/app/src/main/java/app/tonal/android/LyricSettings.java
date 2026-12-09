package app.tonal.android;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.SystemClock;
import java.util.HashMap;
import org.json.*;

/**
 * Preferências do motor de letras: modo de exibição (Original, Original + tradução, Só tradução),
 * serviço de tradução escolhido e serviços ligados. Desde a 0.25.0 nenhum serviço usa chave: as chaves
 * de IA/DeepL/Google Cloud da 0.24.0 (Secrets("lyrics")) são apagadas uma vez. Tradução automática:
 * MyMemory até a cota gratuita do dia acabar e depois o Google Tradutor, com aviso.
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

    static boolean enabled(Context c, String id, boolean fallback) { return prefs(c).getBoolean("enabled." + id, fallback); }
    static void setEnabled(Context c, String id, boolean on) { prefs(c).edit().putBoolean("enabled." + id, on).apply(); synchronized (lock) { failures.remove(id); } }

    /** Remove, uma vez, chaves, modelos e escolhas das fontes retiradas na 0.25.0 (IA, DeepL, Google Cloud). */
    static void purgeRemoved(Context c) {
        SharedPreferences p = prefs(c);
        if (p.getBoolean("purgedRemoved0250", false)) return;
        synchronized (lock) {
            try { new Secrets(c, "lyrics").clear(); } catch (Exception ignored) {}
            try {
                java.security.KeyStore ks = java.security.KeyStore.getInstance("AndroidKeyStore");
                ks.load(null);
                if (ks.containsAlias("tonal.lyrics.v1")) ks.deleteEntry("tonal.lyrics.v1");
            } catch (Exception ignored) {}
            SharedPreferences.Editor e = p.edit();
            for (String id : new String[]{"openai", "anthropic", "gemini", "deepl", "google_cloud"}) { e.remove("enabled." + id); e.remove("model." + id); }
            String manual = p.getString("manual", "");
            if (!manual.isEmpty() && !"google_web".equals(manual) && !"mymemory".equals(manual)) e.remove("manual");
            e.putBoolean("purgedRemoved0250", true).apply();
        }
    }

    // Cota gratuita do MyMemory: 5.000 caracteres por dia (UTC). O serviço avisa quando acabou; o saldo
    // local evita gastar pedidos que já se sabe que serão recusados. Quando zera, a cadeia usa o Google.
    static final int MYMEMORY_DAILY = 5000;
    private static String utcDay() {
        java.text.SimpleDateFormat f = new java.text.SimpleDateFormat("yyyy-MM-dd", java.util.Locale.ROOT);
        f.setTimeZone(java.util.TimeZone.getTimeZone("UTC"));
        return f.format(new java.util.Date());
    }
    static int myMemoryLeft(Context c) {
        SharedPreferences p = prefs(c);
        if (!utcDay().equals(p.getString("mymemory.day", ""))) return MYMEMORY_DAILY;
        return Math.max(0, MYMEMORY_DAILY - p.getInt("mymemory.used", 0));
    }
    /** Soma o que a tradução enviou ao MyMemory e zera o saldo do dia se o serviço disse que a cota acabou. */
    static void recordMyMemory(Context c, JSONObject translation) {
        JSONObject args = new JSONObject();
        MusicStore.put(args, "translation", translation);
        JSONObject n = LyricsNative.call("notice", args);
        int sent = n.optInt("myMemoryChars");
        boolean exhausted = n.optBoolean("myMemoryQuota");
        if (sent <= 0 && !exhausted) return;
        synchronized (lock) {
            SharedPreferences p = prefs(c);
            String day = utcDay();
            int used = day.equals(p.getString("mymemory.day", "")) ? p.getInt("mymemory.used", 0) : 0;
            used = exhausted ? MYMEMORY_DAILY : Math.min(MYMEMORY_DAILY, used + sent);
            p.edit().putString("mymemory.day", day).putInt("mymemory.used", used).apply();
        }
    }
    /** Aviso para o painel quando a cadeia trocou de serviço (ex.: cota do MyMemory -> Google). */
    static String notice(JSONObject translation) {
        JSONObject args = new JSONObject();
        MusicStore.put(args, "translation", translation);
        return LyricsNative.call("notice", args).optString("notice");
    }

    // Disjuntor simples: três falhas de rede/servidor seguidas pausam a fonte por 5 minutos.
    static boolean degraded(String id) {
        synchronized (lock) {
            JSONObject f = failures.get(id);
            return f != null && (f.optBoolean("credentialRejected") || f.optLong("openUntilMs") > SystemClock.elapsedRealtime());
        }
    }
    /** Pausa por fonte: 3 transitórias = 5 min, quota = 1 h, 429 = Retry-After (mín. 30 s). */
    static void report(String id, String outcome, long retryAfterMs) {
        if (id == null || id.isEmpty() || outcome == null) return;
        if ("mymemory".equals(id) && "quota".equals(outcome)) return; // cota diária: saldo do dia, não disjuntor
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
            MusicStore.put(s, "hasCredential", true); // nenhuma fonte usa chave desde a 0.25.0
            MusicStore.put(s, "degraded", degraded(id));
            MusicStore.put(state, id, s);
        }
        JSONObject args = new JSONObject();
        MusicStore.put(args, "state", state);
        JSONArray out = LyricsNative.call("registry", args).optJSONArray("providers");
        return out == null ? new JSONArray() : out;
    }

    static JSONArray translationProviders(Context c) {
        purgeRemoved(c);
        JSONArray out = new JSONArray();
        JSONArray all = registry(c);
        for (int i = 0; i < all.length(); i++) {
            JSONObject p = all.optJSONObject(i);
            if (!"translation".equals(p.optString("role"))) continue;
            String id = p.optString("id");
            MusicStore.put(p, "enabled", enabled(c, id, p.optBoolean("implemented")));
            if ("mymemory".equals(id)) {
                int left = myMemoryLeft(c);
                MusicStore.put(p, "quotaLeft", left);
                MusicStore.put(p, "quotaText", left > 0 ? "Cota gratuita de hoje: cerca de " + left + " de " + MYMEMORY_DAILY + " caracteres"
                                                        : "Cota gratuita de hoje esgotada: o Google Tradutor assume até a cota renovar");
            }
            out.put(p);
        }
        return out;
    }

    /** Serviços para a cadeia, na ordem automática do núcleo (MyMemory -> Google), só os ligados. */
    static JSONArray chainProviders(Context c, JSONArray attemptsOut) {
        purgeRemoved(c);
        JSONArray out = new JSONArray();
        JSONObject base = LyricsNative.call("registry", new JSONObject());
        JSONArray order = base.optJSONArray("order");
        if (order == null) return out;
        for (int i = 0; i < order.length(); i++) {
            String id = order.optString(i);
            if (!enabled(c, id, true)) continue;
            // A cota do MyMemory é decidida pelo saldo do dia (com aviso), não pelo disjuntor.
            if (!"mymemory".equals(id) && degraded(id)) { if (attemptsOut != null) attemptsOut.put(id + ":circuit_open"); continue; }
            JSONObject e = new JSONObject();
            MusicStore.put(e, "id", id);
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
