package app.tonal.android;

import android.accounts.Account;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.os.Handler;
import android.os.Looper;
import android.text.InputType;
import android.util.AtomicFile;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.Spinner;
import android.widget.TextView;

import com.google.android.gms.auth.api.identity.AuthorizationClient;
import com.google.android.gms.auth.api.identity.AuthorizationRequest;
import com.google.android.gms.auth.api.identity.AuthorizationResult;
import com.google.android.gms.auth.api.identity.Identity;
import com.google.android.gms.common.api.Scope;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.UUID;
import java.util.concurrent.CompletableFuture;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.TimeUnit;
import java.util.zip.Deflater;
import java.util.zip.Inflater;

/**
 * Backup no Google Drive do próprio usuário, igual ao do Windows: um arquivo por aparelho na pasta oculta do
 * app (appDataFolder), mesclado pelo núcleo C++ compartilhado (src/sync). O acesso vem do AuthorizationClient
 * do Google Play Services; o app não guarda senha nem refresh token. Desenho: docs/GOOGLE_DRIVE_SYNC_DESIGN.md.
 */
final class DriveSync {
    static { try { System.loadLibrary("tonal_muse"); } catch (UnsatisfiedLinkError ignored) {} }
    static native byte[][] synchronize(String module, String origin, long wallMs, byte[] local, byte[] base,
                                       String lastHistoryEpoch, byte[][] remotes, long[] stats);

    static final int REQUEST_AUTHORIZE = 409;
    private static final String SCOPE = "https://www.googleapis.com/auth/drive.appdata";
    private static final String FILES = "https://www.googleapis.com/drive/v3/files";
    private static final String UPLOAD = "https://www.googleapis.com/upload/drive/v3/files";
    private static final String ABOUT = "https://www.googleapis.com/drive/v3/about?fields=user(emailAddress)";
    private static final long DAY = 24L * 60 * 60 * 1000;
    private static final int MAX_BYTES = 64 * 1024 * 1024;
    private static final int MAX_DEVICES = 32;
    private static DriveSync instance;

    static synchronized DriveSync get(Context context) {
        if (instance == null) instance = new DriveSync(context.getApplicationContext());
        return instance;
    }

    static void forgetBase(Context context, String module) { get(context).forgetBase(); }

    private final Context app;
    private final MusicStore store;
    private final String module;
    private final File folder;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private String origin = "", email = "", frequency = "daily", status = "", lastHistoryEpoch = "", fileId = "", uploadedHash = "";
    private String pendingEmail = "", access = "";
    private long lastSyncAt, retryAt, accessExpiry;
    private int devices;
    private boolean busy, pendingApply, syncedThisLaunch, needsConsent;
    private Runnable listener;

    private DriveSync(Context context) {
        app = context;
        store = MusicStore.get(context);
        module = store.module();
        folder = new File(context.getFilesDir(), "drive-sync-" + module);
        loadState();
        status = connected() ? "Backup ligado" : "Backup no Google Drive desligado";
        main.postDelayed(this::tick, 20_000);
    }

    boolean connected() { return !email.isEmpty(); }

    private void tick() {
        if (due()) syncNow();
        main.postDelayed(this::tick, 60_000);
    }

    private boolean due() {
        if (!connected() || busy || needsConsent) return false;
        long now = System.currentTimeMillis();
        if (now < retryAt) return false;
        if (pendingApply && !store.playing()) return true;
        if (frequency.equals("manual")) return false;
        if (frequency.equals("open")) return !syncedThisLaunch;
        long interval = frequency.equals("weekly") ? 7 * DAY : DAY;
        return now - lastSyncAt >= interval || lastSyncAt > now;
    }

    // ---------- Estado local (sem segredos) ----------

    private void loadState() {
        try {
            JSONObject state = new JSONObject(new String(new AtomicFile(new File(folder, "state.json")).readFully(), StandardCharsets.UTF_8));
            origin = state.optString("origin");
            email = state.optString("email");
            String f = state.optString("frequency");
            if (f.equals("open") || f.equals("daily") || f.equals("weekly") || f.equals("manual")) frequency = f;
            lastSyncAt = state.optLong("lastSyncAt");
            lastHistoryEpoch = state.optString("lastHistoryEpoch");
            fileId = state.optString("fileId");
            uploadedHash = state.optString("uploadedHash");
            devices = state.optInt("devices");
            pendingApply = state.optBoolean("pendingApply");
        } catch (Exception ignored) {}
        if (origin.length() < 8 || origin.length() > 64) origin = UUID.randomUUID().toString().replace("-", "").substring(0, 20);
    }

    private void saveState() {
        try {
            folder.mkdirs();
            JSONObject state = new JSONObject();
            state.put("origin", origin).put("email", email).put("frequency", frequency).put("lastSyncAt", lastSyncAt)
                 .put("lastHistoryEpoch", lastHistoryEpoch).put("fileId", fileId).put("uploadedHash", uploadedHash)
                 .put("devices", devices).put("pendingApply", pendingApply);
            write(new File(folder, "state.json"), state.toString().getBytes(StandardCharsets.UTF_8));
        } catch (Exception ignored) {}
    }

    private static boolean write(File target, byte[] data) {
        AtomicFile file = new AtomicFile(target);
        FileOutputStream out = null;
        try {
            out = file.startWrite();
            out.write(data);
            file.finishWrite(out);
            return true;
        } catch (IOException error) {
            if (out != null) file.failWrite(out);
            return false;
        }
    }

    void forgetBase() {
        main.post(() -> {
            new File(folder, "base.z").delete();
            lastHistoryEpoch = "";
            uploadedHash = "";
            syncedThisLaunch = false;
            saveState();
        });
    }

    private void setStatus(String text) {
        main.post(() -> {
            status = text;
            if (listener != null) listener.run();
        });
    }

    private String lastSyncText() {
        return lastSyncAt <= 0 ? "" : new SimpleDateFormat("dd/MM/yyyy HH:mm", new Locale("pt", "BR")).format(new Date(lastSyncAt));
    }

    // ---------- Formato .z (o mesmo do qCompress do Windows) ----------

    static byte[] pack(byte[] data) {
        Deflater deflater = new Deflater(9);
        deflater.setInput(data);
        deflater.finish();
        ByteArrayOutputStream out = new ByteArrayOutputStream(data.length / 4 + 64);
        int n = data.length;
        out.write((n >>> 24) & 255); out.write((n >>> 16) & 255); out.write((n >>> 8) & 255); out.write(n & 255);
        byte[] block = new byte[65536];
        while (!deflater.finished()) out.write(block, 0, deflater.deflate(block));
        deflater.end();
        return out.toByteArray();
    }

    static byte[] unpack(byte[] packed, int limit) {
        if (packed == null || packed.length < 4) return null;
        long declared = ((packed[0] & 255L) << 24) | ((packed[1] & 255L) << 16) | ((packed[2] & 255L) << 8) | (packed[3] & 255L);
        if (declared == 0 || declared > limit) return null;
        Inflater inflater = new Inflater();
        try {
            inflater.setInput(packed, 4, packed.length - 4);
            byte[] out = new byte[(int) declared];
            int at = 0;
            while (at < out.length && !inflater.finished()) {
                int n = inflater.inflate(out, at, out.length - at);
                if (n == 0 && (inflater.needsInput() || inflater.needsDictionary())) return null;
                at += n;
            }
            return at == out.length && inflater.finished() ? out : null;
        } catch (Exception error) {
            return null;
        } finally {
            inflater.end();
        }
    }

    static String prefix(String module) { return "tonal-sync-v1-" + module + "-device-"; }

    // ---------- Autorização (Google Play Services) ----------

    private AuthorizationRequest request(String account) {
        AuthorizationRequest.Builder builder = AuthorizationRequest.builder()
            .setRequestedScopes(Collections.singletonList(new Scope(SCOPE)));
        if (account != null && account.contains("@")) builder.setAccount(new Account(account, "com.google"));
        return builder.build();
    }

    void connect(Activity activity, String typed) {
        String account = typed.trim();
        if (!account.contains("@") || account.length() > 254) { setStatus("Informe um e-mail do Google válido."); return; }
        pendingEmail = account;
        setStatus("Confirme o acesso de " + account + " ao Google Drive…");
        authorize(activity, account, true);
    }

    // Primeiro com a conta digitada; se ela ainda não estiver no aparelho, a tela do Google
    // mostra as contas (e a opção de adicionar uma). O e-mail final vem do Drive em accepted().
    private void authorize(Activity activity, String account, boolean typedAccount) {
        try {
            Identity.getAuthorizationClient(activity).authorize(request(typedAccount ? account : null))
                .addOnSuccessListener(result -> {
                    if (result.hasResolution() && result.getPendingIntent() != null) {
                        try {
                            activity.startIntentSenderForResult(result.getPendingIntent().getIntentSender(), REQUEST_AUTHORIZE, null, 0, 0, 0);
                        } catch (Exception error) {
                            setStatus("Não foi possível abrir a confirmação do Google.");
                        }
                    } else {
                        accepted(result.getAccessToken(), account);
                    }
                })
                .addOnFailureListener(error -> {
                    if (typedAccount) authorize(activity, account, false);
                    else setStatus("Google Play Services não autorizou o acesso. Confira se há uma conta Google no aparelho.");
                });
        } catch (Exception error) {
            setStatus("Google Play Services indisponível neste aparelho.");
        }
    }

    static void authorizationResult(Activity activity, int request, int result, Intent data) {
        if (request != REQUEST_AUTHORIZE) return;
        DriveSync sync = get(activity);
        if (result != Activity.RESULT_OK || data == null) { sync.setStatus("Acesso ao Google Drive não concedido. O backup continua desligado."); return; }
        try {
            AuthorizationResult granted = Identity.getAuthorizationClient(activity).getAuthorizationResultFromIntent(data);
            sync.accepted(granted.getAccessToken(), sync.pendingEmail);
        } catch (Exception error) {
            sync.setStatus("Acesso ao Google Drive não concedido. O backup continua desligado.");
        }
    }

    private void accepted(String token, String typed) {
        if (token == null || token.isEmpty()) { setStatus("O Google não devolveu o acesso ao Drive."); return; }
        access = token;
        accessExpiry = System.currentTimeMillis() + 45 * 60 * 1000;
        needsConsent = false;
        worker.execute(() -> {
            String chosen = typed;
            try {
                Http about = call("GET", ABOUT, null, null, null, 30_000);
                String value = new JSONObject(new String(about.body, StandardCharsets.UTF_8)).optJSONObject("user").optString("emailAddress");
                if (about.status == 200 && !value.isEmpty()) chosen = value;
            } catch (Exception ignored) {}
            String account = chosen;
            main.post(() -> {
                if (!account.equalsIgnoreCase(email)) { new File(folder, "base.z").delete(); lastHistoryEpoch = ""; uploadedHash = ""; fileId = ""; }
                email = account;
                retryAt = 0;
                saveState();
                setStatus("Conectado como " + account + ". Fazendo o primeiro backup…");
                syncNow();
            });
        });
    }

    // Token para um ciclo: o Google devolve sem tela enquanto o acesso concedido continuar valendo.
    private String token() throws Exception {
        if (!access.isEmpty() && System.currentTimeMillis() < accessExpiry) return access;
        AuthorizationClient client = Identity.getAuthorizationClient(app);
        CompletableFuture<AuthorizationResult> future = new CompletableFuture<>();
        client.authorize(request(email)).addOnSuccessListener(future::complete).addOnFailureListener(future::completeExceptionally);
        AuthorizationResult result = future.get(60, TimeUnit.SECONDS);
        if (result.hasResolution() || result.getAccessToken() == null) {
            needsConsent = true;
            throw new SyncError("Confirme de novo o acesso ao Google Drive em Backup e restauração");
        }
        access = result.getAccessToken();
        accessExpiry = System.currentTimeMillis() + 45 * 60 * 1000;
        return access;
    }

    void disconnect() {
        email = "";
        access = "";
        accessExpiry = 0;
        fileId = "";
        pendingApply = false;
        needsConsent = false;
        new File(folder, "base.z").delete();
        lastHistoryEpoch = "";
        uploadedHash = "";
        saveState();
        setStatus("Backup no Google Drive desligado. Os arquivos já enviados continuam no seu Drive.");
    }

    // ---------- HTTP ----------

    private static final class Http { int status; byte[] body = new byte[0]; String location = ""; }
    private static final class SyncError extends Exception { SyncError(String message) { super(message); } }

    private Http call(String method, String url, byte[] body, String contentType, String[] headers, int timeoutMs) throws IOException {
        HttpURLConnection connection = (HttpURLConnection) new URL(url).openConnection();
        try {
            connection.setConnectTimeout(20_000);
            connection.setReadTimeout(timeoutMs);
            connection.setUseCaches(false);
            if (method.equals("PATCH")) {  // HttpURLConnection não tem PATCH; o Google aceita a sobrescrita
                connection.setRequestMethod("POST");
                connection.setRequestProperty("X-HTTP-Method-Override", "PATCH");
            } else {
                connection.setRequestMethod(method);
            }
            if (!access.isEmpty() && url.startsWith("https://www.googleapis.com/"))
                connection.setRequestProperty("Authorization", "Bearer " + access);
            if (headers != null) for (int i = 0; i + 1 < headers.length; i += 2) connection.setRequestProperty(headers[i], headers[i + 1]);
            if (body != null) {
                connection.setDoOutput(true);
                if (contentType != null) connection.setRequestProperty("Content-Type", contentType);
                connection.setFixedLengthStreamingMode(body.length);
                try (OutputStream out = connection.getOutputStream()) { out.write(body); }
            }
            Http http = new Http();
            http.status = connection.getResponseCode();
            String location = connection.getHeaderField("Location");
            http.location = location == null ? "" : location;
            InputStream in = http.status >= 400 ? connection.getErrorStream() : connection.getInputStream();
            if (in != null) {
                try (InputStream stream = in) {
                    ByteArrayOutputStream out = new ByteArrayOutputStream();
                    byte[] block = new byte[65536];
                    for (int n; (n = stream.read(block)) != -1; ) {
                        if (out.size() + n > MAX_BYTES) throw new IOException("Resposta grande demais");
                        out.write(block, 0, n);
                    }
                    http.body = out.toByteArray();
                }
            }
            return http;
        } finally {
            connection.disconnect();
        }
    }

    private static String errorText(Http http) {
        String message = "";
        try {
            JSONObject doc = new JSONObject(new String(http.body, StandardCharsets.UTF_8));
            JSONObject error = doc.optJSONObject("error");
            message = error != null ? error.optString("message") : doc.optString("error");
        } catch (Exception ignored) {}
        if (http.status == 401) return "O acesso ao Google Drive expirou";
        if (http.status == 403 && message.toLowerCase(Locale.ROOT).contains("storage")) return "Google Drive sem espaço";
        if (http.status == 429 || http.status == 503) return "Google Drive ocupado; nova tentativa mais tarde";
        return message.isEmpty() ? "Google Drive respondeu HTTP " + http.status
                                 : "Google Drive: " + message.substring(0, Math.min(160, message.length()));
    }

    private static String hash(byte[] data) {
        try {
            StringBuilder hex = new StringBuilder();
            for (byte b : MessageDigest.getInstance("SHA-256").digest(data)) hex.append(String.format(Locale.ROOT, "%02x", b));
            return hex.toString();
        } catch (Exception error) {
            return "";
        }
    }

    // ---------- Ciclo: listar → baixar → exportar → mesclar → restaurar → enviar ----------

    void syncNow() {
        if (!connected() || busy) return;
        if (store.syncBusy()) {
            retryAt = System.currentTimeMillis() + 60_000;
            setStatus("Aguardando o backup local terminar…");
            return;
        }
        busy = true;
        setStatus("Sincronizando com o Google Drive…");
        worker.execute(() -> {
            String failure = null;
            try {
                cycle();
            } catch (SyncError error) {
                failure = error.getMessage();
            } catch (IOException error) {
                failure = "Sem conexão com o Google";
            } catch (Exception error) {
                failure = "Falha no backup do Google Drive";
            }
            String result = failure;
            main.post(() -> finish(result));
        });
    }

    private void cycle() throws Exception {
        token();
        String prefix = prefix(module), own = prefix + origin + ".z";
        String query = "spaces=appDataFolder&pageSize=100"
            + "&q=" + URLEncoder.encode("name contains '" + prefix + "' and trashed = false", "UTF-8")
            + "&fields=" + URLEncoder.encode("files(id,name,size,modifiedTime)", "UTF-8");
        Http list = call("GET", FILES + "?" + query, null, null, null, 30_000);
        if (list.status != 200) throw new SyncError(errorText(list));
        JSONArray files = new JSONObject(new String(list.body, StandardCharsets.UTF_8)).optJSONArray("files");
        List<String> remoteIds = new ArrayList<>();
        for (int i = 0; files != null && i < files.length(); i++) {
            JSONObject file = files.getJSONObject(i);
            String id = file.optString("id"), name = file.optString("name");
            if (id.isEmpty() || !name.startsWith(prefix) || !name.endsWith(".z")) continue;
            if (name.equals(own)) { fileId = id; continue; }
            if (file.optLong("size") > MAX_BYTES || remoteIds.size() >= MAX_DEVICES) continue;
            remoteIds.add(id);
        }
        List<byte[]> remotes = new ArrayList<>();
        for (int i = 0; i < remoteIds.size(); i++) {
            setStatus("Baixando backup de outro aparelho (" + (i + 1) + " de " + remoteIds.size() + ")…");
            Http file = call("GET", FILES + "/" + remoteIds.get(i) + "?alt=media", null, null, null, 180_000);
            if (file.status != 200) throw new SyncError(errorText(file));  // sem o remoto inteiro, não mescla
            byte[] text = unpack(file.body, MAX_BYTES);
            remotes.add(text != null ? text : "ilegível".getBytes(StandardCharsets.UTF_8));
        }

        setStatus("Mesclando com os outros aparelhos…");
        CompletableFuture<Object[]> snapshot = new CompletableFuture<>();
        main.post(() -> {
            if (!store.syncSnapshot((backup, revision, error) -> snapshot.complete(new Object[]{backup, revision, error})))
                snapshot.complete(null);
        });
        Object[] snap = snapshot.get(180, TimeUnit.SECONDS);
        if (snap == null) throw new SyncError("Outro backup local em andamento");
        byte[] local = (byte[]) snap[0];
        int revision = (Integer) snap[1];
        if (local == null) throw new SyncError((String) snap[2]);

        byte[] base = null;
        try { base = unpack(new AtomicFile(new File(folder, "base.z")).readFully(), MAX_BYTES); } catch (Exception ignored) {}
        long[] stats = new long[8];
        byte[][] out = synchronize(module, origin, System.currentTimeMillis(), local, base, lastHistoryEpoch,
                                   remotes.toArray(new byte[0][]), stats);
        remotes.clear();
        if (stats[0] == 0) throw new SyncError("Mescla recusada: " + new String(out[0], StandardCharsets.UTF_8));
        devices = (int) stats[2] + 1;
        String epoch = new String(out[1], StandardCharsets.UTF_8);
        byte[] packed = pack(out[2]);
        boolean restore = stats[1] != 0;
        if (!restore) {
            acceptBase(packed, epoch);
        } else {
            // Cópia do estado local antes de aplicar a mescla, restaurável pelo menu de backup.
            folder.mkdirs();
            boolean safety = write(new File(folder, "antes-da-sincronizacao.tonal-backup"), local);
            String applied = null;
            if (safety && !store.playing()) {
                setStatus("Aplicando o que veio dos outros aparelhos…");
                CompletableFuture<String> restored = new CompletableFuture<>();
                byte[] merged = out[3];
                main.post(() -> {
                    if (!store.syncRestore(merged, revision, restored::complete)) restored.complete("Outro backup local em andamento");
                });
                applied = restored.get(180, TimeUnit.SECONDS);
            }
            if (applied != null && applied.isEmpty()) acceptBase(packed, epoch);
            else pendingApply = true;  // envia mesmo assim; aplica localmente quando a música pausar
        }
        upload(packed);
    }

    private void acceptBase(byte[] packed, String epoch) {
        folder.mkdirs();
        if (write(new File(folder, "base.z"), packed)) {
            lastHistoryEpoch = epoch;
            pendingApply = false;
        }
        saveState();
    }

    private void upload(byte[] packed) throws Exception {
        String digest = hash(packed);
        if (!fileId.isEmpty() && digest.equals(uploadedHash)) return;  // nada novo para enviar
        setStatus("Enviando o backup deste aparelho…");
        boolean create = fileId.isEmpty();
        JSONObject metadata = new JSONObject();
        if (create) {
            metadata.put("name", prefix(module) + origin + ".z");
            metadata.put("parents", new JSONArray().put("appDataFolder"));
        }
        String[] headers = {"X-Upload-Content-Type", "application/octet-stream", "X-Upload-Content-Length", String.valueOf(packed.length)};
        Http start = call(create ? "POST" : "PATCH", (create ? UPLOAD : UPLOAD + "/" + fileId) + "?uploadType=resumable",
                          metadata.toString().getBytes(StandardCharsets.UTF_8), "application/json; charset=UTF-8", headers, 30_000);
        if (start.status == 404 && !create) { fileId = ""; upload(packed); return; }  // apagado no Drive: recria
        if (start.status != 200 || start.location.isEmpty()) throw new SyncError(errorText(start));
        if (!start.location.startsWith("https://www.googleapis.com/")) throw new SyncError("Endereço de envio inesperado");
        Http put = call("PUT", start.location, packed, "application/octet-stream", null, 300_000);
        if (put.status != 200 && put.status != 201) throw new SyncError(errorText(put));
        String id = new JSONObject(new String(put.body, StandardCharsets.UTF_8)).optString("id");
        if (!id.isEmpty()) fileId = id;
        uploadedHash = digest;
    }

    private void finish(String error) {
        busy = false;
        long now = System.currentTimeMillis();
        if (error != null) {
            if (error.startsWith("O acesso ao Google Drive expirou")) { access = ""; accessExpiry = 0; }
            retryAt = now + 15 * 60 * 1000;
            saveState();
            setStatus(error + ". Nova tentativa em 15 minutos.");
            return;
        }
        retryAt = 0;
        lastSyncAt = now;
        syncedThisLaunch = true;
        saveState();
        String text = "Backup em dia: " + lastSyncText();
        if (devices > 1) text += " • " + devices + " aparelhos";
        if (pendingApply) text += " • o que veio de outros aparelhos entra quando a música pausar";
        setStatus(text);
    }

    // ---------- Tela ----------

    static void showDialog(Activity activity) {
        DriveSync sync = get(activity);
        float density = activity.getResources().getDisplayMetrics().density;
        int pad = Math.round(20 * density);
        LinearLayout root = new LinearLayout(activity);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(pad, pad / 2, pad, 0);
        TextView intro = new TextView(activity);
        intro.setText("Preferências, favoritas, playlists pessoais, escutas e estatísticas vão para uma pasta oculta do app no seu próprio Google Drive. "
            + "Com o mesmo e-mail no Windows e no Android, os dois ficam com as mesmas informações. Senhas, tokens e letras completas não são enviados.");
        root.addView(intro);
        EditText emailField = new EditText(activity);
        emailField.setHint("voce@gmail.com");
        emailField.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS);
        emailField.setTag("drive-sync-email");
        root.addView(emailField);
        Button connect = new Button(activity);
        connect.setText("Confirmar e ligar o backup");
        connect.setTag("drive-sync-connect");
        root.addView(connect);
        TextView account = new TextView(activity);
        account.setTag("drive-sync-account");
        root.addView(account);
        Spinner frequency = new Spinner(activity);
        String[] values = {"open", "daily", "weekly", "manual"};
        ArrayAdapter<String> adapter = new ArrayAdapter<>(activity, android.R.layout.simple_spinner_dropdown_item,
            new String[]{"Toda vez que abrir o app", "Diariamente", "Semanalmente", "Só quando eu tocar em Fazer backup agora"});
        frequency.setAdapter(adapter);
        frequency.setTag("drive-sync-frequency");
        root.addView(frequency);
        Button now = new Button(activity);
        now.setText("Fazer backup agora");
        now.setTag("drive-sync-now");
        root.addView(now);
        Button off = new Button(activity);
        off.setText("Desligar backup");
        off.setTag("drive-sync-disconnect");
        root.addView(off);
        TextView state = new TextView(activity);
        state.setTag("drive-sync-status");
        state.setPadding(0, pad / 2, 0, pad / 2);
        root.addView(state);
        android.widget.ScrollView scroll = new android.widget.ScrollView(activity);
        scroll.addView(root);

        Runnable render = () -> {
            boolean on = sync.connected();
            emailField.setVisibility(on ? android.view.View.GONE : android.view.View.VISIBLE);
            connect.setVisibility(on ? android.view.View.GONE : android.view.View.VISIBLE);
            account.setVisibility(on ? android.view.View.VISIBLE : android.view.View.GONE);
            frequency.setVisibility(on ? android.view.View.VISIBLE : android.view.View.GONE);
            now.setVisibility(on ? android.view.View.VISIBLE : android.view.View.GONE);
            off.setVisibility(on || sync.needsConsent ? android.view.View.VISIBLE : android.view.View.GONE);
            account.setText("Conta: " + sync.email);
            now.setEnabled(!sync.busy);
            now.setText(sync.busy ? "Sincronizando…" : sync.needsConsent ? "Confirmar acesso de novo" : "Fazer backup agora");
            for (int i = 0; i < values.length; i++) if (values[i].equals(sync.frequency) && frequency.getSelectedItemPosition() != i) frequency.setSelection(i);
            state.setText(sync.status);
        };
        frequency.setOnItemSelectedListener(new android.widget.AdapterView.OnItemSelectedListener() {
            @Override public void onItemSelected(android.widget.AdapterView<?> parent, android.view.View view, int position, long id) {
                if (!values[position].equals(sync.frequency)) { sync.frequency = values[position]; sync.saveState(); }
            }
            @Override public void onNothingSelected(android.widget.AdapterView<?> parent) {}
        });
        connect.setOnClickListener(v -> sync.connect(activity, emailField.getText().toString()));
        now.setOnClickListener(v -> {
            if (sync.needsConsent) sync.connect(activity, sync.email);
            else sync.syncNow();
        });
        off.setOnClickListener(v -> new AlertDialog.Builder(activity).setTitle("Desligar o backup no Google Drive?")
            .setMessage("Nada é apagado: a biblioteca deste aparelho e os arquivos já enviados ao Drive continuam.")
            .setNegativeButton("Cancelar", null).setPositiveButton("Desligar", (d, w) -> sync.disconnect()).show());
        AlertDialog dialog = new AlertDialog.Builder(activity).setTitle("Backup no Google Drive").setView(scroll)
            .setPositiveButton("Fechar", null).create();
        sync.listener = render;
        dialog.setOnDismissListener(d -> { if (sync.listener == render) sync.listener = null; });
        render.run();
        dialog.show();
    }
}
