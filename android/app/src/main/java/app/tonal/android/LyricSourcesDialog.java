package app.tonal.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.net.Uri;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;
import java.util.HashMap;
import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Fontes das letras e das traduções (menu principal), 0.25.0: só fontes gratuitas, sem chave e sem IA.
 * Mostra as fontes que funcionam de verdade, com o resultado do teste, os serviços de tradução (MyMemory
 * até a cota gratuita do dia acabar, depois Google Tradutor), links para buscar a letra em outros sites e a
 * importação de arquivo TXT/LRC/SRT. Os testes nunca guardam nem mostram o texto da letra.
 */
final class LyricSourcesDialog {
    static final int IMPORT_LYRICS = 421, IMPORT_TRANSLATION = 422;
    private static final int MAX_IMPORT = 256 * 1024;

    static void show(Activity a) {
        Ui ui = new Ui(a);
        LivingConfig cfg = LivingConfig.load(a);
        LinearLayout body = ui.column();
        ui.pad(body, 18, 8);
        body.addView(ui.text("A busca tenta as fontes ligadas na ordem abaixo e para na primeira que tiver a letra desta versão. Elas recebem só título, artista, álbum e duração. Nenhuma pede conta ou chave.", 13, Ui.MUTED));

        HashMap<String, TextView> status = new HashMap<>();
        ui.space(body, 10);
        body.addView(ui.title("Fontes de letras", 18));
        JSONArray registry = LyricSettings.registry(a);
        for (int i = 0; i < registry.length(); i++) {
            JSONObject p = registry.optJSONObject(i);
            if (p == null || !"lyrics".equals(p.optString("role")) || !p.optBoolean("implemented")) continue;
            String id = p.optString("id");
            if (!hasFlag(id)) continue;
            Switch sw = source(a, p.optString("label"), note(id, p), flag(cfg, id), on -> { setFlag(cfg, id, on); cfg.save(a); });
            sw.setTag("lyric-source-" + id);
            body.addView(sw);
            TextView st = ui.text("", 12, Ui.ACCENT_SOFT);
            st.setTag("lyric-source-status-" + id);
            body.addView(st);
            status.put(id, st);
        }
        body.addView(ui.text("NetEase, QQ Music, KuGou e Migu não têm API pública oficial de letras: continuam como nas versões anteriores, ficam só na memória e podem ser desligadas. O Unison mostra o link da letra e quem a enviou.", 12, 0xffffcf8a));

        ui.space(body, 16);
        body.addView(ui.title("Tradução para português", 18));
        body.addView(ui.text("Automática: MyMemory enquanto houver cota gratuita no dia; quando acaba, o Google Tradutor assume e o painel avisa. A tradução é feita em blocos de versos, sem enviar os tempos.", 12, Ui.MUTED));
        JSONArray translators = LyricSettings.translationProviders(a);
        for (int i = 0; i < translators.length(); i++) {
            JSONObject p = translators.optJSONObject(i);
            String id = p.optString("id");
            if (!p.optBoolean("implemented") || "user_import".equals(id)) continue;
            Switch sw = source(a, p.optString("label"), p.optString("quotaText", p.optString("note")), p.optBoolean("enabled"), on -> LyricSettings.setEnabled(a, id, on));
            sw.setTag("translation-provider-" + id);
            body.addView(sw);
            TextView st = ui.text("", 12, Ui.ACCENT_SOFT);
            st.setTag("translation-status-" + id);
            body.addView(st);
            status.put("t:" + id, st);
        }

        MusicStore store = MusicStore.get(a);
        String title = store.current.optString("title"), artist = store.current.optString("artist");
        ui.space(body, 16);
        body.addView(ui.title("Buscar em outras fontes", 18));
        if (title.isEmpty() || artist.isEmpty()) {
            body.addView(ui.text("Toque uma música para ver links de busca da letra dela em outros sites.", 12, Ui.MUTED));
        } else {
            body.addView(ui.text("Abre a busca no navegador. O Tonal não copia letras desses sites: se encontrar, importe o arquivo ou cole a letra.", 12, Ui.MUTED));
            JSONObject args = new JSONObject();
            MusicStore.put(args, "title", title); MusicStore.put(args, "artist", artist); MusicStore.put(args, "album", store.current.optString("album"));
            MusicStore.put(args, "durationMs", store.current.optInt("durationMs"));
            JSONArray links = LyricsNative.call("referenceLinks", args).optJSONArray("links");
            LinearLayout row = null;
            for (int i = 0; links != null && i < links.length(); i++) {
                JSONObject l = links.optJSONObject(i);
                String url = l.optString("url");
                if (!url.startsWith("https://")) continue;
                if (row == null || row.getChildCount() >= 2) { row = ui.row(); body.addView(row); }
                TextView b = ui.action(l.optString("label"), () -> {
                    try { a.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url))); }
                    catch (Exception e) { Toast.makeText(a, "Nenhum navegador disponível", Toast.LENGTH_SHORT).show(); }
                });
                b.setTag("reference-link-" + l.optString("id"));
                ui.weight(row, b);
            }
        }

        ui.space(body, 16);
        LinearLayout actions = ui.row();
        TextView test = ui.action("Testar fontes", () -> {});
        test.setTag("test-lyric-sources");
        ui.weight(actions, test);
        TextView importLyrics = ui.action("Importar letra", () -> pick(a, IMPORT_LYRICS));
        importLyrics.setTag("import-lyrics-file");
        ui.weight(actions, importLyrics);
        TextView importTranslation = ui.action("Importar tradução", () -> pick(a, IMPORT_TRANSLATION));
        importTranslation.setTag("import-translation-file");
        ui.weight(actions, importTranslation);
        body.addView(actions);
        body.addView(ui.text("Testar fontes busca a música atual (ou uma faixa de referência) em cada fonte, uma por vez, e traduz duas linhas curtas. Arquivos aceitos: TXT, LRC e SRT de até 256 KiB.", 12, Ui.MUTED));

        boolean[] running = {false};
        ui.clickable(test, () -> {
            if (running[0]) return;
            running[0] = true;
            test.setText("Testando…");
            String tTitle = title.isEmpty() || artist.isEmpty() ? "Bohemian Rhapsody" : title;
            String tArtist = title.isEmpty() || artist.isEmpty() ? "Queen" : artist;
            String tAlbum = title.isEmpty() || artist.isEmpty() ? "A Night at the Opera" : store.current.optString("album");
            int tDuration = title.isEmpty() || artist.isEmpty() ? 354000 : store.current.optInt("durationMs");
            for (TextView v : status.values()) v.setText("Na fila do teste…");
            new Thread(() -> {
                for (String key : status.keySet().toArray(new String[0])) {
                    TextView v = status.get(key);
                    String text;
                    if (key.startsWith("t:")) {
                        String id = key.substring(2);
                        a.runOnUiThread(() -> v.setText("Traduzindo…"));
                        JSONObject r = MusicLyrics.probeTranslation(a, id);
                        String s = r.optString("status");
                        text = ("ready".equals(s) ? "Traduziu" : "rate_limited".equals(s) || "quota".equals(r.optString("detail")) ? "Cota esgotada agora" : "Não traduziu agora (" + (s.isEmpty() ? "sem resposta" : s) + ")")
                            + " • " + seconds(r.optLong("ms"));
                        if (!r.optString("notice").isEmpty()) text += " • " + r.optString("notice");
                    } else {
                        a.runOnUiThread(() -> v.setText("Buscando…"));
                        JSONObject r = MusicLyrics.probeLyrics(a, key, tTitle, tArtist, tAlbum, tDuration);
                        String s = r.optString("status");
                        text = (r.optBoolean("found") ? "Encontrou a letra" + (r.optBoolean("synced") ? " sincronizada" : " (sem tempos)")
                                : "rate_limited".equals(s) ? "Limite de uso agora" : "unavailable".equals(s) ? "Sem resposta agora" : "Sem esta letra")
                            + " • " + seconds(r.optLong("ms"));
                    }
                    String shown = text;
                    a.runOnUiThread(() -> v.setText(shown));
                }
                a.runOnUiThread(() -> { running[0] = false; test.setText("Testar fontes"); });
            }, "TonalLyricSourceTest").start();
        });

        ScrollView scroll = new ScrollView(a);
        scroll.addView(body);
        new AlertDialog.Builder(a).setTitle("Fontes das letras e das traduções").setView(scroll).setPositiveButton("Fechar", null).show();
    }

    private static String seconds(long ms) { return String.format(java.util.Locale.forLanguageTag("pt-BR"), "%.1f s", ms / 1000.0); }

    private static void pick(Activity a, int request) {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE)
            .putExtra(Intent.EXTRA_MIME_TYPES, new String[]{"text/*", "application/octet-stream", "application/x-subrip"});
        try { a.startActivityForResult(i, request); } catch (Exception e) { Toast.makeText(a, "Nenhum seletor de arquivos disponível", Toast.LENGTH_SHORT).show(); }
    }

    /** Resultado do seletor: lê até 256 KiB em UTF-8 fora da UI e entrega à página da música aberta. */
    static void importResult(Activity a, int request, int result, Intent data) {
        if ((request != IMPORT_LYRICS && request != IMPORT_TRANSLATION) || result != Activity.RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        new Thread(() -> {
            String text = null, error = null;
            try (java.io.InputStream in = a.getContentResolver().openInputStream(uri)) {
                if (in == null) throw new java.io.IOException();
                byte[] buf = new byte[MAX_IMPORT + 1];
                int n = 0, r;
                while (n < buf.length && (r = in.read(buf, n, buf.length - n)) > 0) n += r;
                if (n > MAX_IMPORT) error = "Arquivo maior que 256 KiB.";
                else {
                    int start = n >= 3 && (buf[0] & 0xff) == 0xEF && (buf[1] & 0xff) == 0xBB && (buf[2] & 0xff) == 0xBF ? 3 : 0;
                    text = new String(buf, start, n - start, java.nio.charset.StandardCharsets.UTF_8);
                    if (text.trim().isEmpty()) { text = null; error = "Arquivo vazio."; }
                }
            } catch (Exception e) { error = "Não foi possível ler o arquivo."; }
            String content = text, failure = error;
            a.runOnUiThread(() -> {
                String msg = failure != null ? failure : MusicPanel.importFromFile(a, content, request == IMPORT_TRANSLATION);
                Toast.makeText(a, msg, Toast.LENGTH_LONG).show();
            });
        }, "TonalLyricImport").start();
    }

    private static boolean hasFlag(String id) {
        switch (id) { case "local": case "lrclib": case "unison": case "netease": case "qqmusic": case "karalyr": case "kugou": case "migu": case "lyricsovh": return true; default: return false; }
    }
    private static boolean flag(LivingConfig c, String id) {
        switch (id) {
            case "local": return c.lyricLocalSidecar;
            case "lrclib": return c.lyricLrclib;
            case "unison": return c.lyricUnison;
            case "netease": return c.lyricNetease;
            case "qqmusic": return c.lyricQqMusic;
            case "karalyr": return c.lyricKaralyr;
            case "kugou": return c.lyricKugou;
            case "migu": return c.lyricMigu;
            default: return c.lyricOvh;
        }
    }
    private static void setFlag(LivingConfig c, String id, boolean on) {
        switch (id) {
            case "local": c.lyricLocalSidecar = on; break;
            case "lrclib": c.lyricLrclib = on; break;
            case "unison": c.lyricUnison = on; break;
            case "netease": c.lyricNetease = on; break;
            case "qqmusic": c.lyricQqMusic = on; break;
            case "karalyr": c.lyricKaralyr = on; break;
            case "kugou": c.lyricKugou = on; break;
            case "migu": c.lyricMigu = on; break;
            default: c.lyricOvh = on;
        }
    }
    private static String note(String id, JSONObject p) {
        if ("local".equals(id)) return "Arquivo .lrc ou .txt ao lado da música. Nada sai do aparelho.";
        String n = p.optString("note");
        return n.isEmpty() ? "Gratuita, sem chave." : n;
    }

    private static Switch source(Activity a, String name, String hint, boolean on, java.util.function.Consumer<Boolean> change) {
        Switch sw = new Switch(a);
        android.text.SpannableStringBuilder text = new android.text.SpannableStringBuilder(name);
        int start = text.length();
        if (hint != null && !hint.isEmpty()) {
            text.append('\n').append(hint);
            text.setSpan(new android.text.style.RelativeSizeSpan(0.82f), start, text.length(), 0);
            text.setSpan(new android.text.style.ForegroundColorSpan(Ui.MUTED), start, text.length(), 0);
        }
        sw.setText(text);
        sw.setTextColor(Ui.TEXT);
        sw.setTextSize(15);
        sw.setChecked(on);
        sw.setPadding(0, 12, 0, 4);
        sw.setOnCheckedChangeListener((v, checked) -> change.accept(checked));
        return sw;
    }

    private LyricSourcesDialog() {}
}
