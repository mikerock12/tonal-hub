package app.tonal.android;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.Application;
import android.app.ApplicationExitInfo;
import android.content.ComponentCallbacks2;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.Configuration;
import android.media.AudioDeviceCallback;
import android.media.AudioDeviceInfo;
import android.media.AudioManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.List;
import java.util.TimeZone;

/**
 * System log of this process (Configurações → Logs dev). Callers only hand over a short text; one
 * low-priority native thread writes it. Format, privacy rules and freeze watch are shared with
 * Windows in src/diagnostics/DevLog.cpp. Never call it from the PCM path.
 */
final class DevLog {
    static final int GUESS = -1, OK = 0, INFO = 1, WARN = 2, ERROR = 3, CRASH = 4;
    private static volatile boolean open;
    private static String app = "Tonal";
    private static final Handler main = new Handler(Looper.getMainLooper());
    private static int started;

    static byte[] utf8(String value) { return value.getBytes(StandardCharsets.UTF_8); }
    private static String text(byte[] value) { return value == null ? "" : new String(value, StandardCharsets.UTF_8); }
    static int utcOffset() { return TimeZone.getDefault().getOffset(System.currentTimeMillis()) / 60000; }

    /** Idempotent. `module` is "tonalify" or "indie", one per process. */
    static synchronized void start(Context context, String module) {
        if (open || !DevLogNative.READY) return;
        Context host = context.getApplicationContext();
        app = (module.equals("indie") ? "IndieTonal " : "Tonalify ") + BuildConfig.VERSION_NAME;
        int previous = DevLogNative.open(utf8(new File(host.getFilesDir(), "logs-dev/" + module).getAbsolutePath()),
            utf8(app + " (" + BuildConfig.VERSION_CODE + ") • " + system()));
        if (previous < 0) return;
        open = true;
        catchCrashes();
        Thread reasons = new Thread(() -> previousExit(host, previous == 1), "tonal-exit-reason");
        reasons.setDaemon(true);
        reasons.start();
        if (host instanceof Application) ((Application) host).registerActivityLifecycleCallbacks(screens);
        // Registered with the first screen already created: its onStart still arrives.
        host.registerComponentCallbacks(memory);
        try {
            AudioManager audio = host.getSystemService(AudioManager.class);
            if (audio != null) audio.registerAudioDeviceCallback(routes, main);
        } catch (RuntimeException ignored) {}
    }

    static void write(int level, String area, String value) {
        if (open && value != null && !value.isEmpty()) DevLogNative.add(level, utf8(area), utf8(value), false);
    }

    /** About once a minute while the service runs; underruns is the counter since the engine started. */
    static void health(boolean playing, long underruns) { if (open) DevLogNative.health(playing, underruns); }

    static String system() {
        return "Android " + Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT + "), " + Build.MANUFACTURER + " " + Build.MODEL;
    }

    /** Reads the files: call it off the main thread. */
    static byte[] report() {
        if (!open) return new byte[0];
        return DevLogNative.report(utf8(app), utf8(system()), utcOffset(), System.currentTimeMillis());
    }
    static String[] view(int limit) { return open ? text(DevLogNative.view(utcOffset(), limit)).split("\n") : new String[]{"1O registro não está ativo."}; }
    static String fileName() { return open ? text(DevLogNative.fileName(utf8(app), utcOffset(), System.currentTimeMillis())) : "log-dev.txt"; }
    static void clear() { if (open) DevLogNative.clear(); }

    private static void catchCrashes() {
        Thread.UncaughtExceptionHandler next = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((thread, error) -> {
            try {
                DevLogNative.add(CRASH, utf8("queda"), utf8(describe(thread.getName(), error)), true);
            } catch (Throwable ignored) {}
            if (next != null) next.uncaughtException(thread, error);
        });
    }

    /** Class, message and the first frames of the root cause: enough to find the line. */
    static String describe(String thread, Throwable error) {
        Throwable cause = error;
        for (int depth = 0; cause.getCause() != null && cause.getCause() != cause && depth < 8; depth++) cause = cause.getCause();
        StringBuilder out = new StringBuilder("O app caiu em ").append(thread).append(": ").append(cause.getClass().getSimpleName());
        String message = cause.getMessage();
        if (message != null) out.append(" (").append(message, 0, Math.min(160, message.length())).append(")");
        int frames = 0;
        for (StackTraceElement frame : cause.getStackTrace()) {
            if (frames++ >= 6) break;
            String owner = frame.getClassName();
            out.append(" < ").append(owner.substring(owner.lastIndexOf('.') + 1)).append('.').append(frame.getMethodName()).append(':').append(frame.getLineNumber());
        }
        return out.toString();
    }

    /** Android knows why the previous process ended: a real failure, or just the system freeing memory. */
    private static void previousExit(Context context, boolean interrupted) {
        if (Build.VERSION.SDK_INT < 30) {
            if (interrupted) write(INFO, "sessão", "A abertura anterior foi encerrada pelo Android ou pelo usuário");
            return;
        }
        try {
            String process = Application.getProcessName();
            SharedPreferences prefs = context.getSharedPreferences("dev-log", 0);
            String key = "exit:" + process;
            // First run with the log: what happened before it is not news.
            boolean first = !prefs.contains(key);
            long seen = prefs.getLong(key, 0), newest = seen;
            ActivityManager manager = context.getSystemService(ActivityManager.class);
            if (manager == null) return;
            List<ApplicationExitInfo> exits = manager.getHistoricalProcessExitReasons(context.getPackageName(), 0, 12);
            for (int n = exits.size() - 1; n >= 0; n--) {
                ApplicationExitInfo exit = exits.get(n);
                if (exit.getTimestamp() <= seen || !process.equals(exit.getProcessName())) continue;
                newest = Math.max(newest, exit.getTimestamp());
                if (first) continue;
                String when = " em " + new java.text.SimpleDateFormat("dd/MM HH:mm", java.util.Locale.ROOT).format(new java.util.Date(exit.getTimestamp()));
                switch (exit.getReason()) {
                    case ApplicationExitInfo.REASON_CRASH: write(CRASH, "queda", "O Android confirmou a queda da abertura anterior" + when); break;
                    case ApplicationExitInfo.REASON_CRASH_NATIVE: write(CRASH, "queda", "Queda no código nativo na abertura anterior (sinal " + exit.getStatus() + ")" + when); break;
                    case ApplicationExitInfo.REASON_ANR: write(CRASH, "travamento", "O Android encerrou o app por não responder" + when + mainThread(exit)); break;
                    case ApplicationExitInfo.REASON_LOW_MEMORY: write(WARN, "sessão", "O Android encerrou o app por falta de memória" + when); break;
                    case ApplicationExitInfo.REASON_EXCESSIVE_RESOURCE_USAGE: write(WARN, "sessão", "O Android encerrou o app por uso excessivo de recursos" + when); break;
                    case ApplicationExitInfo.REASON_INITIALIZATION_FAILURE: write(ERROR, "sessão", "O app não conseguiu iniciar na abertura anterior" + when); break;
                    default: write(INFO, "sessão", "A abertura anterior foi encerrada pelo Android ou pelo usuário" + when + " (motivo " + exit.getReason() + ")");
                }
            }
            if (newest != seen || first) prefs.edit().putLong(key, newest).apply();
        } catch (RuntimeException ignored) {}
    }

    private static String mainThread(ApplicationExitInfo exit) {
        StringBuilder out = new StringBuilder();
        try (java.io.InputStream raw = exit.getTraceInputStream()) {
            if (raw == null) return "";
            BufferedReader in = new BufferedReader(new InputStreamReader(raw, StandardCharsets.UTF_8));
            String line;
            boolean inside = false;
            int frames = 0, lines = 0;
            while ((line = in.readLine()) != null && lines++ < 20000 && frames < 8) {
                if (line.startsWith("\"main\"")) inside = true;
                else if (inside && line.isEmpty()) break;
                else if (inside && line.trim().startsWith("at ")) {
                    out.append(" < ").append(line.trim().substring(3).replaceAll("\\(.*:(\\d+)\\)", ":$1"));
                    frames++;
                }
            }
        } catch (IOException | RuntimeException ignored) {}
        return out.toString();
    }

    // The freeze watch only runs with a screen visible: in background Android may pause the process.
    private static final Runnable beat = new Runnable() {
        @Override public void run() {
            DevLogNative.beat();
            main.postDelayed(this, 2000);
        }
    };
    private static final Application.ActivityLifecycleCallbacks screens = new Application.ActivityLifecycleCallbacks() {
        @Override public void onActivityStarted(Activity activity) {
            if (started++ > 0) return;
            write(INFO, "tela", "Tela aberta");
            // Building the first screen on a slow phone is not a freeze: start after it is drawn.
            main.removeCallbacks(beat);
            main.post(() -> { if (started > 0) { DevLogNative.watch(true); main.removeCallbacks(beat); beat.run(); } });
        }
        @Override public void onActivityStopped(Activity activity) {
            if (started == 0 || --started > 0) return;
            main.removeCallbacks(beat);
            DevLogNative.watch(false);
            write(INFO, "tela", "Tela em segundo plano");
        }
        @Override public void onActivityCreated(Activity activity, Bundle state) {}
        @Override public void onActivityResumed(Activity activity) {}
        @Override public void onActivityPaused(Activity activity) {}
        @Override public void onActivitySaveInstanceState(Activity activity, Bundle state) {}
        @Override public void onActivityDestroyed(Activity activity) {}
    };
    private static final ComponentCallbacks2 memory = new ComponentCallbacks2() {
        @Override public void onTrimMemory(int level) { if (level == TRIM_MEMORY_RUNNING_CRITICAL) write(WARN, "memória", "O aparelho está com pouca memória"); }
        @Override public void onConfigurationChanged(Configuration configuration) {}
        @Override public void onLowMemory() { write(WARN, "memória", "O aparelho está com pouca memória"); }
    };
    // Type only: a Bluetooth name can hold the name of a person.
    private static final AudioDeviceCallback routes = new AudioDeviceCallback() {
        private boolean first = true;
        @Override public void onAudioDevicesAdded(AudioDeviceInfo[] devices) { if (!first) report("conectada", devices); first = false; }
        @Override public void onAudioDevicesRemoved(AudioDeviceInfo[] devices) { report("desconectada", devices); }
        private void report(String change, AudioDeviceInfo[] devices) {
            for (AudioDeviceInfo device : devices)
                if (device.isSink()) write(INFO, "áudio", "Saída " + change + ": " + type(device.getType()));
        }
    };
    static String type(int type) {
        switch (type) {
            case AudioDeviceInfo.TYPE_BUILTIN_SPEAKER: return "alto-falante";
            case AudioDeviceInfo.TYPE_BUILTIN_EARPIECE: return "fone do aparelho";
            case AudioDeviceInfo.TYPE_WIRED_HEADPHONES: case AudioDeviceInfo.TYPE_WIRED_HEADSET: return "fone com fio";
            case AudioDeviceInfo.TYPE_BLUETOOTH_A2DP: return "Bluetooth";
            case AudioDeviceInfo.TYPE_BLUETOOTH_SCO: return "Bluetooth (chamada)";
            case AudioDeviceInfo.TYPE_USB_DEVICE: case AudioDeviceInfo.TYPE_USB_HEADSET: return "USB";
            case AudioDeviceInfo.TYPE_HDMI: return "HDMI";
            default: return "tipo " + type;
        }
    }
    private DevLog() {}
}
