// Ponte JNI do motor de letras e traduções (src/lyrics) para o Android.
// Texto sempre cruza a fronteira como byte[] UTF-8: as funções *StringUTF* do JNI usam
// UTF-8 modificado e corromperiam emojis e caracteres fora do plano básico das letras.
// Máquinas de estado vivem em handles (new/free) e a plataforma executa os pedidos HTTP.
#include <algorithm>
#include "lyrics/LyricsEngine.hpp"

#include <jni.h>
#include <memory>
#include <string>

using namespace tonal::lyrics::engine;
namespace json = tonal::lyrics::json;

namespace {

std::string fromBytes(JNIEnv *env, jbyteArray value) {
    if (!value) return {};
    const jsize length = env->GetArrayLength(value);
    if (length <= 0) return {};
    std::string out(static_cast<std::size_t>(length), '\0');
    env->GetByteArrayRegion(value, 0, length, reinterpret_cast<jbyte *>(out.data()));
    return out;
}

jbyteArray toBytes(JNIEnv *env, const std::string &value) {
    jbyteArray out = env->NewByteArray(static_cast<jsize>(value.size()));
    if (!out) return nullptr;
    if (!value.empty()) env->SetByteArrayRegion(out, 0, static_cast<jsize>(value.size()), reinterpret_cast<const jbyte *>(value.data()));
    return out;
}

std::string requestJson(const std::optional<HttpRequest> &r) {
    if (!r) return {};
    json::Value v = json::Value::object();
    json::Value headers = json::Value::array();
    for (const auto &[k, h] : r->headers) headers.push(json::Value::array().push(json::Value::of(k)).push(json::Value::of(h)));
    v.set("providerId", json::Value::of(r->providerId)).set("method", json::Value::of(r->method)).set("url", json::Value::of(r->url))
        .set("headers", headers).set("body", json::Value::of(r->body)).set("timeoutMs", json::Value::of(r->timeoutMs))
        .set("delayBeforeMs", json::Value::of(r->delayBeforeMs));
    return json::serialize(v);
}

std::vector<Line> linesFrom(const json::Value &v) {
    std::vector<Line> lines;
    for (std::size_t i = 0; i < v.size() && i < kMaxLines; ++i) {
        Line l;
        l.id = v.at(i)["id"].str("L" + std::to_string(i + 1));
        l.text = v.at(i)["text"].str();
        l.startMs = static_cast<int>(v.at(i)["time"].num(-1));
        lines.push_back(std::move(l));
    }
    return lines;
}

struct ChainHolder {
    RightsPolicy rights;
    std::unique_ptr<TranslationChain> chain;
};

} // namespace

extern "C" {

JNIEXPORT jbyteArray JNICALL Java_app_tonal_android_LyricsNative_dispatch(JNIEnv *env, jclass, jbyteArray op, jbyteArray args) {
    return toBytes(env, dispatch(fromBytes(env, op), fromBytes(env, args)));
}

// ------------------------------------------------------------------ busca de letra
JNIEXPORT jlong JNICALL Java_app_tonal_android_LyricsNative_lookupNew(JNIEnv *env, jclass, jbyteArray args) {
    const auto parsed = json::parse(fromBytes(env, args));
    if (!parsed) return 0;
    const json::Value &a = *parsed;
    TrackIdentity t;
    t.title = a["title"].str();
    t.artist = a["artist"].str();
    t.album = a["album"].str();
    t.isrc = a["isrc"].str();
    t.releaseDate = a["releaseDate"].str();
    t.durationMs = static_cast<int>(a["durationMs"].num());
    const json::Value &credits = a["artists"];
    for (std::size_t i = 0; i < credits.size() && i < 16; ++i) t.artists.push_back(credits.at(i).str());
    LookupConfig config;
    config.lrclib = a["lrclib"].flag(true);
    config.unison = a["unison"].flag(true);
    config.netease = a["netease"].flag(true);
    config.qqmusic = a["qqmusic"].flag(true);
    config.karalyr = a["karalyr"].flag(true);
    config.legacy = a["legacy"].flag(true);
    config.userAgent = a["userAgent"].str(config.userAgent);
    const AliasTable aliases = parseAliasTable(a["aliases"].isObject() ? json::serialize(a["aliases"]) : std::string());
    return reinterpret_cast<jlong>(new LyricsLookup(std::move(t), aliases, config));
}

JNIEXPORT jbyteArray JNICALL Java_app_tonal_android_LyricsNative_lookupNext(JNIEnv *env, jclass, jlong handle) {
    if (!handle) return nullptr;
    return toBytes(env, requestJson(reinterpret_cast<LyricsLookup *>(handle)->next()));
}

JNIEXPORT void JNICALL Java_app_tonal_android_LyricsNative_lookupConsume(JNIEnv *env, jclass, jlong handle, jint status, jbyteArray retryAfter, jbyteArray body) {
    if (handle) reinterpret_cast<LyricsLookup *>(handle)->consume(status, fromBytes(env, retryAfter), fromBytes(env, body));
}

JNIEXPORT void JNICALL Java_app_tonal_android_LyricsNative_lookupLegacy(JNIEnv *env, jclass, jlong handle, jbyteArray resultJson) {
    if (!handle) return;
    const auto parsed = json::parse(fromBytes(env, resultJson));
    const json::Value r = parsed ? *parsed : json::Value::object();
    reinterpret_cast<LyricsLookup *>(handle)->consumeLegacy(r["found"].flag(), r["instrumental"].flag(), r["providerId"].str(), r["providerLabel"].str(),
                                                            r["synced"].str(), r["plain"].str(), r["networkError"].flag());
}

JNIEXPORT jbyteArray JNICALL Java_app_tonal_android_LyricsNative_lookupResult(JNIEnv *env, jclass, jlong handle) {
    if (!handle) return nullptr;
    const auto *lookup = reinterpret_cast<LyricsLookup *>(handle);
    const LookupResult &r = lookup->result();
    json::Value v = json::Value::object();
    json::Value attempts = json::Value::array();
    for (const auto &a : r.attempts) attempts.push(json::Value::of(a));
    v.set("done", json::Value::of(lookup->done())).set("found", json::Value::of(r.found)).set("instrumental", json::Value::of(r.instrumental))
        .set("synced", json::Value::of(r.synced)).set("providerId", json::Value::of(r.providerId)).set("providerLabel", json::Value::of(r.providerLabel))
        .set("sourceKind", json::Value::of(r.sourceKind)).set("text", json::Value::of(r.text)).set("matchedTitle", json::Value::of(r.matchedTitle))
        .set("matchedArtist", json::Value::of(r.matchedArtist)).set("matchedAlbum", json::Value::of(r.matchedAlbum))
        .set("matchedDurationMs", json::Value::of(r.matchedDurationMs)).set("score", json::Value::of(r.score)).set("status", json::Value::of(r.status))
        .set("detail", json::Value::of(r.detail)).set("retryAfterMs", json::Value::of(r.retryAfterMs)).set("attempts", attempts)
        .set("sourceUrl", json::Value::of(r.sourceUrl)).set("contributor", json::Value::of(r.contributor))
        .set("contributorUrl", json::Value::of(r.contributorUrl)).set("matchedBy", json::Value::of(r.matchedBy))
        .set("attribution", json::Value::of(attributionText(r)));
    return toBytes(env, json::serialize(v));
}

JNIEXPORT void JNICALL Java_app_tonal_android_LyricsNative_lookupExpire(JNIEnv *env, jclass, jlong handle, jbyteArray why) {
    if (handle) reinterpret_cast<LyricsLookup *>(handle)->expire(fromBytes(env, why));
}

JNIEXPORT void JNICALL Java_app_tonal_android_LyricsNative_lookupFree(JNIEnv *, jclass, jlong handle) {
    delete reinterpret_cast<LyricsLookup *>(handle);
}

// ------------------------------------------------------------------ tradução
JNIEXPORT jlong JNICALL Java_app_tonal_android_LyricsNative_chainNew(JNIEnv *env, jclass, jbyteArray args) {
    const auto parsed = json::parse(fromBytes(env, args));
    if (!parsed) return 0;
    const json::Value &a = *parsed;
    auto holder = std::make_unique<ChainHolder>();
    ChainConfig config;
    config.manualProvider = a["manualProvider"].str();
    config.userAgent = a["userAgent"].str(config.userAgent);
    config.target = a["target"].str(std::string(kDefaultTarget));
    config.title = a["title"].str();
    config.artist = a["artist"].str();
    config.budgetMs = static_cast<int>(a["budgetMs"].num(10000));
    config.myMemoryCharsLeft = static_cast<std::size_t>(std::max(0.0, a["myMemoryCharsLeft"].num(5000)));
    const json::Value &providers = a["providers"];
    for (std::size_t i = 0; i < providers.size() && i < 16; ++i) {
        const json::Value &p = providers.at(i);
        config.providers.push_back({p["id"].str(), p["enabled"].flag(true)});
    }
    if (a["rights"].isObject()) {
        holder->rights.translationAllowed = a["rights"]["translationAllowed"].flag(true);
        holder->rights.thirdPartyProcessingAllowed = a["rights"]["thirdPartyProcessingAllowed"].flag(true);
        config.sourceRights = &holder->rights;
    }
    holder->chain = std::make_unique<TranslationChain>(linesFrom(a["lines"]), std::move(config));
    return reinterpret_cast<jlong>(holder.release());
}

JNIEXPORT jbyteArray JNICALL Java_app_tonal_android_LyricsNative_chainNext(JNIEnv *env, jclass, jlong handle, jlong elapsedMs) {
    if (!handle) return nullptr;
    return toBytes(env, requestJson(reinterpret_cast<ChainHolder *>(handle)->chain->next(elapsedMs)));
}

JNIEXPORT jbyteArray JNICALL Java_app_tonal_android_LyricsNative_chainConsume(JNIEnv *env, jclass, jlong handle, jint status, jbyteArray retryAfter, jbyteArray body) {
    if (!handle) return nullptr;
    auto &chain = *reinterpret_cast<ChainHolder *>(handle)->chain;
    const std::string provider = chain.currentProvider();
    chain.consume(status, fromBytes(env, retryAfter), fromBytes(env, body));
    const HttpOutcome o = chain.lastOutcome();
    json::Value v = json::Value::object();
    v.set("provider", json::Value::of(provider)).set("outcome", json::Value::of(std::string(outcomeId(o.kind))))
        .set("retryAfterMs", json::Value::of(o.retryAfterMs));
    return toBytes(env, json::serialize(v));
}

JNIEXPORT jbyteArray JNICALL Java_app_tonal_android_LyricsNative_chainResult(JNIEnv *env, jclass, jlong handle) {
    if (!handle) return nullptr;
    auto &chain = *reinterpret_cast<ChainHolder *>(handle)->chain;
    return toBytes(env, chain.done() ? serializeTranslation(chain.result()) : std::string());
}

JNIEXPORT void JNICALL Java_app_tonal_android_LyricsNative_chainFree(JNIEnv *, jclass, jlong handle) {
    delete reinterpret_cast<ChainHolder *>(handle);
}

} // extern "C"
