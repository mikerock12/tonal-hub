package app.tonal.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

/**
 * Configurações gráficas (menu principal). Poucas opções, todas com efeito na hora nas
 * telas abertas: qualidade, o que se mexe ou fica parado e o tamanho da capa e do Papai Noel.
 */
final class GraphicsSettingsDialog {
    private static final int[] PROFILES = {LivingNative.PROFILE_AUTO, LivingNative.PROFILE_ULTRA,
        LivingNative.PROFILE_BALANCED, LivingNative.PROFILE_ECO, LivingNative.PROFILE_STATIC};
    private static final String[] LABELS = {"Automática", "Máxima", "Equilibrada", "Econômica", "Parada"};
    private static final String[] HINTS = {
        "Ajusta sozinha conforme o aparelho aguenta, sem atrapalhar o áudio.",
        "Mais partículas, brilho e movimento mais fluido. Gasta mais bateria.",
        "Quantidade média de partículas, com brilho.",
        "Poucas partículas e sem brilho. Bom para economizar bateria.",
        "Só a arte de fundo, sem nada se mexendo."};

    static void show(Activity a) {
        Ui ui = new Ui(a);
        LivingConfig cfg = LivingConfig.load(a);
        LinearLayout body = ui.column();
        ui.pad(body, 18, 8);

        LinearLayout dependent = ui.column();
        Switch master = toggle(a, "Animações ligadas", "Desligadas, capa, letras e controles continuam normais.", cfg.animationsOn());
        master.setTag("graphics-master");
        master.setTextSize(17);
        body.addView(master);
        Runnable refreshEnabled = () -> setEnabled(dependent, cfg.animationsOn());
        master.setOnCheckedChangeListener((v, on) -> {
            cfg.reduceMotion = false;
            cfg.decorativePaused = !on;
            cfg.save(a);
            refreshEnabled.run();
        });

        body.addView(section(ui, "Festas"));
        body.addView(ui.action("teste da virada", () -> ViradaView.test(a,false)));
        ui.space(body,6);
        body.addView(ui.action("teste do Natal", () -> ViradaView.test(a,true)));
        body.addView(ui.text("Prévia de 25 segundos em qualquer tema. Para ouvir os efeitos, toque uma música neste aparelho.",12,Ui.MUTED));
        dependent.addView(section(ui, "Qualidade"));
        // Duas linhas, para as cinco opções ficarem sempre visíveis em telas estreitas.
        LinearLayout chipRows = ui.column();
        LinearLayout[] rows = {new LinearLayout(a), new LinearLayout(a)};
        for (LinearLayout row : rows) {
            row.setOrientation(LinearLayout.HORIZONTAL);
            LinearLayout.LayoutParams rp = new LinearLayout.LayoutParams(-1, -2);
            rp.setMargins(0, 0, 0, ui.dp(6));
            chipRows.addView(row, rp);
        }
        TextView hint = ui.text("", 12, Ui.MUTED);
        TextView[] chipViews = new TextView[PROFILES.length];
        Runnable paintChips = () -> {
            int selected = indexOf(cfg.profile);
            for (int i = 0; i < chipViews.length; i++) {
                boolean on = i == selected;
                ui.rounded(chipViews[i], on ? Ui.BLUE : Ui.CARD, 18);
                chipViews[i].setTextColor(on ? 0xff07131d : Ui.TEXT);
            }
            hint.setText(HINTS[selected]);
        };
        for (int i = 0; i < PROFILES.length; i++) {
            final int index = i;
            TextView chip = ui.text(LABELS[i], 14, Ui.TEXT);
            chip.setTag("profile-" + LivingNative.PROFILE_IDS[PROFILES[i]]);
            chip.setGravity(Gravity.CENTER);
            chip.setPadding(ui.dp(6), ui.dp(9), ui.dp(6), ui.dp(9));
            chip.setMaxLines(1);
            chip.setOnClickListener(v -> { cfg.profile = PROFILES[index]; cfg.save(a); paintChips.run(); });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, -2, 1);
            lp.setMargins(0, 0, ui.dp(6), 0);
            rows[i < 3 ? 0 : 1].addView(chip, lp);
            chipViews[i] = chip;
        }
        paintChips.run();
        // Segunda linha com só duas opções: um espaço vazio mantém a mesma largura dos chips.
        rows[1].addView(new View(a), new LinearLayout.LayoutParams(0, 1, 1));
        dependent.addView(chipRows);
        dependent.addView(hint);

        dependent.addView(section(ui, "O que se mexe"));
        LinearLayout density = sizeRow(ui, a, "Quantidade de partículas", 10, 100, Math.round(cfg.particleDensity * 100), true,
            v -> { cfg.particleDensity = v / 100f; cfg.save(a); });
        Switch particles = toggle(a, "Partículas do cenário", "Neve, faíscas, brasas e bolhas conforme o tema e o fundo da letra.", cfg.particlesEnabled);
        particles.setOnCheckedChangeListener((v, on) -> { cfg.particlesEnabled = on; cfg.save(a); setEnabled(density, on); });
        dependent.addView(particles);
        dependent.addView(density);
        setEnabled(density, cfg.particlesEnabled);
        Switch decorations = toggle(a, "Decorações do tema", "Luzes e guirlanda do Natal, sangue e brasas do Halloween, aros do botão tocar.", cfg.themeDecorations);
        decorations.setOnCheckedChangeListener((v, on) -> { cfg.themeDecorations = on; cfg.save(a); });
        dependent.addView(decorations);
        LinearLayout santaSize = sizeRow(ui, a, "Tamanho do Papai Noel", 20, 46, Math.round(cfg.santaScale * 100), true,
            v -> { cfg.santaScale = v / 100f; cfg.save(a); });
        Switch santa = toggle(a, "Papai Noel na capa (tema Natal)", "Dança com a música. Toque nele para tocar o sino.", cfg.santaEnabled);
        santa.setOnCheckedChangeListener((v, on) -> { cfg.santaEnabled = on; cfg.save(a); setEnabled(santaSize, on); });
        dependent.addView(santa);
        Switch reactive = toggle(a, "Reagir à música", "A batida acelera e acende as partículas, as luzes e a dança do Papai Noel.", cfg.musicReactiveLights);
        reactive.setOnCheckedChangeListener((v, on) -> { cfg.musicReactiveLights = on; cfg.santaReactive = on; cfg.save(a); });
        dependent.addView(reactive);
        Switch touch = toggle(a, "Reagir ao toque", "Deslizar o dedo sobre o cenário empurra as partículas como vento.", cfg.touchInteraction);
        touch.setOnCheckedChangeListener((v, on) -> { cfg.touchInteraction = on; cfg.save(a); });
        dependent.addView(touch);

        dependent.addView(section(ui, "Tamanhos"));
        // A capa remonta a página: aplica ao soltar o controle, não a cada passo.
        dependent.addView(sizeRow(ui, a, "Capa da música", 60, 100, Math.round(cfg.coverScale * 100), false,
            v -> { cfg.coverScale = v / 100f; cfg.save(a); }));
        dependent.addView(santaSize);
        setEnabled(santaSize, cfg.santaEnabled);
        dependent.addView(ui.text("As mudanças valem na hora. O áudio tem prioridade: se a reprodução engasgar, as animações diminuem sozinhas.", 12, Ui.MUTED));
        body.addView(dependent);
        refreshEnabled.run();

        ScrollView scroll = new ScrollView(a);
        scroll.addView(body);
        new AlertDialog.Builder(a)
            .setTitle("Configurações gráficas")
            .setView(scroll)
            .setNeutralButton("Restaurar padrão", (d, w) -> { LivingConfig def = LivingConfig.defaults(); copyVisual(def, cfg); cfg.save(a); })
            .setPositiveButton("Fechar", null)
            .show();
    }

    private static void copyVisual(LivingConfig from, LivingConfig to) {
        to.profile = from.profile; to.decorativePaused = from.decorativePaused; to.reduceMotion = from.reduceMotion;
        to.particlesEnabled = from.particlesEnabled; to.particleDensity = from.particleDensity;
        to.touchInteraction = from.touchInteraction; to.musicReactiveLights = from.musicReactiveLights;
        to.santaReactive = from.santaReactive; to.santaEnabled = from.santaEnabled; to.santaScale = from.santaScale;
        to.themeDecorations = from.themeDecorations; to.coverScale = from.coverScale;
    }

    private static int indexOf(int profile) {
        if (profile == LivingNative.PROFILE_HIGH) profile = LivingNative.PROFILE_ULTRA;
        for (int i = 0; i < PROFILES.length; i++) if (PROFILES[i] == profile) return i;
        return 0;
    }

    private static TextView section(Ui ui, String title) {
        TextView t = ui.title(title, 16);
        t.setPadding(0, ui.dp(14), 0, ui.dp(4));
        return t;
    }

    private static void setEnabled(View v, boolean on) {
        v.setEnabled(on);
        v.setAlpha(on ? 1f : 0.45f);
        if (v instanceof ViewGroup) {
            ViewGroup g = (ViewGroup) v;
            for (int i = 0; i < g.getChildCount(); i++) {
                View c = g.getChildAt(i);
                c.setEnabled(on);
                if (c instanceof ViewGroup) setEnabled(c, on);
            }
        }
    }

    private static Switch toggle(Activity a, String label, String hint, boolean initial) {
        Switch sw = new Switch(a);
        android.text.SpannableStringBuilder text = new android.text.SpannableStringBuilder(label);
        if (hint != null && !hint.isEmpty()) {
            int start = text.length();
            text.append('\n').append(hint);
            text.setSpan(new android.text.style.RelativeSizeSpan(0.82f), start, text.length(), 0);
            text.setSpan(new android.text.style.ForegroundColorSpan(Ui.MUTED), start, text.length(), 0);
        }
        sw.setText(text);
        sw.setTextColor(Ui.TEXT);
        sw.setTextSize(15);
        sw.setChecked(initial);
        sw.setPadding(0, 14, 0, 14);
        return sw;
    }

    private static LinearLayout sizeRow(Ui ui, Activity a, String label, int min, int max, int value, boolean live,
                                        java.util.function.IntConsumer apply) {
        LinearLayout box = ui.column();
        TextView title = ui.text(label + ": " + value + "%", 14, Ui.TEXT);
        box.addView(title);
        // Controle simples (sem o visual de guirlanda/sangue do tema), adequado a um menu.
        SeekBar bar = new SeekBar(a);
        bar.setProgressTintList(android.content.res.ColorStateList.valueOf(Ui.BLUE));
        bar.setThumbTintList(android.content.res.ColorStateList.valueOf(Ui.BLUE));
        bar.setPadding(ui.dp(4), ui.dp(10), ui.dp(4), ui.dp(10));
        bar.setMax(max - min);
        bar.setProgress(Math.max(0, Math.min(max - min, value - min)));
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar b, int p, boolean user) {
                title.setText(label + ": " + (p + min) + "%");
                if (user && live) apply.accept(p + min);
            }
            public void onStartTrackingTouch(SeekBar b) {}
            public void onStopTrackingTouch(SeekBar b) { apply.accept(b.getProgress() + min); }
        });
        box.addView(bar);
        return box;
    }

    private GraphicsSettingsDialog() {}
}
