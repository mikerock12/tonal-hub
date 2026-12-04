package app.tonal.android;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;

/**
 * 0.20.0: JNI facade only. The TXT/CSV export and the queue ceiling run in shared C++
 * (src/playlist/PlaylistExport.cpp, src/playback/QueueLimit.hpp), the same code as Windows.
 */
final class PlaylistNative {
    static { System.loadLibrary("tonal_muse"); }
    private PlaylistNative() {}

    static native int queueMax();
    /** {accepted, rejected, free} for adding {@code requested} tracks to a queue holding {@code current}. */
    static native int[] queueFit(int current, int requested);
    static native String queueLimitMessage(int added, int requested);
    static native String queueAddedMessage(int added);
    static native byte[] export(String[] header, String[] trackFields, boolean csv, char separator, boolean bom, String exportedAt);
    static native String fileName(String playlistName, boolean csv);
    /** {nome, descrição} limpos para o Spotify e a descrição recebida pronta para exibir (PlaylistDetails.cpp). */
    static native String[] cleanDetails(String name, String description);

    /** A playlist ready to export: header fields and the tracks in their saved order. */
    static final class Export {
        String name = "", description = "", owner = "", source = "", uri = "", visibility = "";
        boolean complete = true;
        final List<String> fields = new ArrayList<>();
        int size() { return fields.size() / 9; }

        /** Spotify item (track object) or personal-library row (title/artist/album/durationMs). */
        void add(JSONObject t, String addedAt) {
            if (t == null) return;
            String title = t.optString("name", t.optString("title"));
            StringBuilder artists = new StringBuilder();
            JSONArray list = t.optJSONArray("artists");
            if (list != null) {
                for (int i = 0; i < list.length(); i++) {
                    JSONObject a = list.optJSONObject(i);
                    String name = a == null ? list.optString(i) : a.optString("name");
                    if (name.isEmpty()) continue;
                    if (artists.length() > 0) artists.append('\u001f');
                    artists.append(name);
                }
            } else {
                artists.append(t.optString("artist"));
            }
            JSONObject album = t.optJSONObject("album");
            String albumName = album != null ? album.optString("name") : t.optString("album");
            String release = album != null ? album.optString("release_date") : (t.optInt("year") > 0 ? String.valueOf(t.optInt("year")) : "");
            long duration = t.has("duration_ms") ? t.optLong("duration_ms", -1) : t.optLong("durationMs", -1);
            String provider = t.optString("provider", t.optString("uri").startsWith("spotify:") ? "Spotify" : "");
            fields.add(title);
            fields.add(artists.toString());
            fields.add(albumName);
            fields.add(release);
            fields.add(addedAt == null ? "" : addedAt);
            fields.add(t.optString("uri", t.optString("id")));
            fields.add(provider);
            fields.add(duration >= 0 ? String.valueOf(duration) : "");
            fields.add(t.optBoolean("explicit") ? "1" : "0");
        }

        byte[] bytes(boolean csv, boolean semicolon, String exportedAt) {
            String[] header = {name, description, owner, source, uri, visibility, complete ? "1" : "0"};
            return export(header, fields.toArray(new String[0]), csv, semicolon ? ';' : ',', true, exportedAt);
        }
    }
}
