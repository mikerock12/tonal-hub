package app.tonal.android;

/** JNI bridge to shared C++20 Living Sound 3D & GenreNormalizer cores in libtonal_muse.so. */
final class LivingNative {
    static final boolean READY;
    static {
        boolean loaded = false;
        try { System.loadLibrary("tonal_muse"); loaded = true; } catch (UnsatisfiedLinkError ignored) {}
        READY = loaded;
    }

    static final int PROFILE_AUTO = 0, PROFILE_ULTRA = 1, PROFILE_HIGH = 2,
        PROFILE_BALANCED = 3, PROFILE_ECO = 4, PROFILE_STATIC = 5;
    static final String[] PROFILE_IDS = {"auto", "ultra", "high", "balanced", "eco", "static"};
    static final String[] PROFILE_NAMES = {
        "Automática (recomendada)", "Ultra 3D (Cinema)", "Alta", "Equilibrada", "Econômica", "Estática"
    };

    static final int PTR_DOWN = 0, PTR_MOVE = 1, PTR_UP = 2, PTR_CANCEL = 3;
    static final int EV_PLAYBACK_STATE = 0, EV_TRACK_CHANGE = 1, EV_NATURAL_END = 2,
        EV_TRANSITION = 3, EV_SEEK_CONFIRMED = 4;

    // Indices in outState float[22]
    static final int ST_COUNT = 0, ST_STYLE = 1, ST_EFF_PROFILE = 2, ST_FPS = 3, ST_SCALE = 4,
        ST_RUNNING = 5, ST_LIGHT0 = 6, ST_LIGHT1 = 7, ST_LIGHT2 = 8, ST_LIGHT3 = 9,
        ST_HALO = 10, ST_BASS = 11, ST_MID = 12, ST_TREBLE = 13, ST_BEAT_CONF = 14, ST_BPM = 15,
        ST_DIRECTOR = 16, ST_SANTA_POSE = 17, ST_SANTA_X = 18, ST_SANTA_Y = 19,
        ST_SANTA_TILT = 20, ST_SANTA_BOUNCE = 21;

    static native int christmasFrame(float[] items, int ms, int w, int h);
    static native boolean viradaFrame(float[] frame, int ms, int year, int w, int h, boolean particles);
    static native String normalizeGenreString(String raw, String source, String scope);
    static native String extractMusicBrainzGenres(String[] genreNames, int[] genreCounts,
                                                  String[] tagNames, int[] tagCounts);

    static native long createScene(int seed);
    static native void destroyScene(long handle);
    static native void setTheme(long handle, String themeId);
    static native void setLyricMode(long handle, String mode, String themeId);
    static native void configure(long handle, int profile, int imageQuality, float effectScale, int maxFps,
                                 boolean decorativePaused, boolean reduceMotion, boolean particlesEnabled,
                                 float particleDensity, boolean touchInteraction, boolean parallaxEnabled,
                                 boolean gyroEnabled, boolean musicReactiveLights, float lightIntensity,
                                 int lightPattern, boolean santaEnabled, float santaScale, boolean santaReactive,
                                 boolean glowAndShadows, boolean trackTransitions, boolean batterySaverRespect,
                                 int visualOffsetMs, boolean themeDecorations);
    static native void pointer(long handle, int action, int pointerId, float nx, float ny, float dtSec);
    static native void setTilt(long handle, float tx, float ty);
    static native void reportFrame(long handle, float frameMs, boolean dropped, long nowMs);
    static native void reportSystem(long handle, int thermal, boolean lowMem, boolean batterySaver,
                                    int underruns, long lastTransitionMs, long nowMs);
    static native void retryQuality(long handle, long nowMs);
    static native void pushAudio(long handle, float[] pcm, int count);
    static native void transportEvent(long handle, int kind, long epoch, long arg1,
                                      boolean f1, boolean f2, boolean f3, float progress, long nowMs);
    static native int step(long handle, float dtSec, int sampleRate, boolean sourcePermitted, long nowMs,
                           float[] outParticles, float[] outState);
    static native String degradeReason(long handle);

    static int profileIndex(String id) {
        if (id == null) return PROFILE_AUTO;
        for (int i = 0; i < PROFILE_IDS.length; i++) if (PROFILE_IDS[i].equals(id)) return i;
        return PROFILE_AUTO;
    }

    private LivingNative() {}
}
