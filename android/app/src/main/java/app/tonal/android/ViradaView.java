package app.tonal.android;

import android.animation.ValueAnimator;
import android.app.Activity;
import android.app.Dialog;
import android.content.Context;
import android.os.SystemClock;
import android.view.Gravity;
import android.widget.FrameLayout;
import android.widget.TextView;
import android.widget.Toast;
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

    private final boolean christmas;
    private final Runnable finishPreview;
    private long startedAt=-1;
    private Bitmap atlas;
    private boolean loading;
    private static final Rect[] CELLS = {new Rect(368,0,1192,510),new Rect(112,511,788,1016),new Rect(1000,580,1384,980)};
    private final RectF destination=new RectF();
    private final Typeface titleFace=Typeface.create("serif",Typeface.BOLD);

    static void test(Activity a, boolean christmas) {
        if (!LivingNative.READY || !LivingConfig.current.decorationsAnimated() ||
                !ValueAnimator.areAnimatorsEnabled() || !ChristmasLights.allowed(a)) {
            Toast.makeText(a,"Confira as animações, as decorações, o perfil gráfico e a economia de bateria.",Toast.LENGTH_LONG).show();
            return;
        }
        Ui ui=new Ui(a);
        Dialog dialog=new Dialog(a,android.R.style.Theme_Material_NoActionBar);
        FrameLayout stage=new FrameLayout(a);
        stage.setBackgroundColor(christmas ? 0xff560820 : 0xff071329);
        ViradaView effect=new ViradaView(a,dialog::isShowing,
            () -> a instanceof IndieActivity ? IndiePlaybackService.playing : NativeBridge.playing,
            christmas,dialog::dismiss);
        stage.addView(effect,new FrameLayout.LayoutParams(-1,-1));
        TextView close=ui.action("Encerrar teste",dialog::dismiss);
        FrameLayout.LayoutParams params=new FrameLayout.LayoutParams(-2,-2,Gravity.TOP|Gravity.END);
        params.setMargins(ui.dp(12),ui.dp(40),ui.dp(12),0);
        stage.addView(close,params);
        dialog.setContentView(stage);
        dialog.show();
        dialog.getWindow().setLayout(-1,-1);
    }

    ViradaView(Context context, BooleanSupplier active, BooleanSupplier playing,
               boolean christmas, Runnable finishPreview) {
        super(context);
        this.christmas=christmas;
        this.finishPreview=finishPreview;
        this.active = active;
        ink.setFilterBitmap(true);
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
        if (focus) refresh();
        else {
            stop();
            if (finishPreview!=null && startedAt>=0) finishPreview.run();
        }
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
        atlas=null;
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
        boolean preview=finishPreview!=null;
        if (preview && startedAt<0) startedAt=SystemClock.elapsedRealtime();
        int ms=preview ? (int)(SystemClock.elapsedRealtime()-startedAt)-10000
                       : ViradaClock.elapsed(now,christmas);
        if (ms < -10000 || ms>=15000 || !active.getAsBoolean() || !isShown() ||
                (!preview && !(christmas ? Ui.CHRISTMAS : Ui.VIRADA)) ||
                !LivingNative.READY || !LivingConfig.current.decorationsAnimated() ||
                !ValueAnimator.areAnimatorsEnabled() || !ChristmasLights.allowed(getContext())) {
            stop();
            if (preview) { finishPreview.run(); return; }
            int withinMinute = now.getSecond()*1000+now.getNano()/1_000_000;
            postDelayed(tick,ms>=-10000 ? 500 : (withinMinute<50000 ? 50000 : 60000)-withinMinute);
            return;
        }
        if (ms<elapsed || ms-elapsed>1000) releaseSound();
        elapsed=ms;
        year=now.getYear()+(preview ? 1 : 0);
        if (christmas && atlas==null && !loading) loadFlight();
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
                try (AssetFileDescriptor file=getResources().openRawResourceFd(christmas ? R.raw.natal : R.raw.virada)) {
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

    private void loadFlight() {
        loading=true;
        android.content.res.AssetManager assets=getContext().getApplicationContext().getAssets();
        java.util.concurrent.CompletableFuture.supplyAsync(() -> {
            try (java.io.InputStream in=assets.open("seasonal/flight.webp")) {
                return BitmapFactory.decodeStream(in);
            } catch (IOException ignored) { return null; }
        }).thenAccept(image -> post(() -> {
            if (image!=null) loading=false;
            if (elapsed>=-10000 && isAttachedToWindow()) atlas=image;
        }));
    }

    private void drawFlight(Canvas c,int w,int h) {
        int n=LivingNative.christmasFrame(frame,elapsed,w,h);
        if (n==0) return;
        float opacity=ease((15000-elapsed)/950f);
        c.drawARGB((int)(190*opacity),38,5,22);
        ink.setStyle(Paint.Style.FILL);
        if (LivingConfig.current.particlesEnabled) {
            ink.setColor(0xfffff0ca);
            for (int i=0;i<64;i++) {
                float x=w*(i%8+.5f+.32f*(float)Math.sin(i*2.39996+elapsed*.001))/8;
                float y=h*((i*.618f+elapsed*(.000042f+.000012f*(i%4)))%1);
                ink.setAlpha((int)((80+30*(i%5))*opacity));
                c.drawCircle(x,y,1+i%3,ink);
            }
        }
        if (atlas!=null) {
            ink.setColor(0xffecc064);
            ink.setAlpha((int)(255*opacity));
            ink.setStrokeWidth(Math.max(1,Math.abs(frame[2])*.008f));
            for (int i=0;i<12;i+=6) c.drawLine(frame[i],frame[i+1],frame[i+6],frame[i+7],ink);
            for (int i=0;i<n;i+=6) {
                Rect src=CELLS[(int)frame[i+5]];
                float width=Math.abs(frame[i+2]), height=width*src.height()/src.width();
                destination.set(-width/2,-height/2,width/2,height/2);
                c.save();
                c.translate(frame[i],frame[i+1]);
                c.rotate(frame[i+3]);
                if (frame[i+2]<0) c.scale(-1,1);
                ink.setAlpha((int)(255*opacity*frame[i+4]));
                c.drawBitmap(atlas,src,destination,ink);
                c.restore();
            }
        }
        float size=Math.min(w*.132f,h*.19f);
        ink.setTextSize(size);
        ink.setTypeface(titleFace);
        ink.setColor(0xff460511);
        ink.setAlpha((int)(255*opacity*ease(elapsed/450f)));
        ink.setStyle(Paint.Style.STROKE);
        ink.setStrokeWidth(size*.085f);
        c.drawText("Feliz Natal",w*.5f,h*.71f,ink);
        ink.setStyle(Paint.Style.FILL);
        ink.setColor(0xfffff0b5);
        ink.setAlpha((int)(255*opacity*ease(elapsed/450f)));
        c.drawText("Feliz Natal",w*.5f,h*.71f,ink);
    }

    private static float ease(float v) {
        v=Math.max(0,Math.min(1,v));
        return v*v*(3-2*v);
    }

    @Override protected void onDraw(Canvas c) {
        int w=getWidth(),h=getHeight();
        if (christmas && elapsed>=0) { drawFlight(c,w,h); return; }
        if (elapsed < -10000 || !LivingNative.viradaFrame(frame,elapsed,year,w,h,
                LivingConfig.current.particlesEnabled)) return;
        float opacity=ease((elapsed+10000)/200f)*ease((15000-elapsed)/950f);
        if (christmas) c.drawARGB((int)(190*opacity),38,5,22);
        else c.drawARGB((int)(196*opacity),3,10,30);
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
