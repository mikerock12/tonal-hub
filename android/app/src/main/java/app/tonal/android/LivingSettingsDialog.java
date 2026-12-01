package app.tonal.android;

import android.app.*;
import android.widget.*;

/**
 * TH-FX-002 + Alternative Lyric Providers configuration dialog on Android.
 * Exposes all 6 quality profiles, independent Living Graphics toggles,
 * decorative animation pause, requested vs effective profile status, Bluetooth
 * visual offset (-500..+500 ms), and individual toggles for all 5+ lyric sources.
 */
final class LivingSettingsDialog {
    static void show(Activity a, LivingSceneView scene, Runnable onChanged) {
        Ui ui = new Ui(a);
        LivingConfig cfg = LivingConfig.load(a);
        LinearLayout body = ui.column();
        ui.pad(body, 18, 12);

        body.addView(ui.title("Living Sound 3D • Qualidade gráfica", 18));
        String effName = scene != null
            ? LivingNative.PROFILE_NAMES[Math.max(0, Math.min(5, scene.effectiveProfile()))]
            : LivingNative.PROFILE_NAMES[cfg.profile];
        TextView status = ui.text("Solicitado: " + LivingNative.PROFILE_NAMES[cfg.profile]
            + " • Efetivo: " + effName
            + (scene != null && !scene.degradeReason().isEmpty() ? "\nMotivo: " + scene.degradeReason() : ""), 12, Ui.ACCENT_SOFT);
        body.addView(status);

        RadioGroup profiles = new RadioGroup(a);
        for (int i = 0; i < LivingNative.PROFILE_NAMES.length; i++) {
            RadioButton rb = new RadioButton(a);
            rb.setId(3000 + i);
            rb.setText(LivingNative.PROFILE_NAMES[i]);
            rb.setTextColor(Ui.TEXT);
            profiles.addView(rb);
            if (i == cfg.profile) profiles.check(rb.getId());
        }
        profiles.setOnCheckedChangeListener((g, id) -> {
            int idx = id - 3000;
            if (idx >= 0 && idx < LivingNative.PROFILE_NAMES.length) {
                cfg.profile = idx;
                cfg.save(a);
                if (scene != null) scene.refreshSettings();
            }
        });
        body.addView(profiles);

        TextView retryBtn = ui.action("Testar perfil solicitado novamente", () -> {
            cfg.decorativePaused = false;
            cfg.save(a);
            if (scene != null) scene.refreshSettings();
            status.setText("Solicitado: " + LivingNative.PROFILE_NAMES[cfg.profile] + " • Reavaliando…");
        });
        body.addView(retryBtn);

        body.addView(toggle(a, "Pausar animações decorativas (mantém capa, barra e letras)", cfg.decorativePaused, v -> { cfg.decorativePaused = v; cfg.save(a); if (scene != null) scene.refreshSettings(); }));
        body.addView(toggle(a, "Reduzir movimento", cfg.reduceMotion, v -> { cfg.reduceMotion = v; cfg.save(a); if (scene != null) scene.refreshSettings(); }));
        body.addView(toggle(a, "Partículas 3D (neve, faíscas, brasas, bolhas em todos os temas)", cfg.particlesEnabled, v -> { cfg.particlesEnabled = v; cfg.save(a); if (scene != null) scene.refreshSettings(); }));
        body.addView(toggle(a, "Interação por toque / vento nas partículas", cfg.touchInteraction, v -> { cfg.touchInteraction = v; cfg.save(a); if (scene != null) scene.refreshSettings(); }));
        body.addView(toggle(a, "Parallax e profundidade por camadas", cfg.parallaxEnabled, v -> { cfg.parallaxEnabled = v; cfg.save(a); if (scene != null) scene.refreshSettings(); }));
        body.addView(toggle(a, "Luzes reativas à música (com fallback ambiente)", cfg.musicReactiveLights, v -> { cfg.musicReactiveLights = v; cfg.save(a); if (scene != null) scene.refreshSettings(); }));
        body.addView(toggle(a, "Papai Noel no tema Natal (escala ajustável + reação musical)", cfg.santaEnabled, v -> { cfg.santaEnabled = v; cfg.save(a); if (scene != null) scene.refreshSettings(); }));
        body.addView(toggle(a, "Sombras suaves, vidro óptico e brilho", cfg.glowAndShadows, v -> { cfg.glowAndShadows = v; cfg.save(a); if (scene != null) scene.refreshSettings(); }));
        body.addView(toggle(a, "Respeitar economia de bateria automaticamente", cfg.batterySaverRespect, v -> { cfg.batterySaverRespect = v; cfg.save(a); if (scene != null) scene.refreshSettings(); }));

        TextView densityLbl = ui.text("Densidade de partículas: " + Math.round(cfg.particleDensity * 100) + "%", 13, Ui.TEXT);
        body.addView(densityLbl);
        SeekBar densityBar = new SeekBar(a); ui.seek(densityBar); densityBar.setMax(100); densityBar.setProgress(Math.round(cfg.particleDensity * 100));
        densityBar.setOnSeekBarChangeListener(onSeek(p -> { cfg.particleDensity = p / 100f; densityLbl.setText("Densidade de partículas: " + p + "%"); cfg.save(a); if (scene != null) scene.refreshSettings(); }));
        body.addView(densityBar);

        TextView santaLbl = ui.text("Tamanho do Papai Noel na capa: " + Math.round(cfg.santaScale * 100) + "%", 13, Ui.TEXT);
        body.addView(santaLbl);
        SeekBar santaBar = new SeekBar(a); ui.seek(santaBar); santaBar.setMax(26); santaBar.setProgress(Math.round((cfg.santaScale - 0.20f) * 100));
        santaBar.setOnSeekBarChangeListener(onSeek(p -> { cfg.santaScale = 0.20f + p / 100f; santaLbl.setText("Tamanho do Papai Noel na capa: " + Math.round(cfg.santaScale * 100) + "%"); cfg.save(a); }));
        body.addView(santaBar);

        TextView offsetLbl = ui.text("Ajuste visual de batida (Bluetooth): " + (cfg.visualOffsetMs >= 0 ? "+" : "") + cfg.visualOffsetMs + " ms", 13, Ui.TEXT);
        body.addView(offsetLbl);
        SeekBar offsetBar = new SeekBar(a); ui.seek(offsetBar); offsetBar.setMax(1000); offsetBar.setProgress(cfg.visualOffsetMs + 500);
        offsetBar.setOnSeekBarChangeListener(onSeek(p -> { cfg.visualOffsetMs = p - 500; offsetLbl.setText("Ajuste visual de batida (Bluetooth): " + (cfg.visualOffsetMs >= 0 ? "+" : "") + cfg.visualOffsetMs + " ms"); cfg.save(a); if (scene != null) scene.refreshSettings(); }));
        body.addView(offsetBar);

        body.addView(ui.title("Fontes de letras das músicas", 18));
        body.addView(ui.text("Privacidade: quando o LRCLIB não encontra a letra, as fontes alternativas ativadas recebem apenas título, artista e duração via HTTPS. Você pode desligar qualquer fonte.", 12, Ui.MUTED));
        body.addView(toggle(a, "Arquivo local (.lrc / .txt ao lado da música)", cfg.lyricLocalSidecar, v -> { cfg.lyricLocalSidecar = v; cfg.save(a); }));
        body.addView(toggle(a, "LRCLIB (fonte principal)", cfg.lyricLrclib, v -> { cfg.lyricLrclib = v; cfg.save(a); }));
        body.addView(toggle(a, "NetEase (alternativa 1 • sincronizada)", cfg.lyricNetease, v -> { cfg.lyricNetease = v; cfg.save(a); }));
        body.addView(toggle(a, "KuGou (alternativa 2 • sincronizada)", cfg.lyricKugou, v -> { cfg.lyricKugou = v; cfg.save(a); }));
        body.addView(toggle(a, "QQ Music (alternativa 3 • sincronizada)", cfg.lyricQqMusic, v -> { cfg.lyricQqMusic = v; cfg.save(a); }));
        body.addView(toggle(a, "Migu (alternativa 4 • sincronizada)", cfg.lyricMigu, v -> { cfg.lyricMigu = v; cfg.save(a); }));
        body.addView(toggle(a, "lyrics.ovh (alternativa 5 • texto simples)", cfg.lyricOvh, v -> { cfg.lyricOvh = v; cfg.save(a); }));

        ScrollView scroll = new ScrollView(a);
        scroll.addView(body);
        new AlertDialog.Builder(a)
            .setTitle("Living 3D & Fontes de letras")
            .setView(scroll)
            .setPositiveButton("Concluir", null)
            .setOnDismissListener(d -> { if (onChanged != null) onChanged.run(); })
            .show();
    }

    private static Switch toggle(Activity a, String label, boolean initial, java.util.function.Consumer<Boolean> cb) {
        Switch sw = new Switch(a);
        sw.setText(label);
        sw.setTextColor(Ui.TEXT);
        sw.setChecked(initial);
        sw.setPadding(0, 10, 0, 10);
        sw.setOnCheckedChangeListener((v, checked) -> cb.accept(checked));
        return sw;
    }

    private static SeekBar.OnSeekBarChangeListener onSeek(java.util.function.IntConsumer cb) {
        return new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar b, int p, boolean user) { if (user) cb.accept(p); }
            public void onStartTrackingTouch(SeekBar b) {}
            public void onStopTrackingTouch(SeekBar b) {}
        };
    }

    private LivingSettingsDialog() {}
}
