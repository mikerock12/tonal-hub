package app.tonal.android;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.ImageDecoder;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.drawable.AnimatedImageDrawable;
import android.graphics.drawable.Drawable;
import android.os.Process;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.ImageView;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.function.BooleanSupplier;

/**
 * Player cover wrapped in the garland: back layer, cover, front layer, lit bulbs, Santa.
 * Wire, sockets and shadows are baked, so a tick only changes bulb sprite alphas. Santa
 * decodes off the UI thread and switches smoothly between dedicated 3D pose clips driven
 * by LivingSceneView while keeping a 3-clip LRU cache bounded in memory.
 */
final class ChristmasStage extends FrameLayout implements Runnable {
    static final float SANTA_SHARE = .28f;
    static final String DEFAULT_CLIP = ChristmasMoves.DEFAULT_CLIP;
    // O motor já segura cada clipe da coreografia por 4 s ou mais; aqui só absorve oscilações.
    private static final long AMBIENT_HOLD_MS = 1200L;
    private static final long BALLOON_MS = 1700L;
    private static final long CROSSFADE_MS = 200L;
    private static final int MAX_CACHED_CLIPS = 3;
    private static final ExecutorService CLIP_DECODER = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "TonalSantaClip");
        t.setDaemon(true);
        return t;
    });

    final ImageView cover;
    private final BooleanSupplier playing;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final Paint shadowPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Matrix matrix = new Matrix();
    final RectF art = new RectF();
    private final Rect area = new Rect(), target = new Rect();
    private final Map<String, AnimatedImageDrawable> clipCache = new LinkedHashMap<>(4, 0.75f, true);
    private ChristmasAssets assets;
    AnimatedImageDrawable santa;
    private AnimatedImageDrawable previousSanta;
    private String activeAsset = DEFAULT_CLIP;
    private String pendingAsset;
    private String inflightAsset;
    private long lastSwitchMs;
    private long ambientPendingSinceMs;
    private long crossfadeStartMs;
    boolean running;
    float phase;
    LivingSceneView living;
    // Toque no Papai Noel (0.23.2): uma reação sorteada (aceno, cerveja, guitarra, canto,
    // sino) ou cócegas, com a duração do próprio clipe, mesmo com a música pausada.
    private long pokeUntilMs, lastTapMs, squashStartMs, balloonUntilMs;
    private int pokePose = ChristmasMoves.POSE_ACCENT, pokeCount;
    private float downX, downY;
    private final java.util.Random reactions = new java.util.Random();
    private final Paint balloonPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint balloonText = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF balloonBox = new RectF();
    private final Runnable configListener = () -> { removeCallbacks(this); post(this); invalidate(); };

    ChristmasStage(Context context, ImageView cover, BooleanSupplier playing, int overhang) {
        super(context);
        this.cover = cover;
        this.playing = playing;
        setWillNotDraw(false);
        setClipChildren(false);
        setClipToPadding(false);
        LayoutParams params = new LayoutParams(-1, -1);
        params.setMargins(overhang, overhang, overhang, overhang);
        addView(cover, params);
        assets = ChristmasAssets.get(context, () -> {
            assets = ChristmasAssets.get(context, null);
            invalidate();
        });
        requestClip(DEFAULT_CLIP, true);
    }

    static String clipAssetForPose(int pose) {
        return ChristmasMoves.clipAssetForPose(pose);
    }

    private void syncSantaClip() {
        if (!isAttachedToWindow() || !LivingConfig.current.santaEnabled) return;
        if (living == null) return;
        boolean poked = SystemClock.uptimeMillis() < pokeUntilMs;
        int pose = poked ? pokePose : living.santaPose();
        String desired = living.isLowBudgetProfile() && !poked ? DEFAULT_CLIP : clipAssetForPose(pose);
        if (desired.equals(activeAsset) && santa != null) {
            pendingAsset = null;
            return;
        }
        long now = SystemClock.uptimeMillis();
        boolean urgent = poked || (!living.isLowBudgetProfile() && ChristmasMoves.isUrgentPose(pose));
        if (urgent || santa == null || lastSwitchMs == 0L || (now - lastSwitchMs) >= AMBIENT_HOLD_MS) {
            pendingAsset = null;
            ambientPendingSinceMs = 0L;
            requestClip(desired, !urgent);
        } else if (!desired.equals(pendingAsset)) {
            pendingAsset = desired;
            ambientPendingSinceMs = now;
        } else if (ambientPendingSinceMs > 0L && (now - lastSwitchMs) >= AMBIENT_HOLD_MS) {
            pendingAsset = null;
            ambientPendingSinceMs = 0L;
            requestClip(desired, true);
        }
    }

    private void requestClip(String assetPath, boolean crossfade) {
        AnimatedImageDrawable cached = clipCache.get(assetPath);
        if (cached != null) {
            attachClip(assetPath, cached, crossfade);
            return;
        }
        if (assetPath.equals(inflightAsset)) return;
        inflightAsset = assetPath;
        Context app = getContext().getApplicationContext();
        CLIP_DECODER.execute(() -> {
            Process.setThreadPriority(Process.THREAD_PRIORITY_BACKGROUND);
            try {
                Drawable decoded = ImageDecoder.decodeDrawable(ImageDecoder.createSource(app.getAssets(), assetPath));
                if (decoded instanceof AnimatedImageDrawable) {
                    AnimatedImageDrawable anim = (AnimatedImageDrawable) decoded;
                    post(() -> {
                        if (assetPath.equals(inflightAsset)) inflightAsset = null;
                        attachClip(assetPath, anim, crossfade);
                    });
                    return;
                }
            } catch (Exception | OutOfMemoryError error) {
                if (DEFAULT_CLIP.equals(assetPath)) {
                    Diagnostics.write("Natal: animação indisponível");
                }
            }
            post(() -> {
                if (assetPath.equals(inflightAsset)) inflightAsset = null;
            });
        });
    }

    private void attachClip(String assetPath, AnimatedImageDrawable drawable, boolean crossfade) {
        if (!isAttachedToWindow()) {
            drawable.stop();
            drawable.setCallback(null);
            return;
        }
        drawable.setRepeatCount(AnimatedImageDrawable.REPEAT_INFINITE);
        drawable.setCallback(this);
        clipCache.put(assetPath, drawable);
        while (clipCache.size() > MAX_CACHED_CLIPS) {
            String oldestKey = clipCache.keySet().iterator().next();
            if (oldestKey.equals(assetPath)) break;
            AnimatedImageDrawable evicted = clipCache.remove(oldestKey);
            if (evicted != null && evicted != santa && evicted != previousSanta) {
                evicted.stop();
                evicted.setCallback(null);
            }
        }
        if (drawable == santa) {
            activeAsset = assetPath;
            if (running && !santa.isRunning()) santa.start();
            invalidate();
            return;
        }
        if (previousSanta != null && previousSanta != drawable) {
            previousSanta.stop();
            if (!clipCache.containsValue(previousSanta)) previousSanta.setCallback(null);
        }
        if (crossfade && santa != null && !LivingConfig.current.reduceMotion) {
            previousSanta = santa;
            crossfadeStartMs = SystemClock.uptimeMillis();
        } else {
            if (santa != null) {
                santa.stop();
                if (!clipCache.containsValue(santa)) santa.setCallback(null);
            }
            previousSanta = null;
            crossfadeStartMs = 0L;
        }
        santa = drawable;
        activeAsset = assetPath;
        lastSwitchMs = SystemClock.uptimeMillis();
        santa.setAlpha(255);
        if (running) santa.start();
        else santa.stop();
        invalidate();
    }

    @Override protected boolean verifyDrawable(Drawable who) {
        return who == santa || who == previousSanta || super.verifyDrawable(who);
    }

    @Override protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        LivingConfig.listen(configListener);
        post(this);
    }

    @Override protected void onDetachedFromWindow() {
        LivingConfig.unlisten(configListener);
        removeCallbacks(this);
        ChristmasLights.leave(tick);
        if (santa != null) {
            santa.stop();
            santa.setCallback(null);
            santa = null;
        }
        if (previousSanta != null) {
            previousSanta.stop();
            previousSanta.setCallback(null);
            previousSanta = null;
        }
        for (AnimatedImageDrawable d : clipCache.values()) {
            d.stop();
            d.setCallback(null);
        }
        clipCache.clear();
        pendingAsset = null;
        inflightAsset = null;
        running = false;
        super.onDetachedFromWindow();
    }

    private boolean shouldRun() {
        LivingConfig c = LivingConfig.current;
        boolean poked = SystemClock.uptimeMillis() < pokeUntilMs;
        return c.animationsOn() && c.profile != LivingNative.PROFILE_STATIC && (playing.getAsBoolean() || poked)
            && SeasonalDrawables.onScreen(this, area) && ChristmasLights.allowed(getContext());
    }

    /** Área do Papai Noel no último quadro, para reconhecer o toque nele. */
    private boolean onSanta(float x, float y) {
        return santa != null && LivingConfig.current.santaEnabled && !target.isEmpty()
            && target.contains(Math.round(x), Math.round(y));
    }

    @Override public boolean onInterceptTouchEvent(MotionEvent ev) {
        if (ev.getActionMasked() == MotionEvent.ACTION_DOWN && onSanta(ev.getX(), ev.getY())) {
            downX = ev.getX(); downY = ev.getY();
            return true;
        }
        return super.onInterceptTouchEvent(ev);
    }

    @Override public boolean onTouchEvent(MotionEvent ev) {
        int a = ev.getActionMasked();
        if (a == MotionEvent.ACTION_DOWN) { downX = ev.getX(); downY = ev.getY(); return onSanta(downX, downY); }
        if (a == MotionEvent.ACTION_UP && Math.abs(ev.getX() - downX) + Math.abs(ev.getY() - downY) < 24 * getResources().getDisplayMetrics().density) {
            LivingConfig c = LivingConfig.current;
            if (c.animationsOn() && c.profile != LivingNative.PROFILE_STATIC) {
                long now = SystemClock.uptimeMillis();
                boolean quick = now - lastTapMs < ChristmasMoves.QUICK_TAP_MS;
                lastTapMs = now;
                pokeCount++;
                pokePose = ChristmasMoves.pickReaction(reactions.nextDouble(), reactions.nextDouble(), quick);
                pokeUntilMs = now + ChristmasMoves.reactionMs(pokePose);
                squashStartMs = c.reduceMotion ? 0L : now;
                balloonUntilMs = ChristmasMoves.showsBalloon(pokePose)
                    ? now + Math.min(BALLOON_MS, ChristmasMoves.reactionMs(pokePose) - 100L) : 0L;
                removeCallbacks(this);
                post(this);
                performClick();
            }
            return true;
        }
        return a == MotionEvent.ACTION_MOVE;
    }

    @Override public boolean performClick() { super.performClick(); return true; }

    @Override public void run() {
        boolean next = shouldRun();
        if (next != running) {
            running = next;
            invalidate(); // apaga balão/tremor ao parar
            if (santa != null) {
                if (next) santa.start();
                else santa.stop();
            }
            if (previousSanta != null) {
                if (next) previousSanta.start();
                else previousSanta.stop();
            }
        } else if (next && santa != null && !santa.isRunning()) {
            santa.start();
        }
        syncSantaClip();
        // One shared clock: separate timers would each redraw the whole window out of phase.
        // Stopped, this is just a cheap 2 Hz look at whether it may resume.
        if (next) ChristmasLights.join(tick);
        else {
            ChristmasLights.leave(tick);
            postDelayed(this, 500);
        }
    }

    private final Runnable tick = new Runnable() {
        public void run() {
            if (shouldRun()) {
                // Luzes e guirlanda seguem "Decorações do tema"; o Papai Noel tem opção própria.
                if (LivingConfig.current.decorationsAnimated()) phase += ChristmasLights.STEP;
                syncSantaClip();
                invalidate();
            } else {
                ChristmasLights.leave(this);
                ChristmasStage.this.run();
            }
        }
    };

    /** Painted cover area in this view's coordinates; covers need not fill their box. */
    private void coverArea() {
        Drawable image = cover.getDrawable();
        float left = cover.getLeft(), top = cover.getTop();
        if (image != null && image.getIntrinsicWidth() > 0 && image.getIntrinsicHeight() > 0) {
            art.set(0, 0, image.getIntrinsicWidth(), image.getIntrinsicHeight());
            cover.getImageMatrix().mapRect(art);
            art.offset(left + cover.getPaddingLeft(), top + cover.getPaddingTop());
        } else {
            float side = Math.min(cover.getWidth(), cover.getHeight());
            art.set(0, 0, side, side);
            art.offset(left + (cover.getWidth() - side) / 2, top + (cover.getHeight() - side) / 2);
        }
    }

    private void layer(Canvas canvas, Bitmap bitmap) {
        float grow = assets.margin, w = art.width(), h = art.height();
        paint.setAlpha(255);
        matrix.setScale(w * (1 + 2 * grow) / bitmap.getWidth(), h * (1 + 2 * grow) / bitmap.getHeight());
        matrix.postTranslate(art.left - w * grow, art.top - h * grow);
        canvas.drawBitmap(bitmap, matrix, paint);
    }

    private void bulbs(Canvas canvas, boolean front) {
        ChristmasAssets.Bulb[] rows = assets.bulbs;
        float side = art.width() * assets.length * assets.span;
        float intensity = LivingConfig.current.lightIntensity;
        for (int i = 0; i < rows.length; i++) {
            ChristmasAssets.Bulb b = rows[i];
            if (b.front != front) continue;
            Bitmap sprite = assets.on[b.color];
            float scale = side / sprite.getWidth();
            float ambient = ChristmasLights.level(i, phase);
            float level = living != null && LivingConfig.current.musicReactiveLights
                ? Math.max(0.14f, Math.min(1f, ambient * 0.45f + living.lightGroup(b.color & 3) * 0.75f))
                : ambient;
            paint.setAlpha((int) (255 * Math.max(0.1f, Math.min(1f, level * intensity))));
            matrix.setTranslate(-sprite.getWidth() / 2f, -sprite.getHeight() / 2f);
            matrix.postScale(scale, scale);
            matrix.postRotate(b.angle);
            matrix.postTranslate(art.left + b.x * art.width(), art.top + b.y * art.height());
            canvas.drawBitmap(sprite, matrix, paint);
        }
    }

    @Override protected void dispatchDraw(Canvas canvas) {
        coverArea();
        boolean ready = assets != null && art.width() > 0;
        if (ready) {
            layer(canvas, assets.back);
            bulbs(canvas, false);
        }
        super.dispatchDraw(canvas);
        if (ready) {
            layer(canvas, assets.front);
            bulbs(canvas, true);
        }
        if (santa != null && LivingConfig.current.santaEnabled && art.width() > 0) {
            float share = Math.max(0.20f, Math.min(0.46f, LivingConfig.current.santaScale));
            int side = Math.round(art.width() * share), right = Math.round(art.right + art.width() * .008f), bottom = Math.round(art.bottom + art.width() * .006f);
            float dx = living != null ? living.santaOffsetX() * side : 0f, dy = living != null ? living.santaOffsetY() * side : 0f;
            float tilt = living != null ? living.santaTiltDeg() : 0f, bounce = living != null ? living.santaBounce() : 1f;
            long now = SystemClock.uptimeMillis();
            boolean motion = !LivingConfig.current.reduceMotion && running;
            // Cócegas: tremor curto; toque: achatamento rápido (ambos terminam sozinhos).
            if (motion && now < pokeUntilMs && pokePose == ChristmasMoves.POSE_TICKLE)
                dx += (float) Math.sin(now / 19.0) * side * 0.014f;
            float squash = motion && squashStartMs > 0L ? ChristmasMoves.squashAt(now - squashStartMs) : 1f;
            // Sombra de contato discreta sob o Noel para integração 3D na moldura.
            shadowPaint.setStyle(Paint.Style.FILL);
            shadowPaint.setColor(0x52050d16);
            canvas.drawOval(right - side * .82f + dx, bottom - side * .12f, right - side * .12f + dx, bottom + side * .03f, shadowPaint);
            canvas.save();
            float cx = right - side * 0.5f + dx, cy = bottom - side * 0.5f + dy;
            canvas.translate(cx, cy);
            canvas.rotate(tilt);
            canvas.scale(bounce, bounce);
            canvas.translate(-cx, -cy);
            if (squash != 1f) canvas.scale(2f - squash, squash, cx, bottom);
            target.set(Math.round(right - side + dx), Math.round(bottom - side + dy), Math.round(right + dx), Math.round(bottom + dy));
            if (previousSanta != null) {
                float t = LivingConfig.current.reduceMotion ? 1f : Math.max(0f, Math.min(1f, (SystemClock.uptimeMillis() - crossfadeStartMs) / (float) CROSSFADE_MS));
                if (t >= 1f) {
                    previousSanta.stop();
                    if (!clipCache.containsValue(previousSanta)) previousSanta.setCallback(null);
                    previousSanta.setAlpha(255);
                    previousSanta = null;
                } else {
                    if (!previousSanta.getBounds().equals(target)) previousSanta.setBounds(target);
                    previousSanta.setAlpha(Math.round(255f * (1f - t)));
                    previousSanta.draw(canvas);
                    santa.setAlpha(Math.round(255f * t));
                    postInvalidateOnAnimation();
                }
            }
            if (previousSanta == null) santa.setAlpha(255);
            if (!santa.getBounds().equals(target)) santa.setBounds(target);
            santa.draw(canvas);
            if (previousSanta != null) santa.setAlpha(255);
            canvas.restore();
            if (now < balloonUntilMs) drawBalloon(canvas, right - side * 0.98f, bottom - side * 1.02f, side);
        }
    }

    private void drawBalloon(Canvas canvas, float left, float top, int side) {
        String text = pokePose == ChristmasMoves.POSE_SING ? "\u266A Jingle bells! \u266A" : "H\u00f4 h\u00f4 h\u00f4!";
        balloonText.setTextSize(Math.max(9f * getResources().getDisplayMetrics().density, side * 0.085f));
        balloonText.setFakeBoldText(true);
        balloonText.setColor(0xFF8A1210);
        float w = balloonText.measureText(text) + side * 0.12f, h = balloonText.getTextSize() + side * 0.07f;
        balloonBox.set(left, top, left + w, top + h);
        balloonPaint.setStyle(Paint.Style.FILL);
        balloonPaint.setColor(0xFFF7F9FF);
        canvas.drawRoundRect(balloonBox, h / 2f, h / 2f, balloonPaint);
        balloonPaint.setStyle(Paint.Style.STROKE);
        balloonPaint.setStrokeWidth(Math.max(1f, side * 0.008f));
        balloonPaint.setColor(0xFFCF1C19);
        canvas.drawRoundRect(balloonBox, h / 2f, h / 2f, balloonPaint);
        canvas.drawText(text, left + side * 0.06f, top + h / 2f - (balloonText.descent() + balloonText.ascent()) / 2f, balloonText);
    }

    /** Holds the cover in its usual place while the layers reach into the card's padding. */
    static void mount(ViewGroup card, View stage, ViewGroup.MarginLayoutParams params, int overhang) {
        params.setMargins(-overhang, -overhang, -overhang, -overhang);
        if (params.height > 0) params.height += 2 * overhang;
        card.setClipToPadding(false);
        card.setClipChildren(false);
        card.addView(stage, params);
    }
}
