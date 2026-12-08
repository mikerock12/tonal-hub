package app.tonal.android;

/**
 * Regras puras (sem Android) do Natal 0.23.2, verificáveis na JVM do host: qual clipe
 * cada pose do motor usa, a reação sorteada ao toque no Papai Noel, a duração dela, o
 * achatamento do toque e a estrela do seek que gira e alterna entre ouro e prata.
 * Os números das poses seguem tonal::visual::SantaPose (estado JNI ST_SANTA_POSE).
 */
final class ChristmasMoves {
    static final String DEFAULT_CLIP = "seasonal/santa.webp";
    static final int POSE_IDLE = 0, POSE_SWAY = 1, POSE_DANCE_A = 2, POSE_DANCE_B = 3, POSE_ACCENT = 4,
        POSE_HANDOFF = 5, POSE_SKIP = 6, POSE_FAREWELL = 7, POSE_PAUSED = 8, POSE_BUFFERING = 9,
        POSE_BEER = 10, POSE_GUITAR = 11, POSE_SING = 12, POSE_TICKLE = 13;
    static final long SQUASH_MS = 350L;
    static final long QUICK_TAP_MS = 1500L;
    private static final int[] TAP_REACTIONS = {POSE_FAREWELL, POSE_BEER, POSE_GUITAR, POSE_SING, POSE_ACCENT};

    private ChristmasMoves() {}

    static String clipAssetForPose(int pose) {
        switch (pose) {
            case POSE_IDLE:
            case POSE_PAUSED:
            case POSE_BUFFERING:
                return "seasonal/santa_idle.webp";
            case POSE_SWAY: return "seasonal/santa_sway.webp";
            case POSE_DANCE_B: return "seasonal/santa_dance_b.webp";
            case POSE_ACCENT: return "seasonal/santa_accent.webp";
            case POSE_HANDOFF: return "seasonal/santa_handoff.webp";
            case POSE_SKIP: return "seasonal/santa_skip.webp";
            case POSE_FAREWELL: return "seasonal/santa_farewell.webp";
            case POSE_BEER: return "seasonal/santa_beer.webp";
            case POSE_GUITAR: return "seasonal/santa_guitar.webp";
            case POSE_SING: return "seasonal/santa_sing.webp";
            case POSE_TICKLE: return "seasonal/santa_tickle.webp";
            case POSE_DANCE_A:
            default:
                return DEFAULT_CLIP;
        }
    }

    /** Eventos curtos trocam o clipe na hora; a coreografia respeita a espera normal. */
    static boolean isUrgentPose(int pose) {
        return (pose >= POSE_ACCENT && pose <= POSE_FAREWELL) || pose == POSE_TICKLE;
    }

    /** Duração de um ciclo do clipe da reação (cócegas duram dois ciclos). */
    static long reactionMs(int pose) {
        switch (pose) {
            case POSE_ACCENT: return 1440L;   // 18 × 80 ms
            case POSE_FAREWELL: return 1710L; // 18 × 95 ms
            case POSE_BEER: return 1700L;     // 20 × 85 ms
            case POSE_GUITAR: return 1600L;   // 20 × 80 ms
            case POSE_SING: return 1700L;     // 20 × 85 ms
            case POSE_TICKLE: return 2520L;   // 2 × 18 × 70 ms
            default: return 1600L;
        }
    }

    /** Sorteio do toque: 30% de cócegas, 70% se o toque anterior foi há menos de 1,5 s. */
    static int pickReaction(double roll, double pick, boolean quickRepeat) {
        if (roll < (quickRepeat ? 0.7 : 0.3)) return POSE_TICKLE;
        int i = (int) Math.floor(pick * TAP_REACTIONS.length);
        return TAP_REACTIONS[Math.max(0, Math.min(TAP_REACTIONS.length - 1, i))];
    }

    /** Balão "Hô hô hô!" nas cócegas e "Jingle bells!" no canto. */
    static boolean showsBalloon(int pose) {
        return pose == POSE_TICKLE || pose == POSE_SING;
    }

    /** Escala vertical do toque: 1 fora dele; 0,9 → 1,05 → 1 em 350 ms. */
    static float squashAt(long elapsedMs) {
        if (elapsedMs < 0 || elapsedMs >= SQUASH_MS) return 1f;
        if (elapsedMs < 90) return 1f - 0.1f * (elapsedMs / 90f);
        if (elapsedMs < 210) return 0.9f + 0.15f * ((elapsedMs - 90) / 120f);
        return 1.05f - 0.05f * ((elapsedMs - 210) / 140f);
    }

    /** Estrela do seek: 0 = ouro, 1 = prata, num ciclo suave de 7 s do relógio compartilhado. */
    static float starSilver(float phase) {
        return .5f - .5f * (float) Math.cos(phase * 2 * Math.PI / 7);
    }

    /** Giro lento do corpo da estrela, em graus (20°/s). */
    static float starSpin(float phase) {
        return (phase * 20) % 360;
    }
}
