package app.tonal.android;

import android.app.Activity;
import android.app.Dialog;
import android.content.Intent;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.OutputStream;
import java.lang.ref.WeakReference;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;

/**
 * 0.20.0: choose saved playlists (personal library and the Spotify account) and export them as TXT or
 * CSV, one file per playlist in a folder the user picks. The format is the shared C++ core
 * (PlaylistNative / src/playlist/PlaylistExport.cpp), byte-identical to Windows. Reading the
 * catalog is GET only; nothing changes in the account. Spotify (Feb 2026) only returns the items of
 * playlists the user owns or collaborates on; others are listed disabled with the reason.
 */
final class PlaylistExportDialog {
    static final int FOLDER_REQUEST = 186;
    private static final java.util.concurrent.ExecutorService WRITER = java.util.concurrent.Executors.newSingleThreadExecutor();
    private static WeakReference<PlaylistExportDialog> pending = new WeakReference<>(null);

    private static final class Entry {
        String key, source, id, name, description = "", owner = "", uri = "", visibility = "", detail = "", reason = "";
        boolean exportable = true, checked;
    }

    private final MainActivity activity;
    private final SpotifyClient api;
    private final Ui ui;
    private final Dialog dialog;
    private final LinearLayout list;
    private final TextView status;
    private final RadioButton csv;
    private final CheckBox semicolon;
    private final TextView start;
    private final ArrayList<Entry> entries = new ArrayList<>();
    private final HashSet<String> preset = new HashSet<>();
    private boolean closed, working;
    private int serial;
    private String meId = "";

    static void show(MainActivity activity, SpotifyClient api, String presetKey) {
        new PlaylistExportDialog(activity, api, presetKey);
    }

    private PlaylistExportDialog(MainActivity activity, SpotifyClient api, String presetKey) {
        this.activity = activity;
        this.api = api;
        ui = new Ui(activity);
        if (presetKey != null && !presetKey.isEmpty()) preset.add(presetKey);
        dialog = new Dialog(activity, android.R.style.Theme_Material_NoActionBar);
        LinearLayout root = ui.column();
        root.setBackgroundColor(Ui.BG);
        ui.pad(root, 18, 10);
        Ui.insets(root);
        LinearLayout header = ui.row();
        ui.weight(header, ui.title("Exportar playlists salvas", 23));
        header.addView(ui.icon("close", "Fechar exportação", dialog::dismiss));
        root.addView(header);
        root.addView(ui.text("TXT tem uma linha \"Artista - Música\" por faixa e pode ser colado de volta no Text to Tonalify. CSV traz todas as colunas (álbum, lançamento, duração, data de inclusão, link) para planilhas.", 13, Ui.MUTED));
        RadioGroup format = new RadioGroup(activity);
        format.setOrientation(RadioGroup.HORIZONTAL);
        RadioButton txt = new RadioButton(activity);
        txt.setText("TXT (lista simples)");
        txt.setTextColor(Ui.TEXT);
        txt.setId(android.view.View.generateViewId());
        csv = new RadioButton(activity);
        csv.setText("CSV (completo)");
        csv.setTextColor(Ui.TEXT);
        csv.setId(android.view.View.generateViewId());
        csv.setTag("export-csv");
        format.addView(txt);
        format.addView(csv);
        format.check(txt.getId());
        root.addView(format);
        semicolon = new CheckBox(activity);
        semicolon.setText("Ponto e vírgula (Excel em português)");
        semicolon.setTextColor(Ui.TEXT);
        semicolon.setChecked(true);
        semicolon.setVisibility(android.view.View.GONE);
        format.setOnCheckedChangeListener((g, id) -> semicolon.setVisibility(id == csv.getId() ? android.view.View.VISIBLE : android.view.View.GONE));
        root.addView(semicolon);
        LinearLayout bulk = ui.row();
        ui.weight(bulk, ui.action("Marcar todas", () -> setAll(true)));
        ui.weight(bulk, ui.action("Desmarcar", () -> setAll(false)));
        root.addView(bulk);
        list = ui.column();
        list.setTag("export-list");
        ScrollView scroll = new ScrollView(activity);
        scroll.addView(list);
        root.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1));
        status = ui.text("", 13, Ui.TEXT);
        status.setTag("export-status");
        root.addView(status);
        start = ui.action("Exportar…", this::chooseFolder);
        start.setTag("export-start");
        root.addView(start);
        dialog.setContentView(root);
        dialog.setOnDismissListener(d -> { closed = true; serial++; });
        dialog.show();
        dialog.getWindow().setLayout(-1, -1);
        reload();
    }

    private void setAll(boolean on) {
        if (working) return;
        for (Entry e : entries) e.checked = on && e.exportable;
        renderList();
    }

    private int checked() {
        int n = 0;
        for (Entry e : entries) if (e.checked) n++;
        return n;
    }

    private void renderList() {
        list.removeAllViews();
        if (entries.isEmpty()) list.addView(ui.text("Nenhuma playlist salva ainda.", 14, Ui.MUTED));
        for (Entry e : entries) {
            CheckBox box = new CheckBox(activity);
            box.setText(e.name + "\n" + (e.exportable ? e.detail : e.reason));
            box.setTextColor(e.exportable ? Ui.TEXT : Ui.MUTED);
            box.setChecked(e.checked);
            box.setEnabled(e.exportable && !working);
            box.setOnCheckedChangeListener((v, on) -> { e.checked = on; updateStart(); });
            list.addView(box);
        }
        updateStart();
    }

    private void updateStart() {
        int n = checked();
        start.setText(working ? "Exportando…" : n == 1 ? "Exportar 1 playlist…" : "Exportar " + n + " playlists…");
        start.setEnabled(n > 0 && !working);
        start.setAlpha(start.isEnabled() ? 1f : .5f);
    }

    private void reload() {
        int s = ++serial;
        entries.clear();
        MusicStore store = MusicStore.get(activity);
        for (Object value : MusicStore.values(MusicStore.array(store.data, "playlists"))) {
            JSONObject p = (JSONObject) value;
            Entry e = new Entry();
            e.source = "personal";
            e.id = p.optString("id");
            e.key = "personal:" + e.id;
            e.name = p.optString("name", "Playlist sem nome");
            e.description = p.optString("description");
            String cloud = p.optString("spotifyId");
            if (cloud.matches("[A-Za-z0-9]{22}")) e.uri = "spotify:playlist:" + cloud;
            e.detail = "Biblioteca pessoal deste aparelho";
            e.checked = preset.contains(e.key);
            entries.add(e);
        }
        renderList();
        if (api == null || !api.loggedIn()) { status.setText("Entre na conta Spotify para listar também as playlists da conta."); return; }
        status.setText("Carregando playlists da conta…");
        api.get("me", me -> { if (s != serial) return; meId = me.optString("id"); page("me/playlists?limit=50", s); },
                error -> { if (s != serial) return; page("me/playlists?limit=50", s); }, () -> !closed && s == serial);
    }

    private void page(String path, int s) {
        api.get(path, json -> {
            if (s != serial) return;
            JSONArray items = json.optJSONArray("items");
            if (items != null) for (int i = 0; i < items.length(); i++) {
                JSONObject p = items.optJSONObject(i);
                if (p == null || p.optString("id").isEmpty()) continue;
                Entry e = new Entry();
                e.source = "spotify";
                e.id = p.optString("id");
                e.key = "spotify:" + e.id;
                e.name = p.optString("name");
                e.description = p.optString("description").replaceAll("<[^>]*>", "");
                e.uri = p.optString("uri");
                JSONObject owner = p.optJSONObject("owner");
                e.owner = owner == null ? "" : owner.optString("display_name", owner.optString("id"));
                if (p.has("public") && !p.isNull("public")) e.visibility = p.optBoolean("public") ? "No perfil do Spotify" : "Fora do perfil do Spotify";
                JSONObject counts = p.optJSONObject("items") != null ? p.optJSONObject("items") : p.optJSONObject("tracks");
                int total = counts == null ? -1 : counts.optInt("total", -1);
                e.exportable = p.optBoolean("collaborative") || (!meId.isEmpty() && owner != null && meId.equals(owner.optString("id")));
                e.reason = "O Spotify só entrega as músicas de playlists suas ou colaborativas.";
                e.detail = "Spotify" + (total >= 0 ? " · " + (total == 1 ? "1 música" : total + " músicas") : "") + (e.owner.isEmpty() ? "" : " · de " + e.owner);
                e.checked = e.exportable && preset.contains(e.key);
                entries.add(e);
            }
            String next = json.optString("next", "");
            if (!next.isEmpty() && !next.equals("null") && entries.size() < 600) { page(next, s); return; }
            status.setText("");
            renderList();
        }, error -> { if (s != serial) return; status.setText("Não foi possível listar as playlists da conta Spotify: " + error); renderList(); }, () -> !closed && s == serial);
    }

    private void chooseFolder() {
        if (checked() == 0 || working) return;
        pending = new WeakReference<>(this);
        Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).addFlags(Intent.FLAG_GRANT_WRITE_URI_PERMISSION | Intent.FLAG_GRANT_READ_URI_PERMISSION);
        activity.startActivityForResult(pick, FOLDER_REQUEST);
    }

    static void folderResult(Activity a, int request, int result, Intent data) {
        if (request != FOLDER_REQUEST) return;
        PlaylistExportDialog d = pending.get();
        pending = new WeakReference<>(null);
        if (d == null || d.closed || d.activity != a) return;
        if (result != Activity.RESULT_OK || data == null || data.getData() == null) { d.status.setText("Nenhuma pasta escolhida."); return; }
        d.export(data.getData());
    }

    /** One playlist ready to write, or the reason it could not be read. */
    private void collect(Entry e, int s, java.util.function.BiConsumer<PlaylistNative.Export, String> done) {
        PlaylistNative.Export out = new PlaylistNative.Export();
        out.name = e.name;
        out.description = e.description;
        out.owner = e.owner;
        out.uri = e.uri;
        out.visibility = e.visibility;
        out.source = e.source.equals("spotify") ? "Spotify" : "Biblioteca pessoal";
        if (e.source.equals("personal")) {
            MusicStore.get(activity).requestLibraryQueue(e.id, 0, false, 0, 20000, rows -> {
                if (s != serial) return;
                for (Object v : MusicStore.values(rows)) out.add((JSONObject) v, ((JSONObject) v).optString("addedAt"));
                done.accept(out, null);
            });
            return;
        }
        itemsPage("playlists/" + e.id + "/items?limit=50", out, s, done);
    }

    private void itemsPage(String path, PlaylistNative.Export out, int s, java.util.function.BiConsumer<PlaylistNative.Export, String> done) {
        api.get(path, json -> {
            if (s != serial) return;
            JSONArray items = json.optJSONArray("items");
            if (items != null) for (int i = 0; i < items.length(); i++) {
                JSONObject entry = items.optJSONObject(i);
                if (entry == null) continue;
                JSONObject t = entry.optJSONObject("item") != null ? entry.optJSONObject("item") : entry.optJSONObject("track");
                if (t != null) out.add(t, entry.optString("added_at"));
            }
            status.setText("Lendo playlists do Spotify… " + out.size() + " músicas");
            String next = json.optString("next", "");
            if (!next.isEmpty() && !next.equals("null") && out.size() < 20000) itemsPage(next, out, s, done);
            else done.accept(out, null);
        }, error -> { if (s == serial) done.accept(null, error); }, () -> !closed && s == serial);
    }

    private void export(Uri tree) {
        int s = ++serial;
        working = true;
        renderList();
        List<Entry> chosen = new ArrayList<>();
        for (Entry e : entries) if (e.checked) chosen.add(e);
        boolean asCsv = csv.isChecked(), semi = semicolon.isChecked();
        String when = new SimpleDateFormat("dd/MM/yyyy HH:mm", new Locale("pt", "BR")).format(new Date());
        ArrayList<String> written = new ArrayList<>(), failed = new ArrayList<>();
        int[] tracks = {0};
        HashSet<String> used = new HashSet<>();
        Runnable[] next = new Runnable[1];
        int[] index = {0};
        next[0] = () -> {
            if (s != serial) return;
            if (index[0] >= chosen.size()) { finish(written, failed, tracks[0]); return; }
            Entry e = chosen.get(index[0]++);
            status.setText("Preparando " + index[0] + " de " + chosen.size() + ": " + e.name);
            collect(e, s, (playlist, error) -> {
                if (playlist == null) { failed.add(e.name + " (" + error + ")"); next[0].run(); return; }
                WRITER.execute(() -> {
                    String fail = null, name = null;
                    try {
                        byte[] bytes = playlist.bytes(asCsv, semi, when);
                        name = uniqueName(PlaylistNative.fileName(e.name, asCsv), used);
                        Uri dir = DocumentsContract.buildDocumentUriUsingTree(tree, DocumentsContract.getTreeDocumentId(tree));
                        Uri file = DocumentsContract.createDocument(activity.getContentResolver(), dir, asCsv ? "text/csv" : "text/plain", name);
                        if (file == null) throw new java.io.IOException("a pasta recusou o arquivo");
                        try (OutputStream o = activity.getContentResolver().openOutputStream(file, "w")) {
                            if (o == null) throw new java.io.IOException("sem acesso de escrita");
                            o.write(bytes);
                        }
                    } catch (Exception x) { fail = x.getMessage() == null ? x.getClass().getSimpleName() : x.getMessage(); }
                    String f = fail, n = name;
                    activity.runOnUiThread(() -> {
                        if (s != serial) return;
                        if (f != null) failed.add(e.name + " (" + f + ")");
                        else { written.add(n); tracks[0] += Math.min(playlist.size(), 20000); }
                        next[0].run();
                    });
                });
            });
        };
        next[0].run();
    }

    // The document provider also renames clashes; this keeps names unique inside one export.
    private static String uniqueName(String base, HashSet<String> used) {
        int dot = base.lastIndexOf('.');
        String stem = base.substring(0, dot), ext = base.substring(dot);
        String name = base;
        for (int n = 2; !used.add(name.toLowerCase(Locale.ROOT)); n++) name = stem + " (" + n + ")" + ext;
        return name;
    }

    private void finish(List<String> written, List<String> failed, int tracks) {
        working = false;
        renderList();
        String text = (written.size() == 1 ? "1 arquivo salvo" : written.size() + " arquivos salvos") + " · " + (tracks == 1 ? "1 música" : tracks + " músicas");
        if (!failed.isEmpty()) text += "\nNão exportadas: " + String.join("; ", failed);
        status.setText(text);
    }
}
