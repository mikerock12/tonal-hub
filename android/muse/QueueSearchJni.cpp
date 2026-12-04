// 0.22.0: pesquisa da fila no Android, no mesmo índice C++ do Windows (src/queue/QueueSearch).
// Java guarda só o handle; a dobra de acentos, os nomes de países e a busca ficam no núcleo.
#include <jni.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "queue/QueueSearch.hpp"

namespace {
namespace q = tonal::queue;

constexpr jsize kMaxRows = 1000;

std::string utf8(JNIEnv *e, jstring s) {
    if (!s)
        return {};
    if (e->GetStringLength(s) > 4096)
        throw std::length_error("Campo grande demais");
    // String.getBytes("UTF-8") dá UTF-8 padrão (o "modified UTF-8" do JNI muda emoji e U+0000).
    auto cls = e->FindClass("java/lang/String");
    auto method = e->GetMethodID(cls, "getBytes", "(Ljava/lang/String;)[B");
    auto charset = e->NewStringUTF("UTF-8");
    auto bytes = static_cast<jbyteArray>(e->CallObjectMethod(s, method, charset));
    const jsize n = bytes ? e->GetArrayLength(bytes) : 0;
    std::string out(static_cast<std::size_t>(n), '\0');
    if (n > 0)
        e->GetByteArrayRegion(bytes, 0, n, reinterpret_cast<jbyte *>(out.data()));
    if (bytes)
        e->DeleteLocalRef(bytes);
    e->DeleteLocalRef(charset);
    e->DeleteLocalRef(cls);
    return out;
}

jstring text(JNIEnv *e, const std::string &s) {
    auto cls = e->FindClass("java/lang/String");
    auto ctor = e->GetMethodID(cls, "<init>", "([BLjava/lang/String;)V");
    auto b = e->NewByteArray(jsize(s.size()));
    e->SetByteArrayRegion(b, 0, jsize(s.size()), reinterpret_cast<const jbyte *>(s.data()));
    auto charset = e->NewStringUTF("UTF-8");
    auto result = static_cast<jstring>(e->NewObject(cls, ctor, b, charset));
    e->DeleteLocalRef(b);
    e->DeleteLocalRef(charset);
    e->DeleteLocalRef(cls);
    return result;
}

std::string at(JNIEnv *e, jobjectArray a, jsize i) {
    if (!a || i >= e->GetArrayLength(a))
        return {};
    auto s = static_cast<jstring>(e->GetObjectArrayElement(a, i));
    std::string out = utf8(e, s);
    if (s)
        e->DeleteLocalRef(s);
    return out;
}

void fail(JNIEnv *e, const char *message) {
    auto cls = e->FindClass("java/lang/IllegalArgumentException");
    if (cls)
        e->ThrowNew(cls, message);
}

q::SearchIndex *index(jlong handle) { return reinterpret_cast<q::SearchIndex *>(handle); }
} // namespace

extern "C" JNIEXPORT jlong JNICALL Java_app_tonal_android_QueueSearchNative_create(JNIEnv *, jclass) {
    return reinterpret_cast<jlong>(new q::SearchIndex());
}

extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_QueueSearchNative_destroy(JNIEnv *, jclass, jlong handle) {
    delete index(handle);
}

extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_QueueSearchNative_reset(
    JNIEnv *e, jclass, jlong handle, jobjectArray titles, jobjectArray artists, jobjectArray albums, jobjectArray genres,
    jobjectArray cities, jobjectArray countries) {
    if (!handle || !titles)
        return;
    try {
        const jsize n = e->GetArrayLength(titles);
        if (n > kMaxRows)
            throw std::length_error("Fila grande demais para pesquisar");
        std::vector<q::SearchEntry> rows;
        rows.reserve(std::size_t(n));
        for (jsize i = 0; i < n; ++i)
            rows.push_back({at(e, titles, i), at(e, artists, i), at(e, albums, i), at(e, genres, i), at(e, cities, i),
                            at(e, countries, i)});
        index(handle)->reset(rows);
    } catch (const std::exception &error) {
        fail(e, error.what());
    }
}

// {index0, fields0, index1, fields1, ...} na ordem da fila.
extern "C" JNIEXPORT jintArray JNICALL Java_app_tonal_android_QueueSearchNative_search(JNIEnv *e, jclass, jlong handle,
                                                                                      jstring query, jint limit) {
    std::vector<jint> flat;
    if (handle) {
        try {
            const auto hits = index(handle)->search(utf8(e, query), std::size_t(limit > 0 ? limit : 500));
            flat.reserve(hits.size() * 2);
            for (const auto &h : hits) {
                flat.push_back(h.index);
                flat.push_back(h.fields);
            }
        } catch (const std::exception &error) {
            fail(e, error.what());
            return nullptr;
        }
    }
    auto out = e->NewIntArray(jsize(flat.size()));
    if (out && !flat.empty())
        e->SetIntArrayRegion(out, 0, jsize(flat.size()), flat.data());
    return out;
}

extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_QueueSearchNative_countryName(JNIEnv *e, jclass,
                                                                                         jstring codeOrName) {
    try {
        return text(e, q::countryNamePt(utf8(e, codeOrName)));
    } catch (const std::exception &error) {
        fail(e, error.what());
        return nullptr;
    }
}

extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_QueueSearchNative_fold(JNIEnv *e, jclass, jstring value) {
    try {
        return text(e, q::fold(utf8(e, value)));
    } catch (const std::exception &error) {
        fail(e, error.what());
        return nullptr;
    }
}
