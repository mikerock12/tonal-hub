package app.tonal.android;

/** Host JVM checks for PlaybackMemoryNative and PlaybackIntent restore behavior (no Android SDK required). */
public final class PlaybackMemoryChecks {
    private static int checks;

    private static void require(boolean ok, String why) {
        checks++;
        if (!ok) throw new AssertionError("FAIL [" + checks + "]: " + why);
    }

    public static void main(String[] args) {
        // 1. Restored state preservation rule matches shared C++ contract.
        require(PlaybackMemoryNative.preserveRestored(true, false), "preserve restored when remote paused/204");
        require(!PlaybackMemoryNative.preserveRestored(true, true), "adopt live playback when remote is playing");
        require(!PlaybackMemoryNative.preserveRestored(false, false), "no preservation when not restored");
        require(!PlaybackMemoryNative.preserveRestored(false, true), "no preservation when live");
        require(!PlaybackMemoryNative.blocksEditing(true, true), "known device queue is not blocked by a partial window");
        require(PlaybackMemoryNative.blocksEditing(false, true), "unknown partial window stays blocked");
        require(!PlaybackMemoryNative.blocksEditing(false, false), "complete window is editable");

        // 2. PlaybackIntent handles context and ordered-queue restore commands cleanly.
        PlaybackIntent intent = new PlaybackIntent();
        String track = "spotify:track:0000000000000000000002";
        String album = "spotify:album:0000000000000000000099";
        intent.command("restore|64250|" + track + "|context|1|" + album, false);
        require(intent.desired && !intent.local, "restore activates desired Spotify playback");
        require(intent.position == 64250 && track.equals(intent.track), "restore captures exact position and track");
        require(("context|1|" + album).equals(intent.selection), "restore captures album context selection");
        require(PlaybackIntent.movesAudio("restore|64250|" + track + "|context|1|" + album), "restore moves audio");
        require(RepeatMode.loadsSelection("restore|64250|" + track + "|context|1|" + album), "repeat reapplied after restore");

        // 3. Explicit pause overrides restored playback intent.
        intent.command("pause", true);
        require(!intent.desired, "pause cancels desired playback");

        // 4. Ordered queue restore keeps selection and exact position.
        String queueCmd = "restore|91000|" + track + "|queue|1|spotify:track:0000000000000000000001," + track;
        intent.command(queueCmd, false);
        require(intent.desired && intent.position == 91000 && track.equals(intent.track), "queue restore captures state");
        require(intent.selection.startsWith("queue|1|"), "queue restore keeps queue selection");

        System.out.println("PLAYBACK_MEMORY_JAVA_CHECKS_PASS (" + checks + " checks)");
    }
}
