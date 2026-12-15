package app.tonal.android;

import android.app.ActivityManager;
import android.content.Context;
import android.graphics.*;
import android.os.*;
import android.view.*;
import java.io.InputStream;
import java.util.*;

/**
 * TH-FX-001 / TH-FX-002 / TH-FX-003: Hardware-accelerated Living Sound 3D canvas
 * shared across all 8 themes and all animated lyric scenarios.
 * Strictly visual & non-clickable: receives passive touch samples via observeTouch()
 * and never intercepts seek, clicks, swipe, or scroll events.
 */
final class LivingSceneView extends View {
    private static final HashMap<String, Bitmap> BITMAP_CACHE = new HashMap<>();
    private static final Object CACHE_LOCK = new Object();

    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final Paint solidPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF dstRect = new RectF();
    private final Rect visibleArea = new Rect();
    private final Matrix drawMatrix = new Matrix();
    private final float[] particleBuf = new float[300 * 8];
    private final float[] stateBuf = new float[22];
    private int[] palette = {0xFF63D9D0, 0xFF4AA0CF, 0xFFE6F4FF, 0xFF0D80BF};

    private long nativeHandle;
    private String themeId = "tonal";
    private String lyricMode = "";
    private boolean playing;
    private boolean attached;
    private long lastFrameMonoMs;
    private long lastSystemCheckMs;
    private long lastTouchMonoMs;
    private int activeCount;
    private Bitmap backdrop;
    private Bitmap snowFar, snowMid, snowNear, bokeh, spark, bubble;
    private boolean spritesRequested;
    // Camada da frente (sobre a capa): desenha só o plano 2 da cena de origem, sem
    // simulação própria. A origem passa a desenhar só fundo e meio.
    private LivingSceneView source;
    private java.lang.ref.WeakReference<LivingSceneView> mirror;
    private int planeMask = 7;
    private boolean retryPosted;
    private final boolean simulate;
    private boolean loggedStart, loggedWait;
    private final Bitmap[] glow = new Bitmap[4];
    private int glowKey;
    private final Runnable retry = () -> { retryPosted = false; scheduleIfNeeded(); };
    private final Runnable configListener = this::refreshSettings;

    private final Choreographer.FrameCallback frameCallback = new Choreographer.FrameCallback() {
        @Override public void doFrame(long frameTimeNanos) {
            frameScheduled = false;
            if (!attached) return;
            tickAndDraw(frameTimeNanos);
        }
    };
    private boolean frameScheduled;

    /** Partículas do plano da frente de {@code source}, para ficar por cima da capa. */
    static LivingSceneView frontOf(Context context, LivingSceneView source) {
        LivingSceneView front = new LivingSceneView(context, false);
        front.source = source;
        front.planeMask = 4;
        source.planeMask = 3;
        source.mirror = new java.lang.ref.WeakReference<>(front);
        return front;
    }

    LivingSceneView(Context context) { this(context, true); }

    private LivingSceneView(Context context, boolean simulate) {
        super(context);
        this.simulate = simulate;
        setClickable(false);
        setFocusable(false);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        ensureNative();
        loadSpritesAsync();
    }

    void configure(String theme, String lyricsScenario, boolean isPlaying) {
        String t = theme == null || theme.isEmpty() ? "tonal" : theme;
        String m = lyricsScenario == null ? "" : lyricsScenario;
        boolean changed = !t.equals(themeId) || !m.equals(lyricMode);
        themeId = t;
        lyricMode = m;
        playing = isPlaying;
        updatePalette();
        if (nativeHandle != 0 && LivingNative.READY) {
            LivingConfig.current.applyToNative(nativeHandle);
            if (!lyricMode.isEmpty()) LivingNative.setLyricMode(nativeHandle, lyricMode, themeId);
            else LivingNative.setTheme(nativeHandle, themeId);
            LivingNative.transportEvent(nativeHandle, LivingNative.EV_PLAYBACK_STATE, 1, 0,
                playing, false, !playing, 0f, SystemClock.elapsedRealtime());
        }
        if (changed) loadBackdropAsync();
        scheduleIfNeeded();
    }

    /** Cria (ou recria, depois de desanexada pelo carrossel de páginas) a cena nativa. */
    private void ensureNative() {
        if (!simulate || nativeHandle != 0 || !LivingNative.READY) return;
        nativeHandle = LivingNative.createScene(0x51A7F00D);
        if (nativeHandle == 0) return;
        LivingConfig.current.applyToNative(nativeHandle);
        if (!lyricMode.isEmpty()) LivingNative.setLyricMode(nativeHandle, lyricMode, themeId);
        else LivingNative.setTheme(nativeHandle, themeId);
        LivingNative.transportEvent(nativeHandle, LivingNative.EV_PLAYBACK_STATE, 1, 0,
            playing, false, false, 0f, SystemClock.elapsedRealtime());
        lastFrameMonoMs = 0;
        loggedStart = false;
    }

    /** Play/pause vindo do tick da tela: o diretor (Papai Noel, luzes) acompanha na hora. */
    void setPlaying(boolean isPlaying) {
        if (playing == isPlaying) return;
        playing = isPlaying;
        if (nativeHandle != 0 && LivingNative.READY)
            LivingNative.transportEvent(nativeHandle, LivingNative.EV_PLAYBACK_STATE, 1, 0,
                playing, false, false, 0f, SystemClock.elapsedRealtime());
        scheduleIfNeeded();
    }

    void refreshSettings() {
        if (nativeHandle != 0 && LivingNative.READY) {
            LivingConfig.current.applyToNative(nativeHandle);
            // Escolha explícita no menu vale na hora, mesmo após redução automática.
            LivingNative.retryQuality(nativeHandle, SystemClock.elapsedRealtime());
        }
        scheduleIfNeeded();
        invalidate();
    }

    /** Passive pointer wind feed from parent dispatchTouchEvent; never consumes events. */
    void observeTouch(MotionEvent ev) {
        if (ev == null || nativeHandle == 0 || !LivingNative.READY || !LivingConfig.current.touchInteraction) return;
        int w = getWidth(), h = getHeight();
        if (w <= 1 || h <= 1) return;
        long now = SystemClock.elapsedRealtime();
        float dt = Math.max(0.008f, Math.min(0.08f, (now - lastTouchMonoMs) / 1000f));
        lastTouchMonoMs = now;
        int action = ev.getActionMasked();
        if (action == MotionEvent.ACTION_CANCEL) {
            LivingNative.pointer(nativeHandle, LivingNative.PTR_CANCEL, -1, 0, 0, dt);
            return;
        }
        int idx = ev.getActionIndex();
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            LivingNative.pointer(nativeHandle, LivingNative.PTR_DOWN, ev.getPointerId(idx),
                ev.getX(idx) / w, ev.getY(idx) / h, dt);
            scheduleIfNeeded();
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) {
            LivingNative.pointer(nativeHandle, LivingNative.PTR_UP, ev.getPointerId(idx),
                ev.getX(idx) / w, ev.getY(idx) / h, dt);
        } else if (action == MotionEvent.ACTION_MOVE) {
            int count = Math.min(4, ev.getPointerCount());
            for (int i = 0; i < count; i++) {
                LivingNative.pointer(nativeHandle, LivingNative.PTR_MOVE, ev.getPointerId(i),
                    ev.getX(i) / w, ev.getY(i) / h, dt);
            }
            scheduleIfNeeded();
        }
    }

    float lightGroup(int idx) { return idx >= 0 && idx < 4 ? stateBuf[LivingNative.ST_LIGHT0 + idx] : 0.3f; }
    float coverHaloPulse() { return stateBuf[LivingNative.ST_HALO]; }
    float santaOffsetX() { return stateBuf[LivingNative.ST_SANTA_X]; }
    float santaOffsetY() { return stateBuf[LivingNative.ST_SANTA_Y]; }
    float santaTiltDeg() { return stateBuf[LivingNative.ST_SANTA_TILT]; }
    float santaBounce() { float b = stateBuf[LivingNative.ST_SANTA_BOUNCE]; return b > 0.5f ? b : 1f; }
    int santaPose() { return Math.round(stateBuf[LivingNative.ST_SANTA_POSE]); }
    int effectiveProfile() { return Math.round(stateBuf[LivingNative.ST_EFF_PROFILE]); }
    boolean isLowBudgetProfile() { int p = effectiveProfile(); return p == LivingNative.PROFILE_ECO || p == LivingNative.PROFILE_STATIC; }
    String degradeReason() { return nativeHandle != 0 && LivingNative.READY ? LivingNative.degradeReason(nativeHandle) : ""; }

    @Override protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        attached = true;
        ensureNative();
        if (nativeHandle != 0) NativeBridge.audio.livingSceneHandle = nativeHandle;
        LivingConfig.listen(configListener);
        if (source == null) loadBackdropAsync();
        scheduleIfNeeded();
    }

    // O laço para quando a view sai da tela; estes avisos o religam (antes ele morria
    // na primeira verificação, feita ainda sem tamanho, e a cena ficava parada).
    @Override protected void onSizeChanged(int w, int h, int ow, int oh) { super.onSizeChanged(w, h, ow, oh); scheduleIfNeeded(); }
    @Override public void onWindowFocusChanged(boolean focus) { super.onWindowFocusChanged(focus); scheduleIfNeeded(); }
    @Override public void onVisibilityAggregated(boolean visible) { super.onVisibilityAggregated(visible); scheduleIfNeeded(); }

    @Override protected void onDetachedFromWindow() {
        attached = false;
        LivingConfig.unlisten(configListener);
        removeCallbacks(retry);
        retryPosted = false;
        if (frameScheduled) {
            Choreographer.getInstance().removeFrameCallback(frameCallback);
            frameScheduled = false;
        }
        if (NativeBridge.audio.livingSceneHandle == nativeHandle) NativeBridge.audio.livingSceneHandle = 0;
        if (nativeHandle != 0 && LivingNative.READY) {
            LivingNative.destroyScene(nativeHandle);
            nativeHandle = 0;
        }
        super.onDetachedFromWindow();
    }

    private boolean configAllows() {
        LivingConfig c = LivingConfig.current;
        return c.animationsOn() && c.particlesEnabled && c.profile != LivingNative.PROFILE_STATIC
            && !"Sem animação".equals(lyricMode);
    }

    private boolean canAnimate() {
        if (!attached || nativeHandle == 0 || !LivingNative.READY || !configAllows()) return false;
        // A proteção do áudio fica no motor (underruns, térmica, bateria, memória).
        return SeasonalDrawables.onScreen(this, visibleArea);
    }

    private void scheduleIfNeeded() {
        if (source != null) { source.scheduleIfNeeded(); return; }
        if (frameScheduled || !attached) return;
        if (canAnimate()) {
            frameScheduled = true;
            Choreographer.getInstance().postFrameCallback(frameCallback);
        } else if (!retryPosted && (nativeHandle == 0 || !configAllows())) {
            if (!loggedWait) {
                loggedWait = true;
                android.util.Log.i("TonalLiving", "scene idle ready=" + LivingNative.READY + " handle=" + (nativeHandle != 0)
                    + " config=" + configAllows());
            }
        } else if (nativeHandle != 0 && configAllows() && !retryPosted) {
            // Fora da tela (rolagem, outra página): confere de novo sem custo de quadro.
            retryPosted = true;
            postDelayed(retry, 600);
        }
    }

    private void tickAndDraw(long frameTimeNanos) {
        if (!canAnimate()) { activeCount = 0; invalidate(); invalidateMirror(); scheduleIfNeeded(); return; }
        long now = SystemClock.elapsedRealtime();
        if (now - lastSystemCheckMs >= 2000) {
            lastSystemCheckMs = now;
            PowerManager pm = getContext().getSystemService(PowerManager.class);
            ActivityManager am = getContext().getSystemService(ActivityManager.class);
            int thermal = 0;
            if (Build.VERSION.SDK_INT >= 29 && pm != null) {
                int st = pm.getCurrentThermalStatus();
                thermal = st >= PowerManager.THERMAL_STATUS_SEVERE ? 3 : st >= PowerManager.THERMAL_STATUS_MODERATE ? 2 : st >= PowerManager.THERMAL_STATUS_LIGHT ? 1 : 0;
            }
            boolean lowMem = am != null && am.isLowRamDevice();
            boolean save = pm != null && pm.isPowerSaveMode();
            LivingNative.reportSystem(nativeHandle, thermal, lowMem, save,
                NativeBridge.audio.underruns(), NativeBridge.audio.lastTransition(), now);
        }

        int targetFps = Math.max(15, Math.round(stateBuf[LivingNative.ST_FPS] > 0 ? stateBuf[LivingNative.ST_FPS] : 30f));
        long minStepMs = 1000L / targetFps;
        if (lastFrameMonoMs > 0 && now - lastFrameMonoMs < minStepMs) {
            scheduleIfNeeded();
            return;
        }
        float dt = lastFrameMonoMs == 0 ? (minStepMs / 1000f) : Math.max(0.008f, Math.min(0.05f, (now - lastFrameMonoMs) / 1000f));
        lastFrameMonoMs = now;
        long workStart = System.nanoTime();
        boolean permitted = NativeBridge.audio.localSource || LivingConfig.current.musicReactiveLights;
        activeCount = LivingNative.step(nativeHandle, dt, NativeBridge.audio.sampleRate(), permitted, now, particleBuf, stateBuf);
        if (!loggedStart) {
            loggedStart = true;
            android.util.Log.i("TonalLiving", "scene running theme=" + themeId + " mode=" + lyricMode + " particles=" + activeCount
                + " fps=" + Math.round(stateBuf[LivingNative.ST_FPS]) + " profile=" + Math.round(stateBuf[LivingNative.ST_EFF_PROFILE]));
        }
        float workMs = (System.nanoTime() - workStart) / 1_000_000f;
        LivingNative.reportFrame(nativeHandle, workMs, dt > 0.045f, now);
        invalidate();
        invalidateMirror();
        if (stateBuf[LivingNative.ST_RUNNING] > 0.5f) scheduleIfNeeded();
        else { activeCount = 0; invalidate(); invalidateMirror(); }
    }

    private void invalidateMirror() {
        LivingSceneView m = mirror != null ? mirror.get() : null;
        if (m != null) m.invalidate();
    }

    /** Halo suave por cor da paleta, gerado uma vez por tema. */
    private void ensureGlow() {
        int key = java.util.Arrays.hashCode(palette);
        if (key == glowKey && glow[0] != null) return;
        glowKey = key;
        for (int i = 0; i < 4; i++) {
            Bitmap b = Bitmap.createBitmap(64, 64, Bitmap.Config.ARGB_8888);
            Canvas c = new Canvas(b);
            Paint gp = new Paint(Paint.ANTI_ALIAS_FLAG);
            int col = palette[i];
            gp.setShader(new RadialGradient(32, 32, 32,
                new int[]{0xFFFFFFFF & (col | 0xFF000000), (col & 0x00FFFFFF) | 0x73000000, col & 0x00FFFFFF},
                new float[]{0f, 0.22f, 1f}, Shader.TileMode.CLAMP));
            c.drawCircle(32, 32, 32, gp);
            glow[i] = b;
        }
    }

    @Override protected void onDraw(Canvas canvas) {
        int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return;
        LivingSceneView sim = source != null ? source : this;
        float[] particleBuf = sim.particleBuf, stateBuf = sim.stateBuf;
        int activeCount = sim.activeCount;
        String lyricMode = sim.lyricMode;
        palette = sim.palette;

        // 1. Camada fotográfica/3D de fundo (mantida em alta qualidade mesmo no modo Estático).
        if (source == null && backdrop != null && !backdrop.isRecycled()) {
            float scale = Math.max((float) w / backdrop.getWidth(), (float) h / backdrop.getHeight());
            float dw = backdrop.getWidth() * scale, dh = backdrop.getHeight() * scale;
            dstRect.set((w - dw) * 0.5f, (h - dh) * 0.5f, (w + dw) * 0.5f, (h + dh) * 0.5f);
            paint.setAlpha(lyricMode.isEmpty() ? 185 : 225);
            canvas.drawBitmap(backdrop, null, dstRect, paint);
            // Scrim central suave garantindo contraste WCAG AA do texto e capa.
            solidPaint.setColor(lyricMode.isEmpty() ? 0x5807101A : 0x6A07121E);
            canvas.drawRect(0, 0, w, h, solidPaint);
        }

        // 2. Partículas 3D em 3 planos de profundidade (zero alocações por frame).
        if (activeCount <= 0 || !configAllows()) return;
        int style = Math.round(stateBuf[LivingNative.ST_STYLE]);
        float renderScale = Math.max(0.7f, stateBuf[LivingNative.ST_SCALE] > 0 ? stateBuf[LivingNative.ST_SCALE] : 0.85f);
        float baseDim = Math.max(getResources().getDisplayMetrics().density * 7f, Math.min(w, h) * 0.05f) * renderScale;
        int eff = Math.round(stateBuf[LivingNative.ST_EFF_PROFILE]);
        boolean allowGlow = eff >= LivingNative.PROFILE_ULTRA && eff <= LivingNative.PROFILE_BALANCED;
        ensureGlow();

        for (int plane = 0; plane < 3; plane++) {
            if ((planeMask & (1 << plane)) == 0) continue;
            for (int i = 0; i < activeCount; i++) {
                int o = i * 8;
                if (Math.round(particleBuf[o + 7]) != plane) continue;
                float px = particleBuf[o] * w;
                float py = particleBuf[o + 1] * h;
                float sz = Math.max(4f, baseDim * particleBuf[o + 3]);
                int alpha = Math.max(0, Math.min(240, Math.round(particleBuf[o + 5] * 255f)));
                if (alpha < 5) continue;
                int variant = Math.round(particleBuf[o + 6]) & 3;

                if (style == 6) { // Rain
                    solidPaint.setColor(palette[variant]);
                    solidPaint.setAlpha(alpha);
                    solidPaint.setStrokeWidth(Math.max(1.5f, 1.2f + particleBuf[o + 2] * 1.4f));
                    canvas.drawLine(px, py, px - sz * 0.45f, py + sz * 1.9f, solidPaint);
                    continue;
                }

                if (allowGlow && plane > 0 && glow[variant] != null) {
                    float gs = sz * (plane == 2 ? 2.6f : 2.0f);
                    paint.setAlpha(Math.round(alpha * (plane == 2 ? 0.34f : 0.2f)));
                    dstRect.set(px - gs / 2, py - gs / 2, px + gs / 2, py + gs / 2);
                    canvas.drawBitmap(glow[variant], null, dstRect, paint);
                }
                Bitmap sp = spriteFor(style, plane);
                if (sp != null && glow[variant] != null) {
                    // Núcleo colorido sempre visível: os sprites são suaves demais sozinhos
                    // em telas pequenas e nos perfis sem brilho.
                    float cs = sz * 0.62f;
                    paint.setAlpha(Math.round(alpha * 0.85f));
                    dstRect.set(px - cs / 2, py - cs / 2, px + cs / 2, py + cs / 2);
                    canvas.drawBitmap(glow[variant], null, dstRect, paint);
                }
                if (sp == null && glow[variant] != null) {
                    // Brasas e esporos: núcleo com halo da cor do tema.
                    float es = sz * 0.9f;
                    paint.setAlpha(alpha);
                    dstRect.set(px - es / 2, py - es / 2, px + es / 2, py + es / 2);
                    canvas.drawBitmap(glow[variant], null, dstRect, paint);
                    continue;
                }
                if (sp != null && !sp.isRecycled()) {
                    paint.setAlpha(alpha);
                    drawMatrix.reset();
                    float s = sz / Math.max(1, sp.getWidth());
                    drawMatrix.postTranslate(-sp.getWidth() * 0.5f, -sp.getHeight() * 0.5f);
                    drawMatrix.postScale(s, s);
                    if (style == 1 && plane == 2) drawMatrix.postRotate(particleBuf[o + 4] * 57.29578f);
                    drawMatrix.postTranslate(px, py);
                    canvas.drawBitmap(sp, drawMatrix, paint);
                } else {
                    solidPaint.setStyle(Paint.Style.FILL);
                    solidPaint.setColor(palette[variant]);
                    solidPaint.setAlpha(alpha);
                    canvas.drawCircle(px, py, sz * 0.35f, solidPaint);
                }
            }
        }
    }

    private Bitmap spriteFor(int style, int plane) {
        if (style == 1) return plane == 0 ? snowFar : (plane == 1 ? snowMid : snowNear);
        if (style == 4) return bubble;
        if (style == 5) return bokeh;
        if (style == 2) return spark;
        return null;
    }

    private void updatePalette() {
        String key = !lyricMode.isEmpty() ? lyricMode : themeId;
        if ("Reflexos de ouro".equals(key)) palette = new int[]{0xffffde82,0xffffedb8,0xffffb652,0xfffffae0};
        else if ("virada".equals(key) || "Virada no Guaíba".equals(key))
            palette = new int[]{0xFFFFD37A, 0xFFFFF5D6, 0xFF70DBFF, 0xFFC2ACFF};
        else if ("natal".equals(key) || "Natal".equals(key) || "Neve".equals(key))
            palette = new int[]{0xFFFFFFFF, 0xFFFFF4E2, 0xFFFFD47C, 0xFFC7E6FF};
        else if ("aurora".equals(key) || "Aurora".equals(key))
            palette = new int[]{0xFF63E6BE, 0xFF8BE9FF, 0xFF2FD6A3, 0xFFE6FFF8};
        else if ("solar".equals(key) || "Lareira".equals(key))
            palette = new int[]{0xFFFFC371, 0xFFFF8A4C, 0xFFFF5F6D, 0xFFFFF1E6};
        else if ("neon".equals(key) || "Grade".equals(key))
            palette = new int[]{0xFFFF3CAC, 0xFF2BD2FF, 0xFFC56BFF, 0xFFF7F0FF};
        else if ("oceano".equals(key) || "Chuva".equals(key))
            palette = new int[]{0xFF6CCAFF, 0xFF00C6FF, 0xFF3DB8FF, 0xFFEEF7FF};
        else if ("grafite".equals(key))
            palette = new int[]{0xFFF5C542, 0xFFF8D36E, 0xFFC0C5CC, 0xFFF4F5F7};
        else if ("halloween".equals(key) || "Halloween".equals(key) || "Bruxas".equals(key) || "Vampiros".equals(key))
            palette = new int[]{0xFFFF954E, 0xFFE82A3C, 0xFFFFB276, 0xFFAD70D6};
        else if ("Monstros".equals(key))
            palette = new int[]{0xFF7AE582, 0xFF4AD66D, 0xFFB5E48C, 0xFFAD70D6};
        else
            palette = new int[]{0xFF63D9D0, 0xFF4AA0CF, 0xFF0D80BF, 0xFFE6F4FF};
    }

    private String assetName() {
        if ("Reflexos de ouro".equals(lyricMode)) return "living/bg_virada.webp";
        if ("Virada no Guaíba".equals(lyricMode)) return "living/lyrics_virada_scene.webp";
        if ("Natal".equals(lyricMode) || "Neve".equals(lyricMode)) return "living/lyrics_natal_scene.webp";
        if ("Halloween".equals(lyricMode) || "Bruxas".equals(lyricMode) || "Monstros".equals(lyricMode) || "Vampiros".equals(lyricMode))
            return "living/bg_halloween.webp";
        if ("Aurora".equals(lyricMode)) return "living/bg_aurora.webp";
        if ("Lareira".equals(lyricMode)) return "living/bg_solar.webp";
        if ("Chuva".equals(lyricMode)) return "living/bg_oceano.webp";
        if ("Grade".equals(lyricMode)) return "living/bg_neon.webp";
        return "living/bg_" + themeId + ".webp";
    }

    private static Bitmap decodeCached(Context ctx, String path) {
        synchronized (CACHE_LOCK) {
            Bitmap b = BITMAP_CACHE.get(path);
            if (b != null && !b.isRecycled()) return b;
        }
        try (InputStream in = ctx.getApplicationContext().getAssets().open(path)) {
            Bitmap decoded = BitmapFactory.decodeStream(in);
            if (decoded != null) {
                synchronized (CACHE_LOCK) {
                    if (BITMAP_CACHE.size() >= 18) BITMAP_CACHE.clear();
                    BITMAP_CACHE.put(path, decoded);
                }
            }
            return decoded;
        } catch (Throwable ignored) { return null; }
    }

    private void loadBackdropAsync() {
        final String path = assetName();
        final Context app = getContext().getApplicationContext();
        new Thread(() -> {
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND);
            Bitmap bmp = decodeCached(app, path);
            post(() -> { if (attached && path.equals(assetName())) { backdrop = bmp; invalidate(); } });
        }, "TonalLivingBackdrop").start();
    }

    private void loadSpritesAsync() {
        if (spritesRequested) return;
        spritesRequested = true;
        final Context app = getContext().getApplicationContext();
        new Thread(() -> {
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND);
            Bitmap sf = decodeCached(app, "living/particle_snow_far.webp");
            Bitmap sm = decodeCached(app, "living/particle_snow_mid.webp");
            Bitmap sn = decodeCached(app, "living/particle_snow_near.webp");
            Bitmap bk = decodeCached(app, "living/particle_bokeh.webp");
            Bitmap sp = decodeCached(app, "living/particle_spark.webp");
            Bitmap bb = decodeCached(app, "living/particle_bubble.webp");
            post(() -> { snowFar = sf; snowMid = sm; snowNear = sn; bokeh = bk; spark = sp; bubble = bb; invalidate(); });
        }, "TonalLivingSprites").start();
    }
}
