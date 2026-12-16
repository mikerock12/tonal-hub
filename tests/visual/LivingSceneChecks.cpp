// TH-FX-001 / TH-FX-002 / TH-FX-003: Verificações portáveis (C++20 puro, sem Qt)
// do motor Living Sound 3D: determinismo, campo de vento por ponteiro, todos os 9
// temas e 20 cenários de letras, 6 perfis + degradação adaptativa + histerese,
// detector de batida/onset sintético e diretor visual.
#include "visual/LivingSceneEngine.hpp"
#include "visual/Virada.hpp"
#include "visual/ChristmasFlight.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

using namespace tonal::visual;

namespace {
int failures = 0;
void require(bool ok, const char *what) {
  if (!ok) {
    std::printf("FAIL %s\n", what);
    ++failures;
  }
}

// Gera faixa sintética de cliques/bumbo a `bpm` BPM em stereo float32 (44.1 kHz).
std::vector<float> synthClickTrack(double bpm, double seconds, int sampleRate = 44100) {
  const size_t totalFrames = size_t(seconds * sampleRate);
  std::vector<float> pcm(totalFrames * 2, 0.0f);
  const double periodFrames = (60.0 / bpm) * sampleRate;
  for (size_t i = 0; i < totalFrames; ++i) {
    const double posInBeat = std::fmod(double(i), periodFrames);
    if (posInBeat < 0.04 * sampleRate) {
      const double env = std::exp(-posInBeat / (0.012 * sampleRate));
      const float s = float(0.85 * env * std::sin(2.0 * std::numbers::pi * 90.0 * posInBeat / sampleRate));
      pcm[i * 2] = s;
      pcm[i * 2 + 1] = s;
    }
  }
  return pcm;
}
} // namespace

int main() {
  // 1. Determinismo com mesma seed
  {
    LivingSceneEngine e1(12345u), e2(12345u);
    e1.setTheme("natal");
    e2.setTheme("natal");
    e1.onPlaybackState(1, true, false, false, 100);
    e2.onPlaybackState(1, true, false, false, 100);
    for (int f = 0; f < 30; ++f) {
      e1.step(1.0f / 30.0f, 100 + f * 33);
      e2.step(1.0f / 30.0f, 100 + f * 33);
    }
    require(e1.activeParticleCount() == e2.activeParticleCount() && e1.activeParticleCount() > 0,
            "deterministic particle count");
    bool same = true;
    for (size_t i = 0; i < e1.activeParticleCount(); ++i) {
      if (std::fabs(e1.particles()[i].x - e2.particles()[i].x) > 1e-5f ||
          std::fabs(e1.particles()[i].y - e2.particles()[i].y) > 1e-5f)
        same = false;
    }
    require(same, "same seed yields identical particle simulation");
  }

  // 2. Todos os 9 temas e 20 cenários de letras (Sem animação -> 0 partículas)
  {
    const char *themes[] = {"tonal", "aurora", "solar", "neon", "oceano", "grafite", "halloween", "natal", "virada"};
    for (const char *t : themes) {
      LivingSceneEngine eng(42u);
      LivingSettings s;
      s.profile = QualityProfile::High;
      eng.setSettings(s);
      eng.setTheme(t);
      eng.step(0.033f, 1000);
      require(eng.preset().style != ParticleStyle::None, "theme has active particle style");
      require(eng.activeParticleCount() > 0, "theme spawns particles");
    }
    const char *modes[] = {"Aurora", "Ondas", "Espectro", "Capa", "Foto", "Sem animação", "Estrelas", "Chuva",
                           "Orbitas", "Pulso", "Grade", "Halloween", "Bruxas", "Monstros", "Vampiros",
                           "Natal", "Neve", "Lareira","Virada no Guaíba","Reflexos de ouro"};
    for (const char *m : modes) {
      LivingSceneEngine eng(42u);
      LivingSettings s;
      s.profile = QualityProfile::Balanced;
      eng.setSettings(s);
      eng.setLyricMode(m, "tonal");
      eng.step(0.033f, 1000);
      if (std::string(m) == "Sem animação") {
        require(eng.preset().style == ParticleStyle::None && eng.activeParticleCount() == 0,
                "Sem animação keeps 0 particles");
      } else {
        require(eng.preset().style != ParticleStyle::None && eng.activeParticleCount() > 0,
                "animated lyric scenario spawns particles");
      }
    }
  }

  // 3. Campo de vento por ponteiro: perturba partículas próximas, não altera distantes, decai após soltar
  {
    LivingSceneEngine nearEng(777u), baseEng(777u);
    LivingSettings s;
    s.profile = QualityProfile::High;
    nearEng.setSettings(s);
    baseEng.setSettings(s);
    nearEng.setTheme("natal");
    baseEng.setTheme("natal");
    nearEng.step(0.016f, 100);
    baseEng.step(0.016f, 100);

    // Escolhe a posição da primeira partícula ativa e arrasta o ponteiro por ela.
    const float px = nearEng.particles()[0].x;
    const float py = nearEng.particles()[0].y;
    nearEng.pointerDown(1, px, py);
    for (int f = 1; f <= 8; ++f) {
      nearEng.pointerMove(1, px + 0.03f * f, py, 0.016f);
      nearEng.step(0.016f, 100 + f * 16);
      baseEng.step(0.016f, 100 + f * 16);
    }
    double maxNearDisp = 0.0;
    for (size_t i = 0; i < nearEng.activeParticleCount(); ++i) {
      const double dx = nearEng.particles()[i].x - baseEng.particles()[i].x;
      const double dy = nearEng.particles()[i].y - baseEng.particles()[i].y;
      maxNearDisp = std::max(maxNearDisp, std::hypot(dx, dy));
    }
    require(maxNearDisp > 0.005, "pointer wind moves nearby particles");

    nearEng.pointerUp(1);
    for (int f = 0; f < 90; ++f)
      nearEng.step(0.016f, 500 + f * 16);
    bool finite = true;
    for (size_t i = 0; i < nearEng.activeParticleCount(); ++i) {
      const auto &p = nearEng.particles()[i];
      if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.vx) || !std::isfinite(p.vy))
        finite = false;
    }
    require(finite, "particles stay finite after pointer release decay");
  }

  // 4. 6 perfis de qualidade + degradação adaptativa + proteção de áudio (underruns) + recuperação
  {
    LivingSceneEngine eng(99u);
    for (const char *pid : {"auto", "ultra", "high", "balanced", "eco", "static"}) {
      const auto prof = qualityProfileFromId(pid);
      require(qualityProfileId(prof) == pid, "quality profile roundtrip");
      LivingSettings s;
      s.profile = prof;
      eng.setSettings(s);
      const auto q = eng.quality();
      if (prof == QualityProfile::Static)
        require(q.maxParticles == 0 && !q.running, "static profile has 0 particles and no loop");
      else
        require(q.targetFps > 0 && q.maxParticles > 0, "active profile has fps and particle budget");
    }

    // Underrun fora da janela de troca degrada imediatamente para proteger o áudio
    LivingSettings autoCfg;
    autoCfg.profile = QualityProfile::Ultra;
    eng.setSettings(autoCfg);
    eng.reportSystemConditions(0, false, false, 0, 0, 10000);
    eng.reportSystemConditions(0, false, false, 3, 0, 11000);
    const auto afterUnderrun = eng.quality();
    require(int(afterUnderrun.effective) > int(QualityProfile::Ultra),
            "audio underrun degrades visual quality below Ultra");
    require(!afterUnderrun.degradeReason.empty(), "degrade reason reported");

    // Térmica crítica -> Estático
    eng.reportSystemConditions(4, false, false, 3, 0, 12000);
    require(eng.quality().effective == QualityProfile::Static, "critical thermal forces Static profile");

    // Botão Testar novamente após normalização
    eng.reportSystemConditions(0, false, false, 3, 0, 13000);
    eng.retryRequestedProfile(13000);
    require(eng.quality().effective == QualityProfile::Ultra, "manual retry restores requested profile when clear");
  }

  // 5. Detector de batida/onset: clique sintético 120 BPM vs silêncio absoluto (zero falsos)
  {
    LivingSceneEngine eng(12u);
    LivingSettings s;
    s.profile = QualityProfile::High;
    eng.setSettings(s);
    eng.onPlaybackState(1, true, false, false, 0);

    // Silêncio: zero onsets, fallback ambiente
    std::vector<float> silence(512 * 2, 0.0f);
    int silentOnsets = 0;
    for (int i = 0; i < 80; ++i) {
      eng.pushAudioSamples(silence.data(), silence.size());
      const auto &bf = eng.analyzeAudio(44100, i * 12, true);
      if (bf.onsetDetected) ++silentOnsets;
    }
    require(silentOnsets == 0, "silence produces zero false onsets");
    require(!eng.beat().reactiveActive, "silence falls back to ambient mode");

    // 120 BPM click track (4 segundos)
    const auto clicks = synthClickTrack(120.0, 4.0, 44100);
    int detected = 0;
    for (size_t pos = 0; pos + 512 <= clicks.size() / 2; pos += 512) {
      eng.pushAudioSamples(clicks.data() + pos * 2, 512 * 2);
      const int64_t tMs = int64_t(pos * 1000 / 44100) + 2000;
      const auto &bf = eng.analyzeAudio(44100, tMs, true);
      if (bf.onsetDetected) ++detected;
    }
    require(detected >= 4, "120 BPM click track detects real beat onsets");
    require(eng.beat().bpm >= 90.0f && eng.beat().bpm <= 150.0f, "estimated BPM within reasonable range of 120");
    require(eng.beat().reactiveActive, "reactive mode activates on real music signal");

    // Fonte não autorizada -> desliga reatividade imediatamente
    const auto &denied = eng.analyzeAudio(44100, 7000, false);
    require(!denied.reactiveActive, "unpermitted source stays in honest ambient fallback");
  }

  // 6. Diretor visual: transição, pulo manual e pausa
  {
    LivingSceneEngine eng(55u);
    eng.onPlaybackState(1, true, false, false, 100);
    eng.onTransitionProgress(1, 7, true, 0.5f, 150);
    eng.step(0.033f, 150);
    require(eng.director().state == DirectorState::Transition && eng.director().santaPose == SantaPose::Handoff,
            "transition sets Transition/Handoff director state");
    eng.onTrackChange(2, true, 200);
    eng.step(0.033f, 220);
    require(eng.director().state == DirectorState::ManualSkip && eng.director().santaPose == SantaPose::SkipTurn,
            "manual skip sets ManualSkip/SkipTurn state");
    eng.onPlaybackState(2, false, false, false, 300);
    eng.step(0.033f, 310);
    require(eng.director().state == DirectorState::Paused && eng.director().santaPose == SantaPose::Paused,
            "pause sets Paused director state");
  }

  // 7. Movimento visível: em 2 s cada tema desloca as partículas de forma perceptível.
  //    A 0.19.x integrava a gravidade contra um arrasto alto (~0,02 tela/s) e o
  //    cenário parecia estático; este limite reprova aquela física.
  {
    for (const char *t : {"tonal", "aurora", "solar", "neon", "oceano", "grafite", "halloween", "natal", "virada"}) {
      LivingSceneEngine eng(321u);
      LivingSettings s;
      s.profile = QualityProfile::Balanced;
      eng.setSettings(s);
      eng.setTheme(t);
      eng.onPlaybackState(1, true, false, false, 0);
      eng.step(0.033f, 0);
      const size_t n = eng.activeParticleCount();
      std::vector<float> y0(n), x0(n);
      for (size_t i = 0; i < n; ++i) { y0[i] = eng.particles()[i].y; x0[i] = eng.particles()[i].x; }
      for (int f = 1; f <= 60; ++f)
        eng.step(1.0f / 30.0f, f * 33);
      double moved = 0.0;
      size_t counted = 0;
      for (size_t i = 0; i < n; ++i) {
        const double d = std::hypot(double(eng.particles()[i].x - x0[i]), double(eng.particles()[i].y - y0[i]));
        if (d < 0.5) { moved += d; ++counted; } // ignora quem renasceu do outro lado
      }
      const double mean = counted ? moved / double(counted) : 0.0;
      std::printf("theme %s mean 2s displacement %.4f\n", t, mean);
      require(mean >= 0.06, "particles travel a visible distance in 2 s");
    }
    // Pausa: o cenário continua vivo, porém mais calmo que tocando.
    LivingSceneEngine playing(5u), paused(5u);
    playing.setTheme("natal");
    paused.setTheme("natal");
    playing.onPlaybackState(1, true, false, false, 0);
    paused.onPlaybackState(1, false, false, false, 0);
    for (int f = 0; f < 40; ++f) { playing.step(0.025f, f * 25); paused.step(0.025f, f * 25); }
    double vp = 0, vq = 0;
    for (size_t i = 0; i < playing.activeParticleCount(); ++i) vp += std::fabs(playing.particles()[i].vy);
    for (size_t i = 0; i < paused.activeParticleCount(); ++i) vq += std::fabs(paused.particles()[i].vy);
    require(vq > 0.0 && vq < vp, "paused scene keeps moving, calmer than while playing");
    bool alphaOk = true;
    for (size_t i = 0; i < playing.activeParticleCount(); ++i)
      if (!(playing.particles()[i].alpha >= 0.0f && playing.particles()[i].alpha <= 1.0f)) alphaOk = false;
    require(alphaOk, "displayed alpha stays within 0..1");
  }

  // 8. Coreografia do Papai Noel (0.23.2): muitas trocas ao longo de uma música,
  //    sempre na batida, cada clipe segurado por pelo menos kSantaMinClipMs e o
  //    sino raro (no máximo a cada kSantaAccentGapMs). Música calma não ganha guitarra.
  {
    struct Run {
      std::vector<SantaPose> order;
      std::vector<int64_t> switchAt;
      std::vector<int64_t> accentAt;
      std::vector<bool> seenAfterBell; // troca observada só quando o sino acabou
    };
    auto drive = [](float energy, float bass, float mid, float treble, float confidence) {
      Run run;
      LivingSceneEngine eng(77u);
      eng.onPlaybackState(1, true, false, false, 0);
      BeatFeatures bf;
      bf.bpm = 120.0f;
      bf.energy = energy;
      bf.bass = bass;
      bf.mid = mid;
      bf.treble = treble;
      bf.beatConfidence = confidence;
      bf.reactiveActive = true;
      SantaPose last = SantaPose::Idle;
      bool inAccent = false;
      bool bellJustEnded = false;
      for (int64_t now = 0; now <= 60000; now += 33) {
        const uint64_t seq = uint64_t(now / 500);
        const bool edge = seq != bf.beatSeq;
        bf.beatSeq = seq;
        bf.onsetDetected = edge;
        bf.strongAccent = edge && seq % 4 == 0;
        eng.adoptBeat(bf);
        eng.step(0.033f, now);
        const SantaPose pose = eng.director().santaPose;
        if (pose == SantaPose::Accent) {
          if (!inAccent) run.accentAt.push_back(now);
          inAccent = true;
          continue;
        }
        bellJustEnded = inAccent;
        inAccent = false;
        if (pose != last) {
          run.order.push_back(pose);
          run.switchAt.push_back(now);
          run.seenAfterBell.push_back(bellJustEnded);
          last = pose;
        }
      }
      return run;
    };
    auto has = [](const Run &r, SantaPose p) { return std::find(r.order.begin(), r.order.end(), p) != r.order.end(); };

    const Run lively = drive(0.70f, 0.70f, 0.50f, 0.40f, 0.80f);
    require(lively.order.size() >= 7, "lively song changes Santa's clip many times in 60 s");
    require(has(lively, SantaPose::DanceA) && has(lively, SantaPose::DanceB) && has(lively, SantaPose::Guitar) &&
                has(lively, SantaPose::Sing),
            "lively song visits both dances, guitar and singing");
    int64_t shortest = 1 << 30;
    for (size_t i = 2; i < lively.switchAt.size(); ++i)
      if (!lively.seenAfterBell[i - 1])
        shortest = std::min(shortest, lively.switchAt[i] - lively.switchAt[i - 1]);
    std::printf("santa lively: %zu clips, shortest hold %lld ms, %zu bells\n", lively.order.size(),
                static_cast<long long>(shortest), lively.accentAt.size());
    require(shortest >= kSantaMinClipMs, "each choreography clip is held at least kSantaMinClipMs");
    require(lively.accentAt.size() >= 2, "strong accents ring the bell now and then");
    bool spaced = true;
    for (size_t i = 1; i < lively.accentAt.size(); ++i)
      if (lively.accentAt[i] - lively.accentAt[i - 1] < kSantaAccentGapMs) spaced = false;
    require(spaced, "bell accents stay at least kSantaAccentGapMs apart");

    const Run calm = drive(0.10f, 0.10f, 0.05f, 0.05f, 0.20f);
    require(has(calm, SantaPose::Beer) && has(calm, SantaPose::Farewell) && has(calm, SantaPose::Sway),
            "calm song sways, toasts and waves");
    require(!has(calm, SantaPose::Guitar) && calm.accentAt.empty(), "calm song has no guitar and no bell");

    const Run vocal = drive(0.25f, 0.05f, 0.40f, 0.30f, 0.30f);
    require(has(vocal, SantaPose::Sing), "vocal song makes Santa sing");

    require(santaPoseId(SantaPose::Beer) == "beer" && santaPoseId(SantaPose::Guitar) == "guitar" &&
                santaPoseId(SantaPose::Sing) == "sing" && santaPoseId(SantaPose::Tickle) == "tickle",
            "new Santa pose ids match clip names");
    require(int(SantaPose::Beer) == 10 && int(SantaPose::Tickle) == 13, "JNI pose numbers stay stable");
  }

  {
    LivingSceneEngine stage(42);
    LivingSettings settings;
    settings.profile = QualityProfile::Balanced;
    stage.setSettings(settings);
    stage.setLyricMode("Virada no Guaíba", "natal");
    require(stage.preset().fireworks && stage.preset().readingArea, "lyrics independent from theme");
    stage.onPlaybackState(1, true, false, false, 0);
    bool safe = true, left = false, right = false;
    for (int t = 0; t < 160; ++t) {
      stage.step(.033f, t * 33);
      for (size_t i = 0; i < stage.activeParticleCount(); ++i) {
        const auto &p = stage.particles()[i];
        safe &= p.alpha >= 0 && p.alpha <= 1 && (p.alpha < .001f || std::abs(p.x - .5f) > .23f);
        left |= p.alpha > .4f && p.x < .3f;
        right |= p.alpha > .4f && p.x > .7f;
      }
    }
    require(safe && left && right, "two fireworks preserve clear central lyric column");
    settings.reduceMotion = true;
    stage.setSettings(settings);
    stage.step(.033f, 5500);
    require(stage.activeParticleCount() == 0, "reduce motion stops Virada");
    stage.setTheme("virada");
    require(stage.preset().fireworks && !stage.preset().readingArea, "player uses wide fireworks");
    stage.setTheme("natal");
    require(!stage.preset().fireworks, "leaving Virada clears bursts");
  }
  {
    using namespace tonal::virada;
    float f[capacity];
    for (int w : {360, 800}) {
      const int h = 1160-w;
      for (int ms=-10000;ms<15000;ms+=17) {
        int n=frame(f,ms,2027,float(w),float(h),true);
        require(n>0 && n<=capacity && f[3]<=sparks, "bounded midnight geometry");
        require(ms<0 ? f[3]==0 : f[0]==4 && f[3]>0, "fireworks at midnight");
        for (int j=4;j<4+int(f[0])*points*2;j+=2)
          require(f[j]>0 && f[j]<w && f[j+1]>0 && f[j+1]<h, "visible digits");
      }
    }
    require(!frame(f,-10001,2027,360,800,true) && !frame(f,15000,2027,360,800,true),"window");
    require(frame(f,1300,2027,360,800,false)>0 && f[3]==0,"no particles");
    const auto quiet=presetForLyricMode("Reflexos de ouro","natal");
    require(!quiet.fireworks && quiet.readingArea,"gold lyric mode");
  }
  {
    using namespace tonal::christmas;
    float items[capacity];
    require(!frame(items,-1,400,800) && !frame(items,15000,800,400),"flight clock");
    for (int w : {360,800}) {
      bool left=false,right=false,forward=false,back=false;
      for (int ms=0;ms<15000;ms+=67) {
        int n=frame(items,ms,float(w),float(1160-w));
        require(n>=3*stride && n<=capacity && items[5]==0 && items[11]==1 && items[17]==1,"sleigh and reindeer");
        forward |= items[2]>0;
        back |= items[2]<0;
        for (int i=3*stride;i<n;i+=stride) {
          require(items[i+5]==2 && items[i+4]>=0 && items[i+4]<=1,"gift");
          left |= items[i]<w*.25f;
          right |= items[i]>w*.75f;
        }
      }
      require(forward && back && left && right,"gifts cross the screen");
    }
  }
  if (failures) {
    std::printf("%d living scene check(s) failed\n", failures);
    return 1;
  }
  std::printf("PASS living scene checks: determinism, 9 themes + 20 lyric modes, pointer wind, 6 profiles + adaptive audio protection, 120 BPM beat detector vs silence, VisualDirector\n");
  return 0;
}
