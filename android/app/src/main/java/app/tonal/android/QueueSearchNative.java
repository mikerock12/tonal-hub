package app.tonal.android;

/**
 * 0.22.0: JNI facade for the queue search. Folding, country names and matching run in shared C++
 * (src/queue/QueueSearch.cpp), the same index as Windows. One handle per open queue dialog.
 */
final class QueueSearchNative {
    static { System.loadLibrary("tonal_muse"); }
    private QueueSearchNative() {}

    static final int TITLE = 1, ARTIST = 2, ALBUM = 4, GENRE = 8, CITY = 16, COUNTRY = 32;

    static native long create();
    static native void destroy(long handle);
    /** Arrays of the same length, one row per upcoming queue entry, in queue order. */
    static native void reset(long handle, String[] titles, String[] artists, String[] albums, String[] genres,
                             String[] cities, String[] countries);
    /** {index, fields, index, fields, ...} in queue order. */
    static native int[] search(long handle, String query, int limit);
    /** Portuguese country name for an ISO code or MusicBrainz name; empty when unknown. */
    static native String countryName(String codeOrName);
    /** Lowercase, no accents, punctuation as spaces: the key used to compare artist names. */
    static native String fold(String value);
}
