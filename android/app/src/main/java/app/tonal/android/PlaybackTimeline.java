package app.tonal.android;

/**
 * TH-AUDIO-010: Immutable audible timeline snapshot and Seek UI state machine
 * mirroring src/playback/PlaybackTimeline.hpp (Following / Dragging / Pending /
 * Settling / Unavailable). Pure Java so host JVM checks can verify every edge case.
 */
final class PlaybackTimeline {
    static final int STATE_STOPPED = 0, STATE_PLAYING = 1, STATE_PAUSED = 2, STATE_BUFFERING = 3;
    static final int UI_UNAVAILABLE = 0, UI_FOLLOWING = 1, UI_DRAGGING = 2, UI_PENDING = 3, UI_SETTLING = 4;

    final long sessionEpoch;
    final String trackId;
    final long sequence;
    final long durationMs;
    final long audibleMs;
    final long sampledAtMonoMs;
    final double rate;
    final int state;
    final long pendingSeekId;
    final long transitionId;
    final long outputLatencyEstimateMs;
    final boolean latencyEstimated;

    PlaybackTimeline(long sessionEpoch, String trackId, long sequence, long durationMs, long audibleMs,
                     long sampledAtMonoMs, double rate, int state, long pendingSeekId, long transitionId,
                     long outputLatencyEstimateMs, boolean latencyEstimated) {
        this.sessionEpoch = sessionEpoch;
        this.trackId = trackId == null ? "" : trackId;
        this.sequence = sequence;
        this.durationMs = Math.max(0, durationMs);
        this.audibleMs = Math.max(0, audibleMs);
        this.sampledAtMonoMs = sampledAtMonoMs;
        this.rate = rate;
        this.state = state;
        this.pendingSeekId = pendingSeekId;
        this.transitionId = transitionId;
        this.outputLatencyEstimateMs = Math.max(0, outputLatencyEstimateMs);
        this.latencyEstimated = latencyEstimated;
    }

    boolean seekable() { return durationMs > 0 && !trackId.isEmpty(); }

    long projectAudibleMs(long nowMonoMs) {
        if (!seekable()) return 0;
        long base = Math.max(0, Math.min(durationMs, audibleMs));
        if (state != STATE_PLAYING || nowMonoMs <= sampledAtMonoMs || rate <= 0) return base;
        long dt = Math.min(1500L, nowMonoMs - sampledAtMonoMs);
        return Math.max(0, Math.min(durationMs, base + Math.round(dt * rate)));
    }

    static boolean bulbReached(int index, int count, float fraction) {
        if (count <= 0 || index < 0 || index >= count) return false;
        return fraction >= (index + 0.5f) / count;
    }

    static final class SeekController {
        static final long PENDING_TIMEOUT_MS = 3500L, SETTLE_WINDOW_MS = 600L, ACK_TOLERANCE_MS = 1800L;
        private PlaybackTimeline timeline = new PlaybackTimeline(0, "", 0, 0, 0, 0, 1.0, STATE_STOPPED, 0, 0, 0, false);
        private int uiState = UI_UNAVAILABLE;
        private long nextSeekId, pendingSeekId, pendingTargetMs, pendingAtMonoMs, settleUntilMonoMs, dragMs;

        int uiState() { return uiState; }
        PlaybackTimeline timeline() { return timeline; }
        long pendingSeekId() { return pendingSeekId; }

        boolean applySnapshot(PlaybackTimeline next, long nowMonoMs) {
            if (next == null || next.sessionEpoch < timeline.sessionEpoch) return false;
            boolean trackChanged = next.sessionEpoch != timeline.sessionEpoch || !next.trackId.equals(timeline.trackId);
            if (!trackChanged && next.sequence < timeline.sequence) return false;
            long prevDisplayed = displayedMs(nowMonoMs);
            timeline = next;
            if (!timeline.seekable()) { cancelPending(); uiState = UI_UNAVAILABLE; return true; }
            if (trackChanged) { cancelPending(); uiState = UI_FOLLOWING; return true; }
            if (uiState == UI_DRAGGING) return true;
            if (uiState == UI_PENDING) {
                boolean ackId = next.pendingSeekId != 0 && next.pendingSeekId == pendingSeekId;
                boolean ackPos = Math.abs(next.audibleMs - pendingTargetMs) <= ACK_TOLERANCE_MS;
                boolean timeout = nowMonoMs - pendingAtMonoMs >= PENDING_TIMEOUT_MS;
                if (ackId || ackPos) { uiState = UI_SETTLING; settleUntilMonoMs = nowMonoMs + SETTLE_WINDOW_MS; pendingSeekId = 0; }
                else if (timeout) { cancelPending(); uiState = UI_FOLLOWING; }
                return true;
            }
            if (uiState == UI_SETTLING) {
                if (nowMonoMs >= settleUntilMonoMs) uiState = UI_FOLLOWING;
                return true;
            }
            if (timeline.state == STATE_PLAYING && timeline.audibleMs < prevDisplayed
                    && prevDisplayed - timeline.audibleMs <= 1500L && next.pendingSeekId == 0) {
                timeline = new PlaybackTimeline(next.sessionEpoch, next.trackId, next.sequence, next.durationMs,
                    prevDisplayed, next.sampledAtMonoMs, next.rate, next.state, 0, next.transitionId,
                    next.outputLatencyEstimateMs, next.latencyEstimated);
            }
            uiState = UI_FOLLOWING;
            return true;
        }

        void beginDrag(double fraction) {
            if (!timeline.seekable()) return;
            uiState = UI_DRAGGING;
            dragMs = toMs(fraction);
        }

        void updateDrag(double fraction) {
            if (uiState != UI_DRAGGING || !timeline.seekable()) return;
            dragMs = toMs(fraction);
        }

        void cancelDrag() {
            if (uiState != UI_DRAGGING) return;
            uiState = timeline.seekable() ? (pendingSeekId != 0 ? UI_PENDING : UI_FOLLOWING) : UI_UNAVAILABLE;
        }

        long commitDrag(double fraction, long nowMonoMs) {
            if (!timeline.seekable()) { uiState = UI_UNAVAILABLE; return -1; }
            long target = toMs(fraction);
            pendingSeekId = ++nextSeekId;
            pendingTargetMs = target;
            pendingAtMonoMs = nowMonoMs;
            uiState = UI_PENDING;
            return target;
        }

        void acceptExternalSeek(long posMs, long nowMonoMs) {
            if (!timeline.seekable()) return;
            cancelPending();
            long clamped = Math.max(0, Math.min(timeline.durationMs, posMs));
            timeline = new PlaybackTimeline(timeline.sessionEpoch, timeline.trackId, timeline.sequence + 1,
                timeline.durationMs, clamped, nowMonoMs, timeline.rate, timeline.state, 0, timeline.transitionId,
                timeline.outputLatencyEstimateMs, timeline.latencyEstimated);
            uiState = UI_SETTLING;
            settleUntilMonoMs = nowMonoMs + SETTLE_WINDOW_MS;
        }

        void cancelForTransportAction() {
            cancelPending();
            uiState = timeline.seekable() ? UI_FOLLOWING : UI_UNAVAILABLE;
        }

        long displayedMs(long nowMonoMs) {
            if (!timeline.seekable()) return 0;
            if (uiState == UI_DRAGGING) return Math.max(0, Math.min(timeline.durationMs, dragMs));
            if (uiState == UI_PENDING && nowMonoMs - pendingAtMonoMs < PENDING_TIMEOUT_MS)
                return Math.max(0, Math.min(timeline.durationMs, pendingTargetMs));
            return timeline.projectAudibleMs(nowMonoMs);
        }

        float displayedFraction(long nowMonoMs) {
            if (!timeline.seekable()) return 0f;
            return Math.max(0f, Math.min(1f, (float) displayedMs(nowMonoMs) / (float) timeline.durationMs));
        }

        private void cancelPending() { pendingSeekId = 0; pendingTargetMs = 0; pendingAtMonoMs = 0; settleUntilMonoMs = 0; }
        private long toMs(double f) {
            double c = Math.max(0.0, Math.min(1.0, f));
            return Math.max(0L, Math.min(timeline.durationMs, Math.round(c * timeline.durationMs)));
        }
    }
}
