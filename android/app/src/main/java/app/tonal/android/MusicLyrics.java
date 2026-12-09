package app.tonal.android;

import android.content.Context;
import android.os.*;
import org.json.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.concurrent.*;

/**
 * Letra e tradução da faixa atual, sobre o motor compartilhado com o Windows (src/lyrics via LyricsNative):
 * o C++ decide cada pedido (LRCLIB, Unison, NetEase, QQ Music e Karalyr com validação de artista/título/
 * versão/duração; KuGou, Migu e lyrics.ovh pela cascata herdada; tradução MyMemory → Google Tradutor, sem
 * chaves nem IA desde a 0.25.0) e esta classe só executa o HTTP. Só busca por pedido explícito. Nunca
 * registra texto de letra, tradução ou URL de tradução.
 */
final class MusicLyrics implements AutoCloseable {
    interface Http { WebRequest.Response exchange(String method, String url, JSONArray headers, String body, int timeoutMs); }
    static final Http DEFAULT_HTTP = (m, u, h, b, t) -> WebRequest.exchange(m, u, h, b, t, 1024 * 1024);
    static final String USER_AGENT = "TonalHub/" + BuildConfig.VERSION_NAME + " (https://github.com/mikerock12/tonal-hub)";

    private final MusicStore store;
    private final Context context;
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final Handler main = new Handler(Looper.getMainLooper());
    private volatile boolean closed;
    private String retryKey = "";
    private int retries;
    private final LinkedHashMap<String, JSONArray> cache = new LinkedHashMap<>();
    private final HashMap<String, String[]> cacheProvider = new HashMap<>();
    private final LinkedHashMap<String, String> translations = new LinkedHashMap<>(); // chave → tradução serializada
    private final Http http;
    private final LyricsProviders.HttpGet altFetcher;
    private static JSONObject aliases;

    MusicLyrics(MusicStore store) { this(store, DEFAULT_HTTP, LyricsProviders.DEFAULT_HTTP); }
    MusicLyrics(MusicStore store, Http http) { this(store, http, LyricsProviders.DEFAULT_HTTP); }
    MusicLyrics(MusicStore store, Http http, LyricsProviders.HttpGet altFetcher) {
        this.store = store; this.context = store.app; this.http = http; this.altFetcher = altFetcher;
    }

    private void result(int generation, Runnable r) { main.post(() -> { if (!closed && generation == store.generation) { r.run(); store.lyricVersion++; } }); }

    void fetch() { if (store.busy) return; retries = 0; fetchAttempt(); }
    void refresh() { if (store.busy) return; String k = MusicStore.key(store.current); cache.remove(k); cacheProvider.remove(k); fetch(); }

    private JSONObject aliases() { return aliases(context); }
    private static JSONObject aliases(Context context) {
        synchronized (MusicLyrics.class) {
            if (aliases == null) {
                try (InputStream in = context.getAssets().open("lyrics/aliases.json")) { aliases = new JSONObject(new String(in.readAllBytes(), StandardCharsets.UTF_8)); }
                catch (Exception e) { aliases = new JSONObject(); }
            }
            return aliases;
        }
    }

    private void fetchAttempt() {
        if (store.busy || store.current.length() == 0) return;
        String key = MusicStore.key(store.current), title = store.current.optString("title"), artist = store.current.optString("artist"),
               album = store.current.optString("album"), localFile = store.current.optString("localFile");
        int duration = store.current.optInt("durationMs"), g = ++store.generation;
        if (!key.equals(retryKey)) { retryKey = key; retries = 0; }
        if (cache.containsKey(key)) {
            String[] prov = cacheProvider.getOrDefault(key, new String[]{"lrclib", "LRCLIB"});
            setSource(cache.get(key), prov[0], prov[1]);
            store.lyricStatus = prov[1] + " • cache desta sessão"; store.lyricVersion++; store.analyze(); return;
        }
        LivingConfig cfg = LivingConfig.current;
        if (cfg.lyricLocalSidecar && !localFile.isEmpty()) {
            LyricsProviders.Match local = LyricsProviders.tryLocalSidecar(localFile);
            if (local != null) { accept(local.text(), false, local.providerLabel, "local"); store.lyricStatus = local.statusLabel(); store.lyricVersion++; return; }
        }
        if (!LyricsNative.READY) { store.lyricStatus = "Motor de letras indisponível neste aparelho. Importe TXT/LRC."; store.lyricVersion++; return; }
        // NetEase e QQ Music passam pelo motor compartilhado (validação de identidade); a cascata Java
        // cobre KuGou, Migu e lyrics.ovh.
        boolean legacy = cfg.lyricKugou || cfg.lyricMigu || cfg.lyricOvh;
        store.busy = true; store.clearLyricSource(); store.lines = new JSONArray();
        store.lyricStatus = "Buscando letra…";
        JSONObject args = new JSONObject();
        MusicStore.put(args, "title", title); MusicStore.put(args, "artist", artist); MusicStore.put(args, "album", album);
        MusicStore.put(args, "durationMs", duration); MusicStore.put(args, "lrclib", cfg.lyricLrclib); MusicStore.put(args, "legacy", legacy);
        MusicStore.put(args, "unison", cfg.lyricUnison); MusicStore.put(args, "netease", cfg.lyricNetease);
        MusicStore.put(args, "qqmusic", cfg.lyricQqMusic); MusicStore.put(args, "karalyr", cfg.lyricKaralyr);
        MusicStore.put(args, "userAgent", USER_AGENT); MusicStore.put(args, "aliases", aliases());
        JSONArray credits = new JSONArray();
        for (String a : artist.split(",")) if (!a.trim().isEmpty()) credits.put(a.trim());
        MusicStore.put(args, "artists", credits);
        worker.execute(() -> {
            JSONObject res = null;
            long h = LyricsNative.lookupNew(LyricsNative.bytes(args.toString()));
            try {
                JSONArray registry = LyricSettings.registry(context);
                long started = SystemClock.elapsedRealtime();
                while (h != 0 && !closed && g == store.generation) {
                    // Meta da especificação: até 8 s por faixa somando todas as fontes.
                    if (SystemClock.elapsedRealtime() - started > LOOKUP_BUDGET_MS) LyricsNative.lookupExpire(h, LyricsNative.bytes("time_budget"));
                    JSONObject req = LyricsNative.object(LyricsNative.lookupNext(h));
                    if (req == null) break;
                    if ("LEGACY".equals(req.optString("method"))) {
                        LyricsProviders.Match alt = LyricsProviders.searchAlternatives(title, artist, duration, cfg, altFetcher, msg -> result(g, () -> store.lyricStatus = msg), true);
                        JSONObject r = new JSONObject();
                        MusicStore.put(r, "found", alt != null);
                        if (alt != null) {
                            MusicStore.put(r, "providerId", alt.providerId); MusicStore.put(r, "providerLabel", alt.providerLabel);
                            MusicStore.put(r, "synced", alt.syncedLyrics); MusicStore.put(r, "plain", alt.plainLyrics);
                        }
                        LyricsNative.lookupLegacy(h, LyricsNative.bytes(r.toString()));
                        continue;
                    }
                    String label = labelOf(registry, req.optString("providerId"));
                    result(g, () -> store.lyricStatus = "Buscando letra • " + label + "…");
                    WebRequest.Response response = execute(req, registry);
                    LyricsNative.lookupConsume(h, response.status, LyricsNative.bytes(response.retryAfter), LyricsNative.bytes(response.body));
                }
                if (h != 0) res = LyricsNative.object(LyricsNative.lookupResult(h));
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            } finally { if (h != 0) LyricsNative.lookupFree(h); }
            JSONObject found = res == null ? new JSONObject() : res;
            result(g, () -> finishLookup(found, g));
        });
    }

    static final long LOOKUP_BUDGET_MS = 8000;
    static final int TRANSLATION_BUDGET_MS = 10000;

    private static String labelOf(JSONArray registry, String id) {
        for (int i = 0; i < registry.length(); i++) {
            JSONObject p = registry.optJSONObject(i);
            if (p != null && id.equals(p.optString("id"))) return p.optString("label", id);
        }
        return id;
    }

    private WebRequest.Response execute(JSONObject req, JSONArray registry) throws InterruptedException { return execute(http, req, registry); }

    /** Executa um pedido do núcleo só para os hosts declarados pela fonte no registro. */
    private static WebRequest.Response execute(Http http, JSONObject req, JSONArray registry) throws InterruptedException {
        int delay = req.optInt("delayBeforeMs");
        if (delay > 0) Thread.sleep(Math.min(delay, 60_000));
        String url = req.optString("url"), provider = req.optString("providerId");
        String host;
        try { host = new java.net.URI(url).getHost(); } catch (Exception e) { host = null; }
        if (!LyricSettings.hostAllowed(LyricSettings.hostsOf(registry, provider), host)) return new WebRequest.Response(0, "", "");
        return http.exchange(req.optString("method", "GET"), url, withUserAgent(req.optJSONArray("headers")), req.optString("body"), req.optInt("timeoutMs", 12000));
    }

    /**
     * Todo pedido de letra ou tradução sai identificado como Tonal. Sem isso o HttpURLConnection manda
     * "Dalvik/…", que o Google trata como robô (302 para a página de captcha) — a causa da tradução
     * indisponível no celular na 0.25.0.
     */
    static JSONArray withUserAgent(JSONArray headers) {
        JSONArray out = new JSONArray();
        boolean has = false;
        if (headers != null) for (int i = 0; i < headers.length(); i++) {
            JSONArray h = headers.optJSONArray(i);
            if (h == null) continue;
            has = has || "user-agent".equalsIgnoreCase(h.optString(0));
            out.put(h);
        }
        if (!has) out.put(new JSONArray().put("User-Agent").put(USER_AGENT));
        return out;
    }

    private void finishLookup(JSONObject r, int g) {
        store.busy = false;
        if (r.optBoolean("found")) {
            String text = r.optString("text"), label = r.optString("attribution", r.optString("providerLabel", "LRCLIB"));
            if (r.optBoolean("instrumental")) { store.clearLyricSource(); store.lines = new JSONArray(); store.lyricProviderId = r.optString("providerId"); store.lyricSourceLabel = label; store.lyricStatus = "Faixa instrumental • " + label; retries = 0; return; }
            accept(text, r.optBoolean("synced"), label, r.optString("providerId"));
            store.lyricSourceUrl = r.optString("sourceUrl");
            store.lyricContributor = r.optString("contributor");
            store.lyricContributorUrl = r.optString("contributorUrl");
            retries = 0;
            store.lyricStatus = store.lines.length() == 0 ? "Letra não disponível • " + label : r.optBoolean("synced") ? label + " • letra sincronizada" : label + " • sem tempos; rolagem manual";
            return;
        }
        String status = r.optString("status");
        boolean temporary = "rate_limited".equals(status) || "unavailable".equals(status);
        if (temporary && retries < 2) {
            int delay = Math.min(60_000, Math.max(r.optInt("retryAfterMs"), 1500 * (1 << retries++)));
            store.busy = true; store.lyricStatus = "Serviço de letras ocupado • nova tentativa em " + (delay / 1000) + " s…";
            main.postDelayed(() -> { if (!closed && g == store.generation) { store.busy = false; fetchAttempt(); } }, delay);
            return;
        }
        retries = 0;
        store.lyricStatus = "rate_limited".equals(status) ? "Serviço de letras com limite de uso agora. Tente mais tarde ou importe TXT/LRC/SRT."
                : "unavailable".equals(status) ? "Serviços de letras temporariamente indisponíveis. Tente novamente ou importe TXT/LRC/SRT."
                : "Letra não encontrada nas fontes gratuitas. Use Buscar em outras fontes ou importe TXT/LRC/SRT.";
    }

    /** Guarda a letra-fonte (ids L1…) e mostra as linhas sem tradução. */
    private void accept(String text, boolean synced, String label, String providerId) {
        JSONArray rows = MusicStore.parseLyrics(text);
        setSource(rows, providerId, label);
        String key = MusicStore.key(store.current);
        if (cache.size() >= 30) { String first = cache.keySet().iterator().next(); cache.remove(first); cacheProvider.remove(first); }
        cache.put(key, rows); cacheProvider.put(key, new String[]{providerId, label});
        store.analyze();
    }

    private void setSource(JSONArray rows, String providerId, String label) {
        store.clearLyricSource();
        JSONArray source = new JSONArray(), shown = new JSONArray();
        for (int i = 0; i < rows.length(); i++) {
            JSONObject r = rows.optJSONObject(i), s = new JSONObject(), v = new JSONObject();
            MusicStore.put(s, "id", "L" + (i + 1)); MusicStore.put(s, "text", r.optString("text")); MusicStore.put(s, "time", r.optInt("time", -1));
            MusicStore.put(v, "time", r.optInt("time", -1)); MusicStore.put(v, "text", r.optString("text"));
            source.put(s); shown.put(v);
        }
        store.lyricSource = source; store.lines = shown; store.lyricProviderId = providerId == null ? "" : providerId; store.lyricSourceLabel = label == null ? "" : label;
    }

    /** Letra fornecida pela pessoa (TXT/LRC colado ou arquivo TXT/LRC/SRT). */
    void importLyrics(String text) {
        store.generation++; store.busy = false;
        JSONArray rows = MusicStore.parseLyrics(text);
        if (LyricsNative.READY && text != null && text.contains("-->")) { // SRT: o núcleo converte os tempos
            JSONObject args = new JSONObject(); MusicStore.put(args, "text", text);
            JSONArray parsed = LyricsNative.call("parseLyrics", args).optJSONArray("lines");
            if (parsed != null && parsed.length() > 0) rows = parsed;
        }
        setSource(rows, "local", "Letra fornecida por você");
        store.lyricStatus = "Letra fornecida por você"; store.analyze(); store.lyricVersion++;
    }

    /** Tradução colada pela pessoa: alinhada por linha quando bate; senão fica como texto corrido. */
    boolean importTranslation(String text) {
        if (store.lyricSource.length() == 0 && store.lines.length() > 0) setSource(store.lines, store.lyricProviderId, store.lyricSourceLabel);
        if (store.lyricSource.length() == 0 || !LyricsNative.READY) return false;
        JSONObject args = new JSONObject();
        MusicStore.put(args, "lines", store.lyricSource); MusicStore.put(args, "text", text.substring(0, Math.min(100000, text.length())));
        JSONObject t = LyricsNative.call("importTranslation", args);
        if ("unavailable".equals(t.optString("status"))) return false;
        store.generation++; store.busy = false; apply(t); store.lyricVersion++;
        return true;
    }

    void cancel() { store.generation++; store.busy = false; main.removeCallbacksAndMessages(null); }

    // ------------------------------------------------------------------ Testar fontes (diálogo de fontes)
    static final String[] LEGACY_SOURCES = {"kugou", "migu", "lyricsovh"};

    /** Busca a faixa de referência só na fonte indicada. Devolve {found, synced, status, ms}; nunca o texto. */
    static JSONObject probeLyrics(Context context, String sourceId, String title, String artist, String album, int durationMs) {
        JSONObject out = new JSONObject();
        long started = SystemClock.elapsedRealtime();
        if (!LyricsNative.READY) { MusicStore.put(out, "status", "engine_unavailable"); return out; }
        boolean legacy = java.util.Arrays.asList(LEGACY_SOURCES).contains(sourceId);
        JSONObject args = new JSONObject();
        MusicStore.put(args, "title", title); MusicStore.put(args, "artist", artist); MusicStore.put(args, "album", album);
        MusicStore.put(args, "durationMs", durationMs); MusicStore.put(args, "userAgent", USER_AGENT); MusicStore.put(args, "aliases", aliases(context));
        for (String id : new String[]{"lrclib", "unison", "netease", "qqmusic", "karalyr"}) MusicStore.put(args, id, id.equals(sourceId));
        MusicStore.put(args, "legacy", legacy);
        LivingConfig only = new LivingConfig();
        only.lyricKugou = "kugou".equals(sourceId); only.lyricMigu = "migu".equals(sourceId); only.lyricOvh = "lyricsovh".equals(sourceId);
        JSONObject res = null;
        long h = LyricsNative.lookupNew(LyricsNative.bytes(args.toString()));
        try {
            JSONArray registry = LyricSettings.registry(context);
            while (h != 0) {
                if (SystemClock.elapsedRealtime() - started > LOOKUP_BUDGET_MS) LyricsNative.lookupExpire(h, LyricsNative.bytes("time_budget"));
                JSONObject req = LyricsNative.object(LyricsNative.lookupNext(h));
                if (req == null) break;
                if ("LEGACY".equals(req.optString("method"))) {
                    LyricsProviders.Match alt = LyricsProviders.searchAlternatives(title, artist, durationMs, only, LyricsProviders.DEFAULT_HTTP, null, true);
                    JSONObject r = new JSONObject();
                    MusicStore.put(r, "found", alt != null);
                    if (alt != null) {
                        MusicStore.put(r, "providerId", alt.providerId); MusicStore.put(r, "providerLabel", alt.providerLabel);
                        MusicStore.put(r, "synced", alt.syncedLyrics); MusicStore.put(r, "plain", alt.plainLyrics);
                    }
                    LyricsNative.lookupLegacy(h, LyricsNative.bytes(r.toString()));
                    continue;
                }
                WebRequest.Response response = execute(DEFAULT_HTTP, req, registry);
                LyricsNative.lookupConsume(h, response.status, LyricsNative.bytes(response.retryAfter), LyricsNative.bytes(response.body));
            }
            if (h != 0) res = LyricsNative.object(LyricsNative.lookupResult(h));
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        } finally { if (h != 0) LyricsNative.lookupFree(h); }
        if (res == null) res = new JSONObject();
        MusicStore.put(out, "found", res.optBoolean("found"));
        MusicStore.put(out, "synced", res.optBoolean("synced"));
        MusicStore.put(out, "status", res.optString("status"));
        MusicStore.put(out, "ms", SystemClock.elapsedRealtime() - started);
        return out;
    }

    /** Traduz duas linhas curtas em inglês só pelo serviço indicado. Devolve {status, notice, ms}; nunca o texto. */
    static JSONObject probeTranslation(Context context, String providerId) {
        JSONArray lines = new JSONArray();
        String[] sample = {"The night is young and the city is awake", "We sing together until the morning light"};
        for (int i = 0; i < sample.length; i++) {
            JSONObject l = new JSONObject(); MusicStore.put(l, "id", "L" + (i + 1)); MusicStore.put(l, "text", sample[i]); MusicStore.put(l, "time", -1); lines.put(l);
        }
        JSONObject provider = new JSONObject(); MusicStore.put(provider, "id", providerId); MusicStore.put(provider, "enabled", true);
        return translateLines(context, DEFAULT_HTTP, lines, new JSONArray().put(provider), providerId);
    }

    /**
     * Cadeia de tradução completa com a rede do app, fora da tela (teste de fontes e teste ao vivo do emulador).
     * providers nulo = ordem automática do app (MyMemory -> Google). Devolve só metadados: estado, serviço,
     * tentativas, cobertura, aviso e tempo; nunca versos ou traduções.
     */
    static JSONObject translateLines(Context context, Http http, JSONArray lines, JSONArray providers, String manual) {
        JSONObject out = new JSONObject();
        long started = SystemClock.elapsedRealtime();
        if (!LyricsNative.READY) { MusicStore.put(out, "status", "engine_unavailable"); return out; }
        JSONArray skipped = new JSONArray();
        JSONObject args = new JSONObject();
        MusicStore.put(args, "lines", lines);
        MusicStore.put(args, "providers", providers != null ? providers : LyricSettings.chainProviders(context, skipped));
        MusicStore.put(args, "manualProvider", manual == null ? "" : manual); MusicStore.put(args, "target", "pt-BR");
        MusicStore.put(args, "budgetMs", TRANSLATION_BUDGET_MS); MusicStore.put(args, "myMemoryCharsLeft", LyricSettings.myMemoryLeft(context));
        MusicStore.put(args, "userAgent", USER_AGENT);
        JSONObject t = null;
        long h = LyricsNative.chainNew(LyricsNative.bytes(args.toString()));
        try {
            JSONArray registry = LyricSettings.registry(context);
            while (h != 0) {
                JSONObject req = LyricsNative.object(LyricsNative.chainNext(h, SystemClock.elapsedRealtime() - started));
                if (req == null) break;
                WebRequest.Response response = execute(http, req, registry);
                JSONObject outcome = LyricsNative.object(LyricsNative.chainConsume(h, response.status, LyricsNative.bytes(response.retryAfter), LyricsNative.bytes(response.body)));
                if (outcome != null) LyricSettings.report(outcome.optString("provider"), outcome.optString("outcome"), outcome.optLong("retryAfterMs"));
            }
            if (h != 0) t = LyricsNative.object(LyricsNative.chainResult(h));
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        } finally { if (h != 0) LyricsNative.chainFree(h); }
        if (t == null) t = new JSONObject();
        LyricSettings.recordMyMemory(context, t);
        JSONArray attempts = t.optJSONArray("attempts") == null ? new JSONArray() : t.optJSONArray("attempts");
        for (int i = 0; i < skipped.length(); i++) attempts.put(skipped.opt(i));
        MusicStore.put(out, "status", t.optString("status"));
        MusicStore.put(out, "detail", t.optString("detail"));
        MusicStore.put(out, "providerId", t.optString("providerId"));
        MusicStore.put(out, "completeness", t.optDouble("completeness", 0));
        MusicStore.put(out, "attempts", attempts);
        MusicStore.put(out, "notice", LyricSettings.notice(t));
        MusicStore.put(out, "ms", SystemClock.elapsedRealtime() - started);
        return out;
    }

    // ------------------------------------------------------------------ tradução
    /** Pedido automático (modo com tradução). Uma tradução pronta desta versão da letra não é refeita. */
    void translate(String lang) {
        if (store.busy || store.lines.length() == 0) return;
        if ("pt".equals(lang)) { store.lyricStatus = "A letra já está em português."; return; }
        if (store.lyricTranslation != null && sameRevision(store.lyricTranslation) &&
            ("ready".equals(store.lyricTranslation.optString("status")) || "not_needed".equals(store.lyricTranslation.optString("status")))) return;
        run(LyricSettings.manualProvider(context));
    }

    /** Troca a fonte da tradução ("" = automática): refaz só a tradução. */
    void translateWith(String providerId) {
        if (store.lines.length() == 0) return;
        if (store.busy) { store.generation++; store.busy = false; }
        store.lyricTranslation = null;
        run(providerId == null ? "" : providerId);
    }

    private String revision() {
        JSONObject args = new JSONObject(); MusicStore.put(args, "lines", store.lyricSource);
        return LyricsNative.call("revision", args).optString("revision");
    }
    private boolean sameRevision(JSONObject t) { return t.optString("originalRevision").equals(revision()); }

    private JSONObject sourceRights(JSONArray registry) {
        String id = store.lyricProviderId.isEmpty() ? "lrclib" : store.lyricProviderId;
        for (int i = 0; i < registry.length(); i++) {
            JSONObject p = registry.optJSONObject(i);
            if (id.equals(p.optString("id"))) return p;
        }
        return new JSONObject();
    }

    private void run(String manual) {
        if (store.busy) return;
        if (!LyricsNative.READY) { store.lyricStatus = "Motor de tradução indisponível neste aparelho."; return; }
        if (store.lyricSource.length() == 0) setSource(store.lines, store.lyricProviderId, store.lyricSourceLabel);
        JSONArray registry = LyricSettings.registry(context);
        JSONObject rights = sourceRights(registry);
        boolean cacheAllowed = rights.optBoolean("cacheAllowed", true);
        JSONObject keyArgs = new JSONObject();
        MusicStore.put(keyArgs, "revision", revision()); MusicStore.put(keyArgs, "target", "pt-BR");
        MusicStore.put(keyArgs, "provider", manual.isEmpty() ? "auto" : "manual:" + manual);
        String cacheKey = LyricsNative.call("translationKey", keyArgs).optString("key");
        String cached = translations.get(cacheKey);
        if (cached == null && cacheAllowed) cached = readDisk(cacheKey);
        if (cached != null) {
            try { apply(new JSONObject(cached)); store.lyricVersion++; return; } catch (JSONException ignored) {}
        }
        store.busy = true; int g = ++store.generation;
        store.lyricStatus = "Traduzindo para pt-BR…";
        JSONArray skipped = new JSONArray();
        JSONObject args = new JSONObject();
        MusicStore.put(args, "lines", store.lyricSource);
        MusicStore.put(args, "providers", LyricSettings.chainProviders(context, skipped));
        MusicStore.put(args, "manualProvider", manual);
        MusicStore.put(args, "target", "pt-BR");
        MusicStore.put(args, "title", store.current.optString("title"));
        MusicStore.put(args, "artist", store.current.optString("artist"));
        MusicStore.put(args, "budgetMs", TRANSLATION_BUDGET_MS);
        MusicStore.put(args, "myMemoryCharsLeft", LyricSettings.myMemoryLeft(context));
        MusicStore.put(args, "userAgent", USER_AGENT);
        JSONObject r = new JSONObject();
        MusicStore.put(r, "translationAllowed", true);
        MusicStore.put(r, "thirdPartyProcessingAllowed", rights.optBoolean("thirdPartyProcessingAllowed", true));
        MusicStore.put(args, "rights", r);
        worker.execute(() -> {
            JSONObject t = null;
            long h = LyricsNative.chainNew(LyricsNative.bytes(args.toString()));
            long started = SystemClock.elapsedRealtime();
            try {
                while (h != 0 && !closed && g == store.generation) {
                    JSONObject req = LyricsNative.object(LyricsNative.chainNext(h, SystemClock.elapsedRealtime() - started));
                    if (req == null) break;
                    String label = labelOf(registry, req.optString("providerId"));
                    result(g, () -> store.lyricStatus = "Traduzindo para pt-BR • " + label + "…");
                    WebRequest.Response response = execute(req, registry);
                    JSONObject outcome = LyricsNative.object(LyricsNative.chainConsume(h, response.status, LyricsNative.bytes(response.retryAfter), LyricsNative.bytes(response.body)));
                    if (outcome != null) LyricSettings.report(outcome.optString("provider"), outcome.optString("outcome"), outcome.optLong("retryAfterMs"));
                }
                if (h != 0) t = LyricsNative.object(LyricsNative.chainResult(h));
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            } finally { if (h != 0) LyricsNative.chainFree(h); }
            JSONObject done = t == null ? new JSONObject() : t;
            try { JSONArray attempts = done.optJSONArray("attempts"); if (attempts == null) { attempts = new JSONArray(); done.put("attempts", attempts); } for (int i = 0; i < skipped.length(); i++) attempts.put(skipped.opt(i)); } catch (JSONException ignored) {}
            LyricSettings.recordMyMemory(context, done);
            if ("ready".equals(done.optString("status"))) {
                String serialized = done.toString();
                synchronized (translations) { if (translations.size() >= 64) translations.remove(translations.keySet().iterator().next()); translations.put(cacheKey, serialized); }
                if (cacheAllowed) writeDisk(cacheKey, serialized);
            }
            result(g, () -> { store.busy = false; apply(done); });
        });
    }

    /** Linhas exibidas = alinhamento do núcleo: tradução sob a última linha do bloco, "only" na primeira. */
    private void apply(JSONObject t) {
        store.lyricTranslation = t;
        JSONObject args = new JSONObject();
        MusicStore.put(args, "lines", store.lyricSource); MusicStore.put(args, "translation", t);
        JSONArray rows = LyricsNative.call("align", args).optJSONArray("rows");
        if (rows != null && rows.length() == store.lyricSource.length()) store.lines = rows;
        JSONObject info = new JSONObject();
        String status = t.optString("status");
        for (String k : new String[]{"status", "providerId", "providerLabel", "kind", "kindLabel", "sourceLanguage", "detail"}) MusicStore.put(info, k, t.optString(k));
        // Troca automática de serviço (cota diária do MyMemory esgotada -> Google): sempre informada.
        String notice = LyricSettings.notice(t);
        MusicStore.put(info, "notice", notice);
        MusicStore.put(info, "completeness", t.optDouble("completeness", 0));
        MusicStore.put(info, "unaligned", !t.optString("unalignedText").isEmpty());
        MusicStore.put(info, "statusLabel", statusLabel(status));
        store.translationInfo = info;
        if ("ready".equals(status) || "partial".equals(status)) {
            int translated = 0, eligible = 0;
            for (int i = 0; i < store.lines.length(); i++) {
                JSONObject row = store.lines.optJSONObject(i);
                if (row.optString("text").isEmpty()) continue;
                eligible++;
                if (!row.optBoolean("gap")) translated++;
            }
            store.lyricStatus = "Tradução pt-BR • " + t.optString("kindLabel") + " • " + translated + "/" + eligible + " linhas" + ("partial".equals(status) ? " • parcial: lacunas marcadas" : "");
            if (!t.optString("unalignedText").isEmpty()) store.lyricStatus = "Tradução fornecida por você • sem alinhamento por verso";
        } else store.lyricStatus = statusLabel(status);
        if (!notice.isEmpty()) { store.lyricStatus += " • " + notice; store.translationNotice = notice; }
    }

    static String statusLabel(String status) {
        switch (status) {
            case "ready": return "Tradução completa";
            case "partial": return "Tradução parcial";
            case "not_needed": return "A letra já está em português";
            case "unconfigured": return "Nenhum serviço de tradução ligado";
            case "rate_limited": return "Limite de uso do provedor atingido; tente mais tarde";
            case "rights_restricted": return "Tradução indisponível por restrição da fonte da letra";
            default: return "Tradução indisponível";
        }
    }

    /** Texto de origem/método para o painel ("Letra: LRCLIB · Tradução: …"). */
    static String sourceText(MusicStore s) {
        StringBuilder b = new StringBuilder();
        if (!s.lyricSourceLabel.isEmpty()) b.append("Letra: ").append(s.lyricSourceLabel);
        JSONObject i = s.translationInfo;
        String status = i.optString("status");
        if ("ready".equals(status) || "partial".equals(status)) {
            if (b.length() > 0) b.append("  ·  ");
            // kindLabel já nomeia o serviço ("Tradução automática (MyMemory)").
            b.append("Tradução: ").append(i.optString("kindLabel"));
            if ("partial".equals(status)) b.append(" • parcial ").append(Math.round(i.optDouble("completeness") * 100)).append('%');
        } else if (!status.isEmpty()) {
            if (b.length() > 0) b.append("  ·  ");
            b.append(i.optString("statusLabel"));
        }
        if (!i.optString("notice").isEmpty()) { if (b.length() > 0) b.append("  ·  "); b.append(i.optString("notice")); }
        if (!s.lyricContributor.isEmpty()) { if (b.length() > 0) b.append("  ·  "); b.append("Unison: enviada por ").append(s.lyricContributor); }
        return b.toString();
    }

    // Cache privado e descartável (cacheDir): só traduções completas de fontes que permitem cache, 7 dias, até 300.
    private File diskDir() { return new File(context.getCacheDir(), "lyrics-translations"); }
    private File diskFile(String key) {
        try {
            byte[] d = java.security.MessageDigest.getInstance("SHA-256").digest(key.getBytes(StandardCharsets.UTF_8));
            StringBuilder hex = new StringBuilder(); for (int i = 0; i < 16; i++) hex.append(String.format(Locale.ROOT, "%02x", d[i]));
            return new File(diskDir(), hex + ".json");
        } catch (Exception e) { return null; }
    }
    private String readDisk(String key) {
        File f = diskFile(key);
        if (f == null || !f.isFile() || f.length() > 2 * 1024 * 1024) return null;
        try {
            JSONObject o = new JSONObject(new String(java.nio.file.Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8));
            if (o.optLong("expiresAt") < System.currentTimeMillis()) { f.delete(); return null; }
            return o.optJSONObject("translation") == null ? null : o.optJSONObject("translation").toString();
        } catch (Exception e) { return null; }
    }
    private void writeDisk(String key, String serialized) {
        File f = diskFile(key);
        if (f == null) return;
        try {
            File dir = diskDir(); dir.mkdirs();
            File[] all = dir.listFiles();
            if (all != null && all.length >= 300) { Arrays.sort(all, Comparator.comparingLong(File::lastModified)); for (int i = 0; i <= all.length - 300; i++) all[i].delete(); }
            JSONObject o = new JSONObject(); o.put("v", 1); o.put("expiresAt", System.currentTimeMillis() + 7L * 24 * 3600 * 1000); o.put("translation", new JSONObject(serialized));
            File tmp = new File(dir, f.getName() + ".tmp");
            java.nio.file.Files.write(tmp.toPath(), o.toString().getBytes(StandardCharsets.UTF_8));
            if (!tmp.renameTo(f)) tmp.delete();
        } catch (Exception ignored) {}
    }
    static void clearTranslationCache(Context c) {
        File[] all = new File(c.getCacheDir(), "lyrics-translations").listFiles();
        if (all != null) for (File f : all) f.delete();
    }

    public void close() { closed = true; worker.shutdownNow(); main.removeCallbacksAndMessages(null); store.busy = false; }
}
