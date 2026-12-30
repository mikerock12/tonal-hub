package app.tonal.android;
import java.nio.charset.StandardCharsets;
/** JNI facade only. Parsing, artist identity, version policy and the progressive lookup execute in shared C++. */
final class TextPlaylistNative {
    static { System.loadLibrary("tonal_muse"); }
    static byte[] utf8(String s){return (s==null?"":s).getBytes(StandardCharsets.UTF_8);}
    static native String[] parse(byte[] text,int format,byte[] defaultArtist);
    static native String normalize(byte[] value);
    static native String label(byte[] code);
    // One native lookup per reference, used only on the UI thread and always freed.
    static native long lookupCreate(byte[] artist,byte[] title,byte[] original,int pass,int artistBudget,long titleIndex);
    static native long albumTitleIndexCreate();
    static native void albumTitleIndexFree(long handle);
    static native void lookupCut(long lookup);
    static native String lookupKey(byte[] artist,byte[] title);
    static native void lookupFree(long handle);
    static native String[] lookupNext(long handle);
    static native int[] lookupTracks(long handle,String[] fields,int total);
    static native void lookupArtists(long handle,String[] idNamePairs,boolean seed);
    static native void lookupAlbums(long handle,String[] fields,int total);
    static native void lookupSetPreferred(long handle,byte[] artistId,byte[] reason);
    static native boolean lookupDiscographyComplete(long handle);
    static native String referenceKey(byte[] artist,byte[] title);
    static native String fingerprint(String[] artistTitlePairs);
    static native void lookupFail(long handle,int status,byte[] message);
    static native boolean lookupFinished(long handle);
    static native int lookupRequests(long handle);
    static native int lookupBackoff(long handle);
    static native String[] lookupDecision(long handle);
    static native String[] lookupResolvedArtists(long handle);
    /** What this lookup consulted and what came back, in plain text (Lookup::trace). */
    static native String[] lookupTrace(long handle);
    /** Search log in UTF-8 (SearchLog.cpp). info: list, app, date, requests, HTTP 429; rows: LOG_FIELDS values each. */
    static final int LOG_FIELDS=10;
    static native byte[] searchLog(String[] info,String[] rows);
    static native String searchLogName(String list,String stamp);
}
