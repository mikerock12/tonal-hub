package app.tonal.android;

/** JNI bridge to the shared C++ system log (src/diagnostics/DevLog.cpp) in libtonal_muse.so. */
final class DevLogNative {
    static final boolean READY;
    static {
        boolean loaded = false;
        try {
            System.loadLibrary("tonal_muse");
            loaded = true;
        } catch (UnsatisfiedLinkError ignored) {}
        READY = loaded;
    }

    /** -1 not opened, 0 normal, 1 the previous session did not end normally. */
    static native int open(byte[] directory, byte[] title);
    static native void add(int level, byte[] area, byte[] text, boolean now);
    static native void watch(boolean enabled);
    static native void beat();
    static native void health(boolean playing, long underruns);
    static native void clear();
    static native byte[] view(int utcOffsetMinutes, int limit);
    static native byte[] report(byte[] app, byte[] system, int utcOffsetMinutes, long now);
    static native byte[] fileName(byte[] app, int utcOffsetMinutes, long now);

    private DevLogNative() {}
}
