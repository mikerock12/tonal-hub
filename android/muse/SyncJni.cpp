// Backup no Google Drive: a mescla entre aparelhos usa o mesmo núcleo C++ do Windows (src/sync).
// Java exporta o backup v2, baixa os arquivos dos outros aparelhos e aplica/envia o que volta daqui.
#include <jni.h>

#include <exception>
#include <string>
#include <vector>

#include "sync/SyncBackup.hpp"

namespace {

constexpr jsize kMaxBytes = 64 * 1024 * 1024;
constexpr jsize kMaxRemotes = 32;

bool bytes(JNIEnv *e, jbyteArray a, std::string &out) {
    out.clear();
    if (!a) return true;
    const jsize n = e->GetArrayLength(a);
    if (n > kMaxBytes) return false;
    out.resize(static_cast<std::size_t>(n));
    if (n > 0) e->GetByteArrayRegion(a, 0, n, reinterpret_cast<jbyte *>(out.data()));
    return true;
}

std::string utf8(JNIEnv *e, jstring s) {
    if (!s) return {};
    const char *chars = e->GetStringUTFChars(s, nullptr);  // módulo, origem e epoch são ASCII
    std::string out = chars ? chars : "";
    if (chars) e->ReleaseStringUTFChars(s, chars);
    return out;
}

jbyteArray array(JNIEnv *e, const std::string &s) {
    jbyteArray out = e->NewByteArray(static_cast<jsize>(s.size()));
    if (out && !s.empty()) e->SetByteArrayRegion(out, 0, static_cast<jsize>(s.size()), reinterpret_cast<const jbyte *>(s.data()));
    return out;
}

}  // namespace

// Devolve {erro, historyEpoch, envio, backup mesclado (vazio sem restauração)} em UTF-8;
// stats = {ok, restore, devices, rejected, added, changed, removed, conflicts}.
extern "C" JNIEXPORT jobjectArray JNICALL Java_app_tonal_android_DriveSync_synchronize(
    JNIEnv *e, jclass, jstring module, jstring origin, jlong wallMs, jbyteArray local, jbyteArray base,
    jstring lastHistoryEpoch, jobjectArray remotes, jlongArray stats) {
    tonal::sync::SyncReport report;
    try {
        tonal::sync::SyncRequest request;
        request.module = utf8(e, module);
        request.origin = utf8(e, origin);
        request.wallMs = wallMs;
        request.lastHistoryEpoch = utf8(e, lastHistoryEpoch);
        if (!bytes(e, local, request.localBackup) || !bytes(e, base, request.base)) {
            report.error = "backup maior que o limite";
        } else {
            const jsize n = remotes ? e->GetArrayLength(remotes) : 0;
            for (jsize i = 0; i < n && i < kMaxRemotes; ++i) {
                auto item = static_cast<jbyteArray>(e->GetObjectArrayElement(remotes, i));
                std::string text;
                if (!bytes(e, item, text)) text = "grande demais";  // vira arquivo rejeitado
                request.remotes.push_back(std::move(text));
                if (item) e->DeleteLocalRef(item);
            }
            report = tonal::sync::synchronize(request);
        }
    } catch (const std::exception &error) {
        report = {};
        report.error = error.what();
    }
    if (stats && e->GetArrayLength(stats) >= 8) {
        const jlong values[8] = {report.ok, report.restore, jlong(report.devices), jlong(report.rejected),
                                 jlong(report.added), jlong(report.changed), jlong(report.removed), jlong(report.conflicts)};
        e->SetLongArrayRegion(stats, 0, 8, values);
    }
    jclass bytesClass = e->FindClass("[B");
    jobjectArray out = e->NewObjectArray(4, bytesClass, nullptr);
    const std::string *parts[4] = {&report.error, &report.historyEpoch, &report.upload, &report.backup};
    for (jsize i = 0; i < 4; ++i) {
        jbyteArray value = array(e, *parts[i]);
        e->SetObjectArrayElement(out, i, value);
        if (value) e->DeleteLocalRef(value);
    }
    e->DeleteLocalRef(bytesClass);
    return out;
}
