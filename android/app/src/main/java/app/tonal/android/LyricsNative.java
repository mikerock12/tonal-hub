package app.tonal.android;

import java.nio.charset.StandardCharsets;
import org.json.JSONObject;

/**
 * Ponte JNI do motor compartilhado de letras e traduções (src/lyrics, libtonal_muse.so, 0.24.0).
 * Todo texto cruza como byte[] UTF-8 (o JNI usa UTF-8 modificado nas funções de String e corromperia
 * emojis). As máquinas de estado ficam no C++; o Java só executa os pedidos HTTP que elas devolvem.
 */
final class LyricsNative {
    static final boolean READY;
    static {
        boolean loaded = false;
        try {
            System.loadLibrary("tonal_muse");
            loaded = true;
        } catch (UnsatisfiedLinkError ignored) {}
        READY = loaded;
    }

    private static native byte[] dispatch(byte[] op, byte[] args);
    static native long lookupNew(byte[] args);
    static native byte[] lookupNext(long handle);
    static native void lookupConsume(long handle, int status, byte[] retryAfter, byte[] body);
    static native void lookupLegacy(long handle, byte[] result);
    static native byte[] lookupResult(long handle);
    static native void lookupExpire(long handle, byte[] why);
    static native void lookupFree(long handle);
    static native long chainNew(byte[] args);
    static native byte[] chainNext(long handle, long elapsedMs);
    static native byte[] chainConsume(long handle, int status, byte[] retryAfter, byte[] body);
    static native byte[] chainResult(long handle);
    static native void chainFree(long handle);

    static byte[] bytes(String s) { return (s == null ? "" : s).getBytes(StandardCharsets.UTF_8); }
    static String text(byte[] b) { return b == null ? "" : new String(b, StandardCharsets.UTF_8); }

    /** Objeto JSON devolvido pelo núcleo, ou null quando a resposta é vazia (fim da máquina de estados). */
    static JSONObject object(byte[] b) {
        String s = text(b);
        if (s.isEmpty()) return null;
        try { return new JSONObject(s); } catch (Exception e) { return null; }
    }

    static JSONObject call(String op, JSONObject args) {
        if (!READY) return new JSONObject();
        JSONObject out = object(dispatch(bytes(op), bytes(args == null ? "{}" : args.toString())));
        return out == null ? new JSONObject() : out;
    }

    private LyricsNative() {}
}
