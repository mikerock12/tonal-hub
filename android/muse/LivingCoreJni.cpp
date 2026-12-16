// Ponte JNI dos núcleos compartilhados Living Sound 3D (TH-DATA-001, TH-FX-001/002/003).
// Reutiliza exatamente o mesmo C++20 do Windows em libtonal_muse.so.
#include <jni.h>
#include "companion/GenreNormalizer.hpp"
#include "visual/LivingSceneEngine.hpp"
#include "visual/Virada.hpp"
#include "visual/ChristmasFlight.hpp"
#include <algorithm>
#include <string>
#include <vector>

using tonal::visual::LivingSceneEngine;
using tonal::visual::LivingSettings;
using tonal::visual::QualityProfile;

namespace {
LivingSceneEngine *engine(jlong handle) { return reinterpret_cast<LivingSceneEngine *>(handle); }
std::string jstr(JNIEnv *env, jstring s) {
  if (!s) return {};
  const char *p = env->GetStringUTFChars(s, nullptr);
  if (!p) return {};
  std::string out(p);
  env->ReleaseStringUTFChars(s, p);
  return out;
}
} // namespace

extern "C" JNIEXPORT jint JNICALL Java_app_tonal_android_LivingNative_christmasFrame(
    JNIEnv *env, jclass, jfloatArray dest, jint ms, jint w, jint h) {
  float data[tonal::christmas::capacity];
  if (!dest || env->GetArrayLength(dest)<tonal::christmas::capacity) return 0;
  int n=tonal::christmas::frame(data,ms,float(w),float(h));
  if (n) env->SetFloatArrayRegion(dest,0,n,data);
  return n;
}

extern "C" JNIEXPORT jboolean JNICALL Java_app_tonal_android_LivingNative_viradaFrame(
    JNIEnv *env, jclass, jfloatArray dest, jint ms, jint year, jint w, jint h, jboolean particles) {
  float f[tonal::virada::capacity];
  if (!dest || env->GetArrayLength(dest)<tonal::virada::capacity) return JNI_FALSE;
  const int n=tonal::virada::frame(f,ms,year,float(w),float(h),particles);
  if (!n) return JNI_FALSE;
  env->SetFloatArrayRegion(dest,0,n,f);
  return JNI_TRUE;
}

// --- TH-DATA-001: Normalização canônica de gêneros ---
extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_LivingNative_normalizeGenreString(
    JNIEnv *env, jclass, jstring raw, jstring source, jstring scope) {
  auto res = tonal::data::normalizeGenreString(jstr(env, raw), jstr(env, source), jstr(env, scope));
  return env->NewStringUTF(res.legacyString.c_str());
}

extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_LivingNative_extractMusicBrainzGenres(
    JNIEnv *env, jclass, jobjectArray genreNames, jintArray genreCounts, jobjectArray tagNames, jintArray tagCounts) {
  auto unpack = [&](jobjectArray names, jintArray counts) {
    std::vector<tonal::data::MusicBrainzTag> out;
    if (!names || !counts) return out;
    const jsize n = std::min(env->GetArrayLength(names), env->GetArrayLength(counts));
    std::vector<jint> c(static_cast<size_t>(n));
    env->GetIntArrayRegion(counts, 0, n, c.data());
    out.reserve(static_cast<size_t>(n));
    for (jsize i = 0; i < n; ++i) {
      auto s = static_cast<jstring>(env->GetObjectArrayElement(names, i));
      out.push_back({jstr(env, s), int(c[static_cast<size_t>(i)])});
      if (s) env->DeleteLocalRef(s);
    }
    return out;
  };
  auto res = tonal::data::extractMusicBrainzGenres(unpack(genreNames, genreCounts), unpack(tagNames, tagCounts), 4);
  return env->NewStringUTF(res.legacyString.c_str());
}

// --- TH-FX-001/002/003: LivingSceneEngine ---
extern "C" JNIEXPORT jlong JNICALL Java_app_tonal_android_LivingNative_createScene(JNIEnv *, jclass, jint seed) {
  try { return reinterpret_cast<jlong>(new LivingSceneEngine(uint32_t(seed))); } catch (...) { return 0; }
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_LivingNative_destroyScene(JNIEnv *, jclass, jlong handle) {
  delete engine(handle);
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_LivingNative_setTheme(JNIEnv *env, jclass, jlong handle, jstring themeId) {
  if (handle) engine(handle)->setTheme(jstr(env, themeId));
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_LivingNative_setLyricMode(
    JNIEnv *env, jclass, jlong handle, jstring mode, jstring themeId) {
  if (handle) engine(handle)->setLyricMode(jstr(env, mode), jstr(env, themeId));
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_LivingNative_configure(
    JNIEnv *, jclass, jlong handle, jint profile, jint imageQuality, jfloat effectScale, jint maxFps,
    jboolean decorativePaused, jboolean reduceMotion, jboolean particlesEnabled, jfloat particleDensity,
    jboolean touchInteraction, jboolean parallaxEnabled, jboolean gyroEnabled, jboolean musicReactiveLights,
    jfloat lightIntensity, jint lightPattern, jboolean santaEnabled, jfloat santaScale, jboolean santaReactive,
    jboolean glowAndShadows, jboolean trackTransitions, jboolean batterySaverRespect, jint visualOffsetMs, jboolean themeDecorations) {
  if (!handle) return;
  LivingSettings s;
  s.profile = QualityProfile(std::clamp<int>(profile, 0, 5));
  s.imageQuality = std::clamp<int>(imageQuality, 0, 3);
  s.effectScale = effectScale;
  s.maxFps = maxFps;
  s.decorativePaused = decorativePaused == JNI_TRUE;
  s.reduceMotion = reduceMotion == JNI_TRUE;
  s.particlesEnabled = particlesEnabled == JNI_TRUE;
  s.particleDensity = particleDensity;
  s.touchInteraction = touchInteraction == JNI_TRUE;
  s.parallaxEnabled = parallaxEnabled == JNI_TRUE;
  s.gyroEnabled = gyroEnabled == JNI_TRUE;
  s.musicReactiveLights = musicReactiveLights == JNI_TRUE;
  s.lightIntensity = lightIntensity;
  s.lightPattern = lightPattern;
  s.santaEnabled = santaEnabled == JNI_TRUE;
  s.santaScale = santaScale;
  s.santaReactive = santaReactive == JNI_TRUE;
  s.glowAndShadows = glowAndShadows == JNI_TRUE;
  s.trackTransitions = trackTransitions == JNI_TRUE;
  s.batterySaverRespect = batterySaverRespect == JNI_TRUE;
  s.visualOffsetMs = visualOffsetMs;
  s.themeDecorations = themeDecorations == JNI_TRUE;
  engine(handle)->setSettings(s);
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_LivingNative_pointer(
    JNIEnv *, jclass, jlong handle, jint action, jint pointerId, jfloat nx, jfloat ny, jfloat dtSec) {
  if (!handle) return;
  auto *e = engine(handle);
  switch (action) {
  case 0: e->pointerDown(pointerId, nx, ny); break;
  case 1: e->pointerMove(pointerId, nx, ny, dtSec); break;
  case 2: e->pointerUp(pointerId); break;
  default: e->cancelPointers(); break;
  }
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_LivingNative_setTilt(
    JNIEnv *, jclass, jlong handle, jfloat tx, jfloat ty) {
  if (handle) engine(handle)->setTilt(tx, ty);
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_LivingNative_reportFrame(
    JNIEnv *, jclass, jlong handle, jfloat frameMs, jboolean dropped, jlong nowMs) {
  if (handle) engine(handle)->reportFrameMetric(frameMs, dropped == JNI_TRUE, nowMs);
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_LivingNative_reportSystem(
    JNIEnv *, jclass, jlong handle, jint thermal, jboolean lowMem, jboolean batterySaver, jint underruns,
    jlong lastTransitionMs, jlong nowMs) {
  if (handle) engine(handle)->reportSystemConditions(thermal, lowMem == JNI_TRUE, batterySaver == JNI_TRUE,
                                                     underruns, lastTransitionMs, nowMs);
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_LivingNative_retryQuality(JNIEnv *, jclass, jlong handle, jlong nowMs) {
  if (handle) engine(handle)->retryRequestedProfile(nowMs);
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_LivingNative_pushAudio(
    JNIEnv *env, jclass, jlong handle, jfloatArray pcm, jint count) {
  if (!handle || !pcm || count <= 0) return;
  count = std::min<jint>(count, env->GetArrayLength(pcm));
  auto *data = static_cast<jfloat *>(env->GetPrimitiveArrayCritical(pcm, nullptr));
  if (!data) return;
  engine(handle)->pushAudioSamples(data, size_t(count));
  env->ReleasePrimitiveArrayCritical(pcm, data, JNI_ABORT);
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_LivingNative_transportEvent(
    JNIEnv *, jclass, jlong handle, jint kind, jlong epoch, jlong arg1, jboolean flag1, jboolean flag2,
    jboolean flag3, jfloat progress, jlong nowMs) {
  if (!handle) return;
  auto *e = engine(handle);
  switch (kind) {
  case 0: e->onPlaybackState(uint64_t(epoch), flag1 == JNI_TRUE, flag2 == JNI_TRUE, flag3 == JNI_TRUE, nowMs); break;
  case 1: e->onTrackChange(uint64_t(epoch), flag1 == JNI_TRUE, nowMs); break;
  case 2: e->onNaturalEnd(uint64_t(epoch), nowMs); break;
  case 3: e->onTransitionProgress(uint64_t(epoch), uint64_t(arg1), flag1 == JNI_TRUE, progress, nowMs); break;
  case 4: e->onSeekConfirmed(uint64_t(epoch), nowMs); break;
  default: break;
  }
}

// Avança simulação e preenche buffers reutilizados pelo Java (ZERO alocação no draw loop):
// outParticles: 8 floats por partícula [x, y, z, scale, rotation, alpha, variant, plane]
// outState: 22 floats [activeCount, style, effectiveProfile, targetFps, renderScale, running,
//                      light0, light1, light2, light3, haloPulse, bass, mid, treble, beatConf, bpm,
//                      directorState, santaPose, santaOffX, santaOffY, santaTilt, santaBounce]
extern "C" JNIEXPORT jint JNICALL Java_app_tonal_android_LivingNative_step(
    JNIEnv *env, jclass, jlong handle, jfloat dtSec, jint sampleRate, jboolean sourcePermitted, jlong nowMs,
    jfloatArray outParticles, jfloatArray outState) {
  if (!handle) return 0;
  auto *e = engine(handle);
  e->analyzeAudio(sampleRate, nowMs, sourcePermitted == JNI_TRUE);
  e->step(dtSec, nowMs);

  const auto q = e->quality();
  const auto &b = e->beat();
  const auto &d = e->director();
  const auto &parts = e->particles();
  const size_t n = e->activeParticleCount();

  if (outParticles) {
    const size_t cap = size_t(env->GetArrayLength(outParticles)) / 8;
    const size_t count = std::min(n, cap);
    if (count > 0) {
      auto *dst = static_cast<jfloat *>(env->GetPrimitiveArrayCritical(outParticles, nullptr));
      if (dst) {
        for (size_t i = 0; i < count; ++i) {
          const auto &p = parts[i];
          const size_t o = i * 8;
          dst[o + 0] = p.x;
          dst[o + 1] = p.y;
          dst[o + 2] = p.z;
          dst[o + 3] = p.scale;
          dst[o + 4] = p.rotation;
          dst[o + 5] = p.alpha;
          dst[o + 6] = float(p.variant);
          dst[o + 7] = float(p.plane);
        }
        env->ReleasePrimitiveArrayCritical(outParticles, dst, 0);
      }
    }
  }
  if (outState && env->GetArrayLength(outState) >= 22) {
    jfloat st[22] = {
        float(n), float(int(e->preset().style)), float(int(q.effective)), float(q.targetFps),
        q.renderScale, q.running ? 1.f : 0.f,
        d.lightGroups[0], d.lightGroups[1], d.lightGroups[2], d.lightGroups[3],
        d.coverHaloPulse, b.bass, b.mid, b.treble, b.beatConfidence, b.bpm,
        float(int(d.state)), float(int(d.santaPose)),
        d.santaOffsetX, d.santaOffsetY, d.santaTiltDeg, d.santaBounceScale,
    };
    env->SetFloatArrayRegion(outState, 0, 22, st);
  }
  return jint(n);
}

extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_LivingNative_degradeReason(JNIEnv *env, jclass, jlong handle) {
  if (!handle) return env->NewStringUTF("");
  const auto q = engine(handle)->quality();
  return env->NewStringUTF(q.degradeReason.c_str());
}
