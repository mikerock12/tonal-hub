// 0.20.0: exportação TXT/CSV de playlists e teto da fila, no mesmo núcleo C++ do Windows.
// Java só lê as faixas do catálogo/biblioteca e grava os bytes devolvidos no arquivo escolhido.
#include <jni.h>

#include <stdexcept>
#include <string>
#include <vector>

#include "playback/QueueLimit.hpp"
#include "playlist/PlaylistDetails.hpp"
#include "playlist/PlaylistExport.hpp"

namespace {
namespace ex = tonal::playlist::exporting;
namespace pb = tonal::playback;

constexpr std::size_t kTrackFields = 9;

std::string utf8(JNIEnv *e, jstring s) {
    if (!s)
        return {};
    if (e->GetStringLength(s) > 64 * 1024)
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

std::vector<std::string> list(JNIEnv *e, jobjectArray a, std::size_t maxItems) {
    std::vector<std::string> out;
    if (!a)
        return out;
    const jsize n = e->GetArrayLength(a);
    if (std::size_t(n) > maxItems)
        throw std::length_error("Playlist grande demais para exportar");
    out.reserve(std::size_t(n));
    for (jsize i = 0; i < n; ++i) {
        auto s = static_cast<jstring>(e->GetObjectArrayElement(a, i));
        out.push_back(utf8(e, s));
        if (s)
            e->DeleteLocalRef(s);
    }
    return out;
}

std::vector<std::string> split(const std::string &s) {
    std::vector<std::string> out;
    std::size_t start = 0;
    for (std::size_t p; (p = s.find('\x1f', start)) != std::string::npos; start = p + 1)
        out.push_back(s.substr(start, p - start));
    out.push_back(s.substr(start));
    return out;
}

void fail(JNIEnv *e, const std::exception &x) {
    auto cls = e->FindClass("java/lang/IllegalArgumentException");
    e->ThrowNew(cls, x.what());
    e->DeleteLocalRef(cls);
}
} // namespace

extern "C" JNIEXPORT jint JNICALL Java_app_tonal_android_PlaylistNative_queueMax(JNIEnv *, jclass) {
    return pb::kQueueMaxEntries;
}

extern "C" JNIEXPORT jintArray JNICALL Java_app_tonal_android_PlaylistNative_queueFit(JNIEnv *e, jclass, jint current, jint requested) {
    const auto fit = pb::fitQueue(current, requested);
    const jint values[3]{fit.accepted, fit.rejected, fit.free};
    auto out = e->NewIntArray(3);
    e->SetIntArrayRegion(out, 0, 3, values);
    return out;
}

extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_PlaylistNative_queueLimitMessage(JNIEnv *e, jclass, jint added, jint requested) {
    return text(e, pb::queueLimitMessage(added, requested));
}

extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_PlaylistNative_queueAddedMessage(JNIEnv *e, jclass, jint added) {
    return text(e, pb::queueAddedMessage(added));
}

// header: nome, descrição, dono, origem, uri, visibilidade, completa ("1"/"0").
// tracks: 9 campos por faixa: título, artistas (separados por U+001F), álbum, lançamento,
// adicionada em, uri, origem, duração em ms, explícita ("1"/"0").
extern "C" JNIEXPORT jbyteArray JNICALL Java_app_tonal_android_PlaylistNative_export(
    JNIEnv *e, jclass, jobjectArray header, jobjectArray tracks, jboolean csv, jchar separator, jboolean bom, jstring exportedAt) {
    try {
        const auto h = list(e, header, 7);
        if (h.size() != 7)
            throw std::invalid_argument("Cabeçalho da playlist incompleto");
        const auto t = list(e, tracks, ex::kMaxTracksPerPlaylist * kTrackFields);
        if (t.size() % kTrackFields != 0)
            throw std::invalid_argument("Campos de faixa incompletos");
        ex::Playlist p{h[0], h[1], h[2], h[3], h[4], h[5], {}, h[6] == "1"};
        p.tracks.reserve(t.size() / kTrackFields);
        for (std::size_t i = 0; i < t.size(); i += kTrackFields) {
            ex::Track track;
            track.title = t[i];
            for (auto &artist : split(t[i + 1]))
                if (!artist.empty())
                    track.artists.push_back(std::move(artist));
            track.album = t[i + 2];
            track.releaseDate = t[i + 3];
            track.addedAt = t[i + 4];
            track.uri = t[i + 5];
            track.provider = t[i + 6];
            try {
                track.durationMs = t[i + 7].empty() ? -1 : std::stoll(t[i + 7]);
            } catch (const std::exception &) {
                track.durationMs = -1;
            }
            track.explicitContent = t[i + 8] == "1";
            p.tracks.push_back(std::move(track));
        }
        const auto out = csv ? ex::toCsv(p, separator == u';' ? ';' : ',', bom == JNI_TRUE)
                             : ex::toText(p, utf8(e, exportedAt));
        auto bytes = e->NewByteArray(jsize(out.size()));
        e->SetByteArrayRegion(bytes, 0, jsize(out.size()), reinterpret_cast<const jbyte *>(out.data()));
        return bytes;
    } catch (const std::exception &x) {
        fail(e, x);
        return nullptr;
    }
}

extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_PlaylistNative_fileName(JNIEnv *e, jclass, jstring name, jboolean csv) {
    try {
        return text(e, ex::fileName(utf8(e, name), csv ? ex::Format::Csv : ex::Format::Text));
    } catch (const std::exception &x) {
        fail(e, x);
        return nullptr;
    }
}

// Nome e descrição de playlist limpos para o PUT /playlists/{id}: {nome, descrição, descrição exibida}.
extern "C" JNIEXPORT jobjectArray JNICALL Java_app_tonal_android_PlaylistNative_cleanDetails(JNIEnv *e, jclass, jstring name, jstring description) {
    namespace dt = tonal::playlist::details;
    try {
        const std::string desc = utf8(e, description);
        const std::string values[3] = {dt::cleanLine(utf8(e, name), dt::kNameMax), dt::cleanLine(desc, dt::kDescriptionMax),
                                       dt::displayText(desc)};
        jclass cls = e->FindClass("java/lang/String");
        jobjectArray out = e->NewObjectArray(3, cls, nullptr);
        for (jsize i = 0; i < 3; ++i) {
            jstring value = text(e, values[i]);
            e->SetObjectArrayElement(out, i, value);
            e->DeleteLocalRef(value);
        }
        e->DeleteLocalRef(cls);
        return out;
    } catch (const std::exception &x) {
        fail(e, x);
        return nullptr;
    }
}
