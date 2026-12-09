package app.tonal.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;

/** Escolher fontes das letras das músicas (menu principal). A busca segue esta ordem. */
final class LyricSourcesDialog {
    static void show(Activity a) {
        Ui ui = new Ui(a);
        LivingConfig cfg = LivingConfig.load(a);
        LinearLayout body = ui.column();
        ui.pad(body, 18, 8);
        body.addView(ui.text("A busca tenta as fontes ligadas de cima para baixo e para na primeira que encontrar. As fontes da internet recebem só título, artista e duração.", 13, Ui.MUTED));
        TextView count = ui.text("", 13, Ui.ACCENT_SOFT);
        body.addView(count);
        Runnable recount = () -> {
            boolean[] all = {cfg.lyricLocalSidecar, cfg.lyricLrclib, cfg.lyricNetease, cfg.lyricKugou, cfg.lyricQqMusic, cfg.lyricMigu, cfg.lyricOvh};
            int n = 0;
            for (boolean b : all) if (b) n++;
            count.setText(n == 0 ? "Nenhuma fonte ligada: as letras só aparecem se você importar manualmente." : n + " de 7 fontes ligadas");
        };
        body.addView(source(a, "1. Arquivo local", "Arquivo .lrc ou .txt ao lado da música. Nada sai do aparelho.", cfg.lyricLocalSidecar, on -> { cfg.lyricLocalSidecar = on; cfg.save(a); recount.run(); }));
        body.addView(source(a, "2. LRCLIB", "Fonte principal, aberta, com letras sincronizadas.", cfg.lyricLrclib, on -> { cfg.lyricLrclib = on; cfg.save(a); recount.run(); }));
        body.addView(source(a, "3. NetEase", "Alternativa com letras sincronizadas.", cfg.lyricNetease, on -> { cfg.lyricNetease = on; cfg.save(a); recount.run(); }));
        body.addView(source(a, "4. KuGou", "Alternativa com letras sincronizadas.", cfg.lyricKugou, on -> { cfg.lyricKugou = on; cfg.save(a); recount.run(); }));
        body.addView(source(a, "5. QQ Music", "Alternativa com letras sincronizadas.", cfg.lyricQqMusic, on -> { cfg.lyricQqMusic = on; cfg.save(a); recount.run(); }));
        body.addView(source(a, "6. Migu", "Alternativa com letras sincronizadas.", cfg.lyricMigu, on -> { cfg.lyricMigu = on; cfg.save(a); recount.run(); }));
        body.addView(source(a, "7. lyrics.ovh", "Última tentativa, só texto (sem sincronia).", cfg.lyricOvh, on -> { cfg.lyricOvh = on; cfg.save(a); recount.run(); }));
        recount.run();
        body.addView(ui.text("A mudança vale na próxima busca. Para buscar de novo a letra atual, use Atualizar letra na página da letra. Desde a 0.24.0 o LRCLIB confere artista (inclusive grafia japonesa, coreana e chinesa), título, versão e duração antes de aceitar a letra.", 12, Ui.MUTED));
        body.addView(ui.text("NetEase, KuGou, QQ Music, Migu e lyrics.ovh não têm API pública oficial de letras: continuam disponíveis como nas versões anteriores, ficam só na memória e podem ser desligadas aqui.", 12, 0xffffcf8a));
        translations(a, ui, body);
        ScrollView scroll = new ScrollView(a);
        scroll.addView(body);
        new AlertDialog.Builder(a).setTitle("Fontes das letras e das traduções").setView(scroll).setPositiveButton("Fechar", null).show();
    }

    /** 0.24.0: fontes de tradução. Chaves vão ao Keystore (Secrets "lyrics") e nunca voltam à tela. */
    private static void translations(Activity a, Ui ui, LinearLayout body) {
        ui.space(body, 16);
        body.addView(ui.title("Traduções para português", 18));
        body.addView(ui.text("Ordem automática: IA contextual (OpenAI, Anthropic, Gemini) → DeepL → Google Cloud → Google Tradutor (web). Fontes pagas só funcionam com a sua própria chave e são cobradas na sua conta do serviço.", 12, Ui.MUTED));
        LinearLayout list = ui.column();
        body.addView(list);
        Runnable[] fill = new Runnable[1];
        fill[0] = () -> {
            list.removeAllViews();
            org.json.JSONArray providers = LyricSettings.translationProviders(a);
            for (int i = 0; i < providers.length(); i++) {
                org.json.JSONObject p = providers.optJSONObject(i);
                String id = p.optString("id");
                if (!p.optBoolean("implemented") || "user_import".equals(id)) continue;
                LinearLayout card = ui.column();
                ui.pad(card, 12, 10);
                ui.rounded(card, Ui.CARD, 12);
                card.setTag("translation-provider-" + id);
                String state;
                switch (p.optString("activation")) {
                    case "enabled": state = "Ativa"; break;
                    case "not_configured": state = p.optBoolean("needsCredential") ? "Precisa de chave" : "Não configurada"; break;
                    case "degraded": state = "Pausada após falhas"; break;
                    case "pending_license": state = "Depende de licença"; break;
                    default: state = "Desligada";
                }
                card.addView(source(a, "   " + p.optString("label") + " · " + state, p.optString("note"), p.optBoolean("enabled"), on -> { LyricSettings.setEnabled(a, id, on); fill[0].run(); }));
                if (p.optBoolean("needsCredential")) {
                    LinearLayout row = ui.row();
                    android.widget.EditText key = new android.widget.EditText(a);
                    key.setTag("translation-key-" + id);
                    key.setSingleLine(true);
                    key.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD | android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
                    key.setHint(p.optBoolean("hasKey") ? "Chave guardada • digite outra para trocar" : "Cole a sua chave de API");
                    key.setTextColor(Ui.TEXT);
                    key.setHintTextColor(Ui.MUTED);
                    ui.weight(row, key);
                    row.addView(ui.action("Salvar", () -> {
                        String value = key.getText().toString().trim();
                        if (value.isEmpty()) return;
                        boolean ok = LyricSettings.setKey(a, id, value);
                        key.setText("");
                        android.widget.Toast.makeText(a, ok ? "Chave guardada no aparelho" : "Não foi possível guardar a chave", android.widget.Toast.LENGTH_SHORT).show();
                        fill[0].run();
                    }));
                    if (p.optBoolean("hasKey")) row.addView(ui.action("Remover", () -> { LyricSettings.clearKey(a, id); fill[0].run(); }));
                    card.addView(row);
                }
                if (p.optBoolean("needsModel")) {
                    android.widget.EditText model = new android.widget.EditText(a);
                    model.setTag("translation-model-" + id);
                    model.setSingleLine(true);
                    model.setText(p.optString("model"));
                    model.setHint("Modelo (nome exato no serviço)");
                    model.setTextColor(Ui.TEXT);
                    model.setHintTextColor(Ui.MUTED);
                    model.setOnFocusChangeListener((v, focus) -> { if (!focus) LyricSettings.setModel(a, id, model.getText().toString()); });
                    card.addView(model);
                }
                android.widget.LinearLayout.LayoutParams lp = new android.widget.LinearLayout.LayoutParams(-1, -2);
                lp.topMargin = ui.dp(8);
                list.addView(card, lp);
            }
        };
        fill[0].run();
        ui.space(body, 16);
        body.addView(ui.title("Fontes que dependem de contrato", 18));
        body.addView(ui.text("Registradas, mas desligadas até existir licença ou acordo com o serviço. O Tonal não copia letras desses sites.", 12, Ui.MUTED));
        org.json.JSONArray all = LyricSettings.registry(a);
        for (int i = 0; i < all.length(); i++) {
            org.json.JSONObject p = all.optJSONObject(i);
            if (!"lyrics".equals(p.optString("role")) || p.optBoolean("implemented")) continue;
            body.addView(ui.text("• " + p.optString("label") + (p.optString("note").isEmpty() ? "" : " — " + p.optString("note")), 12, Ui.TEXT));
        }
    }

    private static Switch source(Activity a, String name, String hint, boolean on, java.util.function.Consumer<Boolean> change) {
        Switch sw = new Switch(a);
        android.text.SpannableStringBuilder text = new android.text.SpannableStringBuilder(name);
        int start = text.length();
        text.append('\n').append(hint);
        text.setSpan(new android.text.style.RelativeSizeSpan(0.82f), start, text.length(), 0);
        text.setSpan(new android.text.style.ForegroundColorSpan(Ui.MUTED), start, text.length(), 0);
        sw.setText(text);
        sw.setTextColor(Ui.TEXT);
        sw.setTextSize(15);
        sw.setChecked(on);
        sw.setPadding(0, 12, 0, 12);
        sw.setTag("lyric-source-" + name.substring(3).toLowerCase(java.util.Locale.ROOT).replace(' ', '-'));
        sw.setOnCheckedChangeListener((v, checked) -> change.accept(checked));
        return sw;
    }

    private LyricSourcesDialog() {}
}
