package app.tonal.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.text.SpannableStringBuilder;
import android.text.style.ForegroundColorSpan;
import android.text.style.StyleSpan;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;
import java.io.IOException;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

/** Logs dev: what the app recorded about itself, with export through the system file picker. */
final class DevLogDialog {
    static final int REQUEST = 431;
    private static final int LIMIT = 300;
    private static byte[] pending;

    static void show(Activity a) {
        Ui ui = new Ui(a);
        LinearLayout content = ui.column();
        ui.pad(content, 18, 10);
        TextView headline = ui.text("Lendo o registro…", 16, Ui.TEXT);
        headline.setTypeface(null, Typeface.BOLD);
        headline.setTag("dev-log-headline");
        content.addView(headline);
        ui.space(content, 6);
        content.addView(ui.text("O app registra sozinho o que acontece com o áudio, o Spotify e a interface. O log fica neste aparelho e não leva conta, senha, token nem e-mail.", 12, Ui.MUTED));
        CheckBox problems = new CheckBox(a);
        problems.setText("Só falhas e avisos");
        problems.setTextColor(Ui.TEXT);
        problems.setTag("dev-log-problems");
        content.addView(problems);
        TextView save = ui.action("Exportar log…", () -> export(a));
        save.setTag("dev-log-save");
        content.addView(save);
        ui.space(content, 6);
        TextView share = ui.action("Compartilhar", () -> share(a));
        share.setTag("dev-log-share");
        content.addView(share);
        ui.space(content, 6);
        TextView clear = ui.action("Apagar registro", () -> {});
        clear.setTag("dev-log-clear");
        content.addView(clear);
        ui.space(content, 10);
        TextView list = ui.text("", 12, Ui.TEXT);
        list.setTextIsSelectable(true);
        list.setTag("dev-log-list");
        content.addView(list);
        ScrollView scroll = new ScrollView(a);
        scroll.addView(content);
        AlertDialog dialog = new AlertDialog.Builder(a).setTitle("Logs dev").setView(scroll).setNegativeButton("Fechar", null).create();
        String[][] lines = {new String[0]};
        Runnable paint = () -> list.setText(render(lines[0], problems.isChecked()));
        Runnable load = () -> background(() -> {
            String[] read = DevLog.view(LIMIT);
            return () -> {
                if (!dialog.isShowing()) return;
                lines[0] = read;
                boolean healthy = read[0].startsWith("1");
                headline.setText(read[0].isEmpty() ? "" : read[0].substring(1));
                headline.setTextColor(healthy ? 0xff8de8b0 : 0xffff9b9b);
                paint.run();
            };
        });
        problems.setOnCheckedChangeListener((view, checked) -> paint.run());
        clear.setOnClickListener(view -> background(() -> { DevLog.clear(); return load; }));
        dialog.setOnShowListener(shown -> load.run());
        dialog.show();
    }

    private static CharSequence render(String[] lines, boolean onlyProblems) {
        SpannableStringBuilder out = new SpannableStringBuilder();
        for (int n = 1; n < lines.length; n++) {
            String[] part = lines[n].split("\t", 4);
            if (part.length < 4) continue;
            boolean problem = part[1].equals("AVISO") || part[1].equals("ERRO") || part[1].equals("QUEDA");
            if (onlyProblems && !problem) continue;
            int start = out.length();
            out.append(part[0]).append("  ").append(part[1]).append("  ").append(part[2]);
            out.setSpan(new ForegroundColorSpan(color(part[1])), start, out.length(), 0);
            out.setSpan(new StyleSpan(Typeface.BOLD), start, out.length(), 0);
            out.append('\n').append(part[3]).append("\n\n");
        }
        if (out.length() == 0) out.append(onlyProblems ? "Nenhuma falha ou aviso." : "Nada registrado ainda.");
        return out;
    }

    private static int color(String level) {
        switch (level) {
            case "OK": return 0xff8de8b0;
            case "AVISO": return 0xffffcf8a;
            case "ERRO": return 0xffff9b9b;
            case "QUEDA": return 0xffff6f91;
            default: return 0xff8dd3e8;
        }
    }

    private interface Work { Runnable run(); }
    private static void background(Work work) {
        Thread worker = new Thread(() -> { Runnable done = work.run(); new Handler(Looper.getMainLooper()).post(done); }, "tonal-dev-log");
        worker.setPriority(Thread.MIN_PRIORITY);
        worker.start();
    }

    private static void export(Activity a) {
        background(() -> {
            byte[] report = DevLog.report();
            String name = DevLog.fileName();
            return () -> {
                if (a.isFinishing() || a.isDestroyed()) return;
                pending = report;
                try {
                    a.startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("text/plain")
                        .addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE, name), REQUEST);
                } catch (ActivityNotFoundException missing) {
                    pending = null;
                    toast(a, "Este aparelho não tem um seletor de arquivos para salvar o log.");
                }
            };
        });
    }

    /** The system sheet: the person picks the app; nothing is sent by Tonal. Long logs keep their summary and the end. */
    private static void share(Activity a) {
        background(() -> {
            String text = new String(DevLog.report(), StandardCharsets.UTF_8).replace("\uFEFF", "");
            final String body = text.length() <= 100000 ? text
                : text.substring(0, 20000) + "\n[… trecho do meio omitido; exporte o arquivo para ver tudo …]\n" + text.substring(text.length() - 79000);
            return () -> {
                if (a.isFinishing() || a.isDestroyed()) return;
                a.startActivity(Intent.createChooser(new Intent(Intent.ACTION_SEND).setType("text/plain")
                    .putExtra(Intent.EXTRA_SUBJECT, DevLog.fileName()).putExtra(Intent.EXTRA_TEXT, body), "Compartilhar log"));
            };
        });
    }

    static void result(Activity a, int request, int result, Intent data) {
        if (request != REQUEST) return;
        byte[] kept = pending;
        pending = null;
        if (result != Activity.RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        Context app = a.getApplicationContext();
        background(() -> {
            // The process may have been closed behind the picker: the log is still on disk.
            byte[] bytes = kept == null ? DevLog.report() : kept;
            boolean saved = false;
            if (bytes.length > 0)
                try (OutputStream out = app.getContentResolver().openOutputStream(uri, "wt")) {
                    if (out != null) { out.write(bytes); out.flush(); saved = true; }
                } catch (IOException | RuntimeException ignored) {}
            // Only an empty file made by the picker is removed; the person may have picked one of theirs.
            if (!saved)
                try (ParcelFileDescriptor file = app.getContentResolver().openFileDescriptor(uri, "r")) {
                    if (file != null && file.getStatSize() == 0) android.provider.DocumentsContract.deleteDocument(app.getContentResolver(), uri);
                } catch (Exception ignored) {}
            boolean ok = saved;
            DevLog.write(ok ? DevLog.INFO : DevLog.ERROR, "log", ok ? "Log exportado" : "Não foi possível salvar o log exportado");
            return () -> toast(app, ok ? "Log salvo." : "Não foi possível salvar o log. Escolha outra pasta e tente novamente.");
        });
    }

    private static void toast(Context context, String text) { Toast.makeText(context, text, Toast.LENGTH_LONG).show(); }
    private DevLogDialog() {}
}
