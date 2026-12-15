package app.tonal.android;

import android.content.Context;
import android.content.SharedPreferences;

/** Versioned Living Graphics & alternative lyric provider settings (TH-FX-002 + Lyrics). */
final class LivingConfig {
    private static final String PREFS = "living_graphics_v1";
    int profile = LivingNative.PROFILE_AUTO;
    int imageQuality = 2; // 0 baixa, 1 média, 2 alta, 3 original
    float effectScale = 1.0f;
    int maxFps = 0; // 0 auto, 15, 30, 60
    boolean decorativePaused = false;
    boolean reduceMotion = false;
    boolean particlesEnabled = true;
    float particleDensity = 1.0f;
    boolean touchInteraction = true;
    boolean parallaxEnabled = true;
    boolean gyroEnabled = false;
    boolean musicReactiveLights = true;
    float lightIntensity = 0.85f;
    int lightPattern = 0;
    boolean santaEnabled = true;
    float santaScale = 0.28f;
    boolean santaReactive = true;
    boolean glowAndShadows = true;
    boolean trackTransitions = true;
    boolean batterySaverRespect = true;
    int visualOffsetMs = 0;
    boolean themeDecorations = true; // luzes, guirlanda, sangue e aros do tema animados
    float coverScale = 1.0f;         // 0.60..1.00 do espaço da capa na página da música

    // 5+ alternative lyric providers enabled by default after LRCLIB.
    boolean lyricLocalSidecar = true;
    boolean lyricLrclib = true;
    boolean lyricUnison = true;  // 0.25.0: Unison (Better Lyrics), motor compartilhado
    boolean lyricKaralyr = true; // 0.25.0: Karalyr, motor compartilhado
    boolean lyricNetease = true;
    boolean lyricKugou = true;
    boolean lyricQqMusic = true;
    boolean lyricMigu = true;
    boolean lyricOvh = true;

    static volatile LivingConfig current = new LivingConfig();
    private static final java.util.concurrent.CopyOnWriteArrayList<Runnable> LISTENERS = new java.util.concurrent.CopyOnWriteArrayList<>();
    private static final android.os.Handler MAIN = new android.os.Handler(android.os.Looper.getMainLooper());

    /** Telas abertas (página da música, letra em tela cheia) aplicam a mudança na hora. */
    static void listen(Runnable r) { if (r != null) LISTENERS.addIfAbsent(r); }
    static void unlisten(Runnable r) { LISTENERS.remove(r); }

    /** Decorações do tema (luzes, guirlanda, sangue, aros) podem se mexer agora. */
    boolean decorationsAnimated() {
        return themeDecorations && !decorativePaused && !reduceMotion && profile != LivingNative.PROFILE_STATIC;
    }
    boolean animationsOn() { return !decorativePaused && !reduceMotion; }

    static LivingConfig load(Context ctx) {
        LivingConfig c = new LivingConfig();
        if (ctx == null) return c;
        SharedPreferences p = ctx.getApplicationContext().getSharedPreferences(PREFS, 0);
        c.profile = Math.max(0, Math.min(5, p.getInt("profile", LivingNative.PROFILE_AUTO)));
        c.imageQuality = Math.max(0, Math.min(3, p.getInt("imageQuality", 2)));
        c.effectScale = Math.max(0.5f, Math.min(1.0f, p.getFloat("effectScale", 1.0f)));
        c.maxFps = p.getInt("maxFps", 0);
        c.decorativePaused = p.getBoolean("decorativePaused", false);
        c.reduceMotion = p.getBoolean("reduceMotion", false);
        c.particlesEnabled = p.getBoolean("particlesEnabled", true);
        c.particleDensity = Math.max(0f, Math.min(1f, p.getFloat("particleDensity", 1.0f)));
        c.touchInteraction = p.getBoolean("touchInteraction", true);
        c.parallaxEnabled = p.getBoolean("parallaxEnabled", true);
        c.gyroEnabled = p.getBoolean("gyroEnabled", false);
        c.musicReactiveLights = p.getBoolean("musicReactiveLights", true);
        c.lightIntensity = Math.max(0f, Math.min(1f, p.getFloat("lightIntensity", 0.85f)));
        c.lightPattern = Math.max(0, Math.min(4, p.getInt("lightPattern", 0)));
        c.santaEnabled = p.getBoolean("santaEnabled", true);
        c.santaScale = Math.max(0.20f, Math.min(0.46f, p.getFloat("santaScale", 0.28f)));
        c.santaReactive = p.getBoolean("santaReactive", true);
        c.glowAndShadows = p.getBoolean("glowAndShadows", true);
        c.trackTransitions = p.getBoolean("trackTransitions", true);
        c.batterySaverRespect = p.getBoolean("batterySaverRespect", true);
        c.visualOffsetMs = Math.max(-500, Math.min(500, p.getInt("visualOffsetMs", 0)));
        c.lyricLocalSidecar = p.getBoolean("lyricLocalSidecar", true);
        c.lyricLrclib = p.getBoolean("lyricLrclib", true);
        c.lyricUnison = p.getBoolean("lyricUnison", true);
        c.lyricKaralyr = p.getBoolean("lyricKaralyr", true);
        c.lyricNetease = p.getBoolean("lyricNetease", true);
        c.lyricKugou = p.getBoolean("lyricKugou", true);
        c.lyricQqMusic = p.getBoolean("lyricQqMusic", true);
        c.lyricMigu = p.getBoolean("lyricMigu", true);
        c.lyricOvh = p.getBoolean("lyricOvh", true);
        c.themeDecorations = p.getBoolean("themeDecorations", true);
        c.coverScale = Math.max(0.60f, Math.min(1.0f, p.getFloat("coverScale", 1.0f)));
        // O menu simplificado não mostra "Reduzir movimento" nem "Alta": o efeito é mantido
        // com as opções equivalentes, que o usuário consegue desfazer no menu novo.
        if (c.reduceMotion) { c.reduceMotion = false; c.decorativePaused = true; }
        if (c.profile == LivingNative.PROFILE_HIGH) c.profile = LivingNative.PROFILE_ULTRA;
        current = c;
        return c;
    }

    void save(Context ctx) {
        current = this;
        if (ctx == null) return;
        ctx.getApplicationContext().getSharedPreferences(PREFS, 0).edit()
            .putInt("schemaVersion", 1)
            .putInt("profile", profile)
            .putInt("imageQuality", imageQuality)
            .putFloat("effectScale", effectScale)
            .putInt("maxFps", maxFps)
            .putBoolean("decorativePaused", decorativePaused)
            .putBoolean("reduceMotion", reduceMotion)
            .putBoolean("particlesEnabled", particlesEnabled)
            .putFloat("particleDensity", particleDensity)
            .putBoolean("touchInteraction", touchInteraction)
            .putBoolean("parallaxEnabled", parallaxEnabled)
            .putBoolean("gyroEnabled", gyroEnabled)
            .putBoolean("musicReactiveLights", musicReactiveLights)
            .putFloat("lightIntensity", lightIntensity)
            .putInt("lightPattern", lightPattern)
            .putBoolean("santaEnabled", santaEnabled)
            .putFloat("santaScale", santaScale)
            .putBoolean("santaReactive", santaReactive)
            .putBoolean("glowAndShadows", glowAndShadows)
            .putBoolean("trackTransitions", trackTransitions)
            .putBoolean("batterySaverRespect", batterySaverRespect)
            .putInt("visualOffsetMs", visualOffsetMs)
            .putBoolean("lyricLocalSidecar", lyricLocalSidecar)
            .putBoolean("lyricLrclib", lyricLrclib)
            .putBoolean("lyricUnison", lyricUnison)
            .putBoolean("lyricKaralyr", lyricKaralyr)
            .putBoolean("lyricNetease", lyricNetease)
            .putBoolean("lyricKugou", lyricKugou)
            .putBoolean("lyricQqMusic", lyricQqMusic)
            .putBoolean("lyricMigu", lyricMigu)
            .putBoolean("lyricOvh", lyricOvh)
            .putBoolean("themeDecorations", themeDecorations)
            .putFloat("coverScale", coverScale)
            .apply();
        notifyChanged();
    }

    static void notifyChanged() {
        Runnable post = () -> { for (Runnable r : LISTENERS) { try { r.run(); } catch (RuntimeException ignored) {} } };
        if (android.os.Looper.myLooper() == android.os.Looper.getMainLooper()) post.run(); else MAIN.post(post);
    }

    static LivingConfig defaults() { return new LivingConfig(); }

    void applyToNative(long handle) {
        if (!LivingNative.READY || handle == 0) return;
        LivingNative.configure(handle, profile, imageQuality, effectScale, maxFps, decorativePaused,
            reduceMotion, particlesEnabled, particleDensity, touchInteraction, parallaxEnabled,
            gyroEnabled, musicReactiveLights, lightIntensity, lightPattern, santaEnabled,
            santaScale, santaReactive, glowAndShadows, trackTransitions, batterySaverRespect,
            visualOffsetMs, themeDecorations);
    }
}
