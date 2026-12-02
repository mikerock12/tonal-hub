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
        body.addView(ui.text("A mudança vale na próxima busca. Para buscar de novo a letra atual, use Atualizar letra na página da letra.", 12, Ui.MUTED));
        ScrollView scroll = new ScrollView(a);
        scroll.addView(body);
        new AlertDialog.Builder(a).setTitle("Fontes das letras das músicas").setView(scroll).setPositiveButton("Fechar", null).show();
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
