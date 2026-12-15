package app.tonal.android;

import android.animation.ValueAnimator;
import android.content.Context;
import android.content.res.AssetFileDescriptor;
import android.graphics.*;
import android.media.AudioAttributes;
import android.media.MediaPlayer;
import android.view.View;

import java.io.IOException;
import java.time.LocalDateTime;
import java.util.function.BooleanSupplier;

/** Camada passiva da página inteira, inclusive em paisagem. */
final class ViradaView extends View {
    private static final int[] COLORS = {0xffFFDA80,0xff83EAFF,0xffFF989C,0xffCAB2FF};
    private final BooleanSupplier active, playing;
    private final Runnable tick = this::refresh;
    private final Paint ink = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();
    private final float[] frame = new float[1260]; // tonal::virada::capacity
    private LinearGradient gold;
    private int elapsed = -10001, year;
    private MediaPlayer sound;
    private boolean prepared, started, failed;

    ViradaView(Context context, BooleanSupplier active, BooleanSupplier playing) {
        super(context);
        this.active = active;
        this.playing = playing;
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        ink.setStrokeCap(Paint.Cap.ROUND);
        ink.setStrokeJoin(Paint.Join.ROUND);
        ink.setTextAlign(Paint.Align.CENTER);
        ink.setTypeface(Typeface.DEFAULT_BOLD);
    }

    @Override protected void onSizeChanged(int w,int h,int oldW,int oldH) {
        if (h>0) gold = new LinearGradient(0,h*.32f,0,h*.68f,
            new int[]{0xfffff9cf,0xffffca62,0xfffff1bd},null,Shader.TileMode.CLAMP);
    }

    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) refresh(); else stop();
    }

    @Override protected void onWindowVisibilityChanged(int visibility) {
        super.onWindowVisibilityChanged(visibility);
        if (visibility==VISIBLE && hasWindowFocus()) refresh(); else stop();
    }

    @Override protected void onDetachedFromWindow() {
        stop();
        super.onDetachedFromWindow();
    }

    private void stop() {
        removeCallbacks(tick);
        ChristmasLights.leave(tick);
        releaseSound();
        if (elapsed>=-10000) {
            elapsed=-10001;
            invalidate();
        }
    }

    private void refresh() {
        removeCallbacks(tick);
        if (!isAttachedToWindow() || !hasWindowFocus() || getWindowVisibility()!=VISIBLE) {
            stop();
            return;
        }
        LocalDateTime now = LocalDateTime.now();
        int ms = ViradaClock.elapsed(now);
        if (ms < -10000 || !active.getAsBoolean() || !isShown() || !Ui.VIRADA ||
                !LivingNative.READY || !LivingConfig.current.decorationsAnimated() ||
                !ValueAnimator.areAnimatorsEnabled() || !ChristmasLights.allowed(getContext())) {
            stop();
            int withinMinute = now.getSecond()*1000+now.getNano()/1_000_000;
            postDelayed(tick,ms>=-10000 ? 500 : (withinMinute<50000 ? 50000 : 60000)-withinMinute);
            return;
        }
        if (ms<elapsed || ms-elapsed>1000) releaseSound();
        elapsed=ms;
        year=now.getYear();
        if (ms>=-1500 && playing.getAsBoolean()) cue(); else releaseSound();
        invalidate();
        ChristmasLights.join(tick);
    }

    private void releaseSound() {
        if (sound!=null) sound.release();
        sound=null;
        prepared=started=false;
    }

    // A reprodução principal conserva o foco de áudio. O efeito usa a saída de mídia.
    private void cue() {
        if (failed) return;
        try {
            if (sound==null) {
                sound = new MediaPlayer();
                sound.setAudioAttributes(new AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_MEDIA)
                    .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build());
                sound.setOnPreparedListener(p -> { if (p==sound) prepared=true; });
                sound.setOnErrorListener((p,what,extra) -> {
                    if (p==sound) { failed=true; releaseSound(); }
                    return true;
                });
                try (AssetFileDescriptor file=getResources().openRawResourceFd(R.raw.virada)) {
                    sound.setDataSource(file.getFileDescriptor(),file.getStartOffset(),file.getLength());
                }
                sound.prepareAsync();
            }
            if (prepared && !started && elapsed>=0) {
                if (elapsed>80) sound.seekTo(elapsed,MediaPlayer.SEEK_CLOSEST);
                sound.start();
                started=true;
            }
        } catch (IOException | RuntimeException ignored) {
            failed=true;
            releaseSound();
        }
    }

    private static float ease(float v) {
        v=Math.max(0,Math.min(1,v));
        return v*v*(3-2*v);
    }

    @Override protected void onDraw(Canvas c) {
        int w=getWidth(),h=getHeight();
        if (elapsed < -10000 || !LivingNative.viradaFrame(frame,elapsed,year,w,h,
                LivingConfig.current.particlesEnabled)) return;
        float opacity=ease((elapsed+10000)/200f)*ease((15000-elapsed)/950f);
        c.drawARGB((int)(196*opacity),3,10,30);
        int end=4+(int)frame[0]*98;
        ink.setStyle(Paint.Style.STROKE);
        ink.setStrokeWidth(Math.max(1.5f,Math.min(w,h)*.004f));
        for (int i=end;i<end+(int)frame[3]*6;i+=6) {
            ink.setColor(COLORS[(int)frame[i+4]]);
            ink.setAlpha((int)(255*frame[i+5]*opacity));
            c.drawLine(frame[i],frame[i+1],frame[i+2],frame[i+3],ink);
        }
        path.rewind();
        for (int i=4;i<end;i+=2) {
            if ((i-4)%98==0) path.moveTo(frame[i],frame[i+1]);
            else path.lineTo(frame[i],frame[i+1]);
        }
        ink.setColor(0xffffa52b);
        ink.setAlpha((int)(36*opacity));
        ink.setStrokeWidth(frame[1]*2.3f);
        c.drawPath(path,ink);
        ink.setAlpha((int)(65*opacity));
        ink.setStrokeWidth(frame[1]*1.54f);
        c.drawPath(path,ink);
        ink.setShader(gold);
        ink.setAlpha((int)(255*opacity));
        ink.setStrokeWidth(frame[1]);
        c.drawPath(path,ink);
        ink.setShader(null);
        if (elapsed>=0) {
            ink.setStyle(Paint.Style.FILL);
            ink.setColor(0xfffff3d1);
            ink.setAlpha((int)(255*opacity*ease((elapsed-340)/500f)));
            ink.setTextSize(frame[2]*.198f);
            ink.setLetterSpacing(.22f);
            c.drawText("HAPPY NEW YEAR",w*.5f,h*.5f+frame[2]*.72f,ink);
        }
    }
}
