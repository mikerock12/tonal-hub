// Log de sistema (Logs dev) no Android: um diário por processo (Tonalify e IndieTonal rodam em
// processos separados). Textos passam como bytes UTF-8: NewStringUTF não aceita emoji.
#include "diagnostics/DevLog.hpp"

#include <jni.h>
#include <string>

namespace td = tonal::diagnostics;

namespace {
td::Journal &journal() {
    // Nunca destruído: o processo Android termina sem encerrar a biblioteca.
    static auto *instance = new td::Journal;
    return *instance;
}

std::string text(JNIEnv *env, jbyteArray value) {
    if (!value)
        return {};
    std::string out(std::size_t(env->GetArrayLength(value)), '\0');
    env->GetByteArrayRegion(value, 0, jsize(out.size()), reinterpret_cast<jbyte *>(out.data()));
    return out;
}

jbyteArray bytes(JNIEnv *env, const std::string &value) {
    const auto out = env->NewByteArray(jsize(value.size()));
    if (out)
        env->SetByteArrayRegion(out, 0, jsize(value.size()), reinterpret_cast<const jbyte *>(value.data()));
    return out;
}

td::Level levelOf(jint level, const std::string &value) {
    return level < 0 || level > 4 ? td::guessLevel(value) : td::Level(level);
}
}

extern "C" {
JNIEXPORT jint JNICALL Java_app_tonal_android_DevLogNative_open(JNIEnv *env, jclass, jbyteArray directory, jbyteArray title) {
    bool unexpected = false;
    if (!journal().open(text(env, directory), text(env, title), &unexpected))
        return -1;
    return unexpected ? 1 : 0;
}
JNIEXPORT void JNICALL Java_app_tonal_android_DevLogNative_add(JNIEnv *env, jclass, jint level, jbyteArray area, jbyteArray value, jboolean now) {
    const auto message = text(env, value);
    if (now)
        journal().addNow(levelOf(level, message), text(env, area), message);
    else
        journal().add(levelOf(level, message), text(env, area), message);
}
JNIEXPORT void JNICALL Java_app_tonal_android_DevLogNative_watch(JNIEnv *, jclass, jboolean enabled) { journal().watch(enabled); }
JNIEXPORT void JNICALL Java_app_tonal_android_DevLogNative_beat(JNIEnv *, jclass) { journal().beat(); }
JNIEXPORT void JNICALL Java_app_tonal_android_DevLogNative_health(JNIEnv *, jclass, jboolean playing, jlong underruns) { journal().health(playing, underruns); }
JNIEXPORT void JNICALL Java_app_tonal_android_DevLogNative_clear(JNIEnv *, jclass) { journal().clear(); }
// Primeira linha: "1" ou "0" (tudo bem) e o resultado; depois "hora\tnível\tárea\ttexto", do mais novo ao mais antigo.
JNIEXPORT jbyteArray JNICALL Java_app_tonal_android_DevLogNative_view(JNIEnv *env, jclass, jint offset, jint limit) {
    const auto all = journal().read();
    const auto summary = td::summarize(all);
    std::string out = std::string(summary.healthy() ? "1" : "0") + td::headline(summary) + "\n";
    int count = 0;
    for (auto it = all.rbegin(); it != all.rend() && count < limit; ++it, ++count)
        out += td::localTime(it->atMs, offset) + "\t" + td::levelName(it->level) + "\t" + it->area + "\t" + it->text + "\n";
    return bytes(env, out);
}
JNIEXPORT jbyteArray JNICALL Java_app_tonal_android_DevLogNative_report(JNIEnv *env, jclass, jbyteArray app, jbyteArray system, jint offset, jlong now) {
    return bytes(env, td::toText({text(env, app), text(env, system), offset, now}, journal().read()));
}
JNIEXPORT jbyteArray JNICALL Java_app_tonal_android_DevLogNative_fileName(JNIEnv *env, jclass, jbyteArray app, jint offset, jlong now) {
    return bytes(env, td::fileName(text(env, app), now, offset));
}
}
