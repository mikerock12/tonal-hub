package app.tonal.android;

/** JNI bridge to shared C++20 PlaybackMemory core (src/playback/PlaybackMemory.cpp) in libtonal_muse.so. */
final class PlaybackMemoryNative {
    static final boolean READY;
    static {
        boolean loaded = false;
        try {
            System.loadLibrary("tonal_muse");
            loaded = true;
        } catch (UnsatisfiedLinkError ignored) {}
        READY = loaded;
    }

    static native String normalizeJson(String rawJson);
    static native String restoreCommand(String rawJson);
    static native boolean shouldPreserve(boolean restoredPending, boolean remotePlaying);
    static native String mergeJson(String savedJson, String freshJson, int origin);
    static native boolean windowBlocksEditing(boolean deviceQueueKnown, boolean windowPartial);

    static boolean preserveRestored(boolean restoredPending, boolean remotePlaying) {
        if (READY) return shouldPreserve(restoredPending, remotePlaying);
        return restoredPending && !remotePlaying;
    }

    /** Shared 0.23.1 rule: a known device queue is not locked by a partial Spotify window. */
    static boolean blocksEditing(boolean deviceQueueKnown, boolean windowPartial) {
        if (READY) return windowBlocksEditing(deviceQueueKnown, windowPartial);
        return windowPartial && !deviceQueueKnown;
    }

    private PlaybackMemoryNative() {}
}
