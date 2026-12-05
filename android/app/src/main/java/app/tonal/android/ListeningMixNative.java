package app.tonal.android;
final class ListeningMixNative {
 static {System.loadLibrary("tonal_muse");}
 static native int[] order(int count,int seed);
 /** Collection indices that go to the queue (0.22.1): Random over a collection larger than the queue draws from all of it. */
 static native int[] window(int count,int selected,boolean random,int seed,int max);
 static native int[] plan(String[] source,String[] pool,int selected,boolean random,boolean discovery,int seed,boolean album);
 static native String[] queries(String genres,int year);
 static native int[] alignQueue(String[] prepared,String[] observed);
}
