package app.tonal.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.view.Gravity;
import android.widget.*;
import org.json.*;
import java.util.ArrayList;

/**
 * Três modos da letra no Android (0.24.0), iguais ao Windows (qml/companion/LyricView.js): Original,
 * Original + tradução e Só tradução. O alinhamento por bloco vem pronto do núcleo C++; aqui só se
 * escolhe o que mostrar em cada linha. Trocar o modo não toca no motor de áudio nem refaz a busca.
 */
final class LyricView {
    static final String[] MODES = {LyricSettings.ORIGINAL, LyricSettings.BILINGUAL, LyricSettings.TRANSLATION_ONLY};
    static final String[] LABELS = {"Original", "Original + tradução", "Só tradução"};
    static final String[] TAGS = {"lyrics-mode-original", "lyrics-mode-bilingual", "lyrics-mode-translation"};

    static String mode(Activity a, MusicStore store) { return LyricSettings.viewMode(a, store.data.length() > 0); }
    static boolean wantsTranslation(String mode) { return !LyricSettings.ORIGINAL.equals(mode); }

    static boolean translated(JSONObject info) {
        String s = info == null ? "" : info.optString("status");
        return "ready".equals(s) || "partial".equals(s);
    }
    static boolean rowVisible(JSONObject row, String mode, JSONObject info) {
        return !(LyricSettings.TRANSLATION_ONLY.equals(mode) && translated(info) && row != null && row.optBoolean("continuation"));
    }
    static String mainText(JSONObject row, String mode, JSONObject info) {
        if (row == null) return "";
        String only = row.optString("only");
        if (LyricSettings.TRANSLATION_ONLY.equals(mode) && translated(info) && !only.isEmpty()) return only;
        return row.optString("text");
    }
    /** Só tradução sem tradução para a linha: mostra o original esmaecido, nunca texto inventado. */
    static boolean originalFallback(JSONObject row, String mode, JSONObject info) {
        return LyricSettings.TRANSLATION_ONLY.equals(mode) && row != null && !row.optString("text").isEmpty() && (!translated(info) || row.optString("only").isEmpty());
    }
    static String secondText(JSONObject row, String mode, JSONObject info) {
        if (!LyricSettings.BILINGUAL.equals(mode) || row == null) return "";
        String t = row.optString("translation");
        if (!t.isEmpty()) return t;
        if (row.optBoolean("gap") && translated(info)) return "— sem tradução —";
        return "";
    }
    static int activeIndex(JSONArray rows, int current, String mode, JSONObject info) {
        if (LyricSettings.TRANSLATION_ONLY.equals(mode) && translated(info) && rows != null && current >= 0 && current < rows.length()) {
            JSONObject row = rows.optJSONObject(current);
            if (row != null && row.has("block")) return row.optInt("block", current);
        }
        return current;
    }

    /**
     * Seletor segmentado + escolha da fonte de tradução. onChanged é chamado depois de salvar o modo
     * (a tela só repinta; a tradução é pedida pelo painel quando o novo modo precisa dela).
     */
    static LinearLayout selector(Activity a, Ui ui, MusicStore store, MusicLyrics lyrics, Runnable onChanged) {
        LinearLayout box = ui.column();
        HorizontalScrollView strip = new HorizontalScrollView(a);
        strip.setHorizontalScrollBarEnabled(false);
        LinearLayout row = ui.row();
        row.setGravity(Gravity.CENTER_VERTICAL);
        TextView[] buttons = new TextView[MODES.length];
        Button source = new Button(a);
        source.setTag("lyrics-translation-source");
        source.setAllCaps(false);
        source.setTextSize(13);
        Runnable paint = () -> {
            String current = mode(a, store);
            for (int i = 0; i < MODES.length; i++) {
                boolean on = MODES[i].equals(current);
                ui.rounded(buttons[i], on ? Ui.BLUE : 0x22ffffff, 16);
                buttons[i].setTextColor(on ? 0xff06121c : Ui.TEXT);
                buttons[i].setSelected(on);
                buttons[i].setContentDescription(LABELS[i] + (on ? ", selecionado" : ""));
            }
            String manual = LyricSettings.manualProvider(a);
            source.setText(manual.isEmpty() ? "Tradução automática" : "Tradução: " + labelOf(a, manual));
            source.setVisibility(wantsTranslation(current) ? android.view.View.VISIBLE : android.view.View.GONE);
        };
        for (int i = 0; i < MODES.length; i++) {
            final String m = MODES[i];
            TextView b = ui.text(LABELS[i], 14, Ui.TEXT);
            b.setTag(TAGS[i]);
            b.setGravity(Gravity.CENTER);
            ui.pad(b, 14, 8);
            ui.clickable(b, () -> { LyricSettings.setViewMode(a, m); paint.run(); if (onChanged != null) onChanged.run(); });
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(-2, ui.dp(40));
            p.rightMargin = ui.dp(6);
            row.addView(b, p);
            buttons[i] = b;
        }
        source.setOnClickListener(v -> {
            ArrayList<String> ids = new ArrayList<>(), names = new ArrayList<>();
            ids.add(""); names.add("Automática (MyMemory → Google)");
            JSONArray providers = LyricSettings.translationProviders(a);
            for (int i = 0; i < providers.length(); i++) {
                JSONObject p = providers.optJSONObject(i);
                if (p.optBoolean("implemented") && !"user_import".equals(p.optString("id")) && "enabled".equals(p.optString("activation"))) {
                    ids.add(p.optString("id")); names.add(p.optString("label"));
                }
            }
            new AlertDialog.Builder(a).setTitle("Fonte da tradução").setItems(names.toArray(new String[0]), (d, n) -> {
                LyricSettings.setManualProvider(a, ids.get(n));
                lyrics.translateWith(ids.get(n));
                paint.run();
                if (onChanged != null) onChanged.run();
            }).show();
        });
        row.addView(source, new LinearLayout.LayoutParams(-2, ui.dp(44)));
        strip.addView(row);
        box.addView(strip);
        paint.run();
        return box;
    }

    static String labelOf(Activity a, String id) {
        JSONArray providers = LyricSettings.translationProviders(a);
        for (int i = 0; i < providers.length(); i++) if (id.equals(providers.optJSONObject(i).optString("id"))) return providers.optJSONObject(i).optString("label");
        return id;
    }

    private LyricView() {}
}
