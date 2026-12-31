#include "playback/PlaybackMemory.hpp"

#include <jni.h>
#include <string>

namespace {

std::string fromJString(JNIEnv *env, jstring value) {
    if (!value) return {};
    const jsize length = env->GetStringUTFLength(value);
    if (length <= 0) return {};
    const char *chars = env->GetStringUTFChars(value, nullptr);
    if (!chars) return {};
    std::string out(chars, static_cast<std::size_t>(length));
    env->ReleaseStringUTFChars(value, chars);
    return out;
}

jstring toJString(JNIEnv *env, const std::string &value) {
    return env->NewStringUTF(value.c_str());
}

}  // namespace

extern "C" {

JNIEXPORT jstring JNICALL Java_app_tonal_android_PlaybackMemoryNative_normalizeJson(
    JNIEnv *env, jclass, jstring rawJson) {
    const std::string raw = fromJString(env, rawJson);
    const auto parsed = tonal::playback::parsePlaybackMemory(raw);
    if (!parsed) return toJString(env, {});
    return toJString(env, tonal::playback::serializePlaybackMemory(*parsed));
}

JNIEXPORT jstring JNICALL Java_app_tonal_android_PlaybackMemoryNative_restoreCommand(
    JNIEnv *env, jclass, jstring rawJson) {
    const std::string raw = fromJString(env, rawJson);
    const auto parsed = tonal::playback::parsePlaybackMemory(raw);
    if (!parsed) return toJString(env, {});
    return toJString(env, tonal::playback::androidRestoreCommand(*parsed));
}

JNIEXPORT jboolean JNICALL Java_app_tonal_android_PlaybackMemoryNative_shouldPreserve(
    JNIEnv *, jclass, jboolean restoredPending, jboolean remotePlaying) {
    return tonal::playback::shouldPreserveRestoredState(restoredPending != JNI_FALSE,
                                                        remotePlaying != JNI_FALSE)
               ? JNI_TRUE
               : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_app_tonal_android_PlaybackMemoryNative_windowBlocksEditing(
    JNIEnv *, jclass, jboolean deviceQueueKnown, jboolean windowPartial) {
    return tonal::playback::spotifyWindowBlocksEditing(deviceQueueKnown != JNI_FALSE,
                                                       windowPartial != JNI_FALSE)
               ? JNI_TRUE
               : JNI_FALSE;
}

JNIEXPORT jstring JNICALL Java_app_tonal_android_PlaybackMemoryNative_mergeJson(
    JNIEnv *env, jclass, jstring savedJson, jstring freshJson, jint origin) {
    const auto fresh = tonal::playback::parsePlaybackMemory(fromJString(env, freshJson));
    if (!fresh) return toJString(env, {});
    const auto kind = origin == 1   ? tonal::playback::QueueOrigin::Known
                      : origin == 2 ? tonal::playback::QueueOrigin::Advance
                                    : tonal::playback::QueueOrigin::Unknown;
    const auto merged = tonal::playback::mergePlaybackMemory(
        tonal::playback::parsePlaybackMemory(fromJString(env, savedJson)), *fresh, kind);
    return toJString(env, tonal::playback::serializePlaybackMemory(merged));
}

}  // extern "C"
