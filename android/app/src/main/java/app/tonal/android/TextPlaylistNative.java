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
    static native void lookupSetPreferred(long handle,byte[] artistId,byte[] reason,byte[] name);
    static native void lookupReused(long handle);
    static native void lookupPeek(long handle);
    static native boolean lookupMiss(long handle);
    /** Decide again over recordings already loaded, without any request. Same 13 fields as lookupTracks. */
    static native void lookupReview(long handle,String[] fields);
    /** Profiles with another name that answer for the requested artist: artist, id, name, lines. */
    static native String[] profileHints(String[] rows);
    // 0.28.0: suggestions while typing (SearchSuggest.cpp). Rules, limits and ranking are native; UI thread only.
    static native long suggestCreate();
    static native void suggestFree(long handle);
    static native void suggestAdd(long handle,String[] items,String[] artistPairs);
    static native int suggestEpoch(long handle,int epoch);
    static native void suggestOpen(long handle,byte[] artist,byte[] title,byte[] preferredId);
    static native void suggestClose(long handle);
    static native void suggestType(long handle,boolean artistField,byte[] text,long now);
    static native void suggestUseArtist(long handle,byte[] id,byte[] name,byte[] title);
    static native void suggestAsk(long handle,long now);
    static native String[] suggestNext(long handle,long now,boolean blocked);
    static native void suggestSent(long handle);
    static native void suggestAccept(long handle,long ticket,String[] items,String[] artistPairs,long now);
    static native void suggestFail(long handle,long ticket);
    static native String[] suggestList(long handle,long now,boolean blocked);
    static native void suggestSelected(long handle,byte[] uri);
    static native int[] suggestCounts(long handle);
    static native boolean lookupDiscographyComplete(long handle);
    static native String referenceKey(byte[] artist,byte[] title);
    /** The 500 limit belongs to the saved playlist; both return "" when it fits. */
    static native String overLimit(int selected);
    static native String addProblem(int active,int stored,int added);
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
    static final int LOG_FIELDS=11;
    static native byte[] searchLog(String[] info,String[] rows);
    static native String searchLogName(String list,String stamp);
}
