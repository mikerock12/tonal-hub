package app.tonal.android;

import java.util.*;

/**
 * Host JVM verification (no Android SDK required) for TH-DATA-001 (GenreFilter)
 * and TH-AUDIO-010 (PlaybackTimeline + SeekController + bulbReached).
 */
public final class LivingCoreJavaChecks {
    private static int failures = 0;

    private static void require(boolean ok, String what) {
        if (!ok) {
            System.out.println("FAIL " + what);
            failures++;
        }
    }

    public static void main(String[] args) {
        // 1. TH-DATA-001: GenreFilter pure-Java parity with C++20 GenreNormalizer
        require(GenreFilter.normalize("5646873").isEmpty(), "pure numeric ID 5646873 rejected");
        require(GenreFilter.normalize("5b11f4ce-a62d-471e-81fc-a69a8278c7da").isEmpty(), "UUID rejected");
        require(GenreFilter.normalize("https://example.org/rock").isEmpty(), "URL rejected");
        require(GenreFilter.normalize("seen live, favorite, american, 90s").isEmpty(), "non-musical tags rejected");

        require(GenreFilter.parseOne("2 tone") != null && "2-tone".equals(GenreFilter.parseOne("2 tone").id), "2 tone preserved");
        require(GenreFilter.parseOne("2-step garage") != null && "2-step-garage".equals(GenreFilter.parseOne("2-step garage").id), "2-step garage preserved");
        require(GenreFilter.parseOne("8-bit") != null && "8-bit".equals(GenreFilter.parseOne("8-bit").id), "8-bit preserved");
        require(GenreFilter.parseOne("R&B") != null && "r-and-b".equals(GenreFilter.parseOne("R&B").id), "R&B preserved");
        require(GenreFilter.parseOne("pop-punk") != null && "pop-punk".equals(GenreFilter.parseOne("pop-punk").id), "pop-punk canonical");

        List<GenreFilter.Item> dedup = GenreFilter.parseList("rock, Rock, ROCK; alternative rock | Alt-Rock", 6);
        require(dedup.size() == 2 && "rock".equals(dedup.get(0).id) && "alternative-rock".equals(dedup.get(1).id),
            "case/alias deduplication");

        List<Map.Entry<String, Integer>> mbGenres = Arrays.asList(
            new AbstractMap.SimpleEntry<>("punk rock", 15),
            new AbstractMap.SimpleEntry<>("power pop", 8)
        );
        List<Map.Entry<String, Integer>> mbTags = Arrays.asList(
            new AbstractMap.SimpleEntry<>("5646873", 99),
            new AbstractMap.SimpleEntry<>("seen live", 50),
            new AbstractMap.SimpleEntry<>("grunge", 4)
        );
        String mb = GenreFilter.fromMusicBrainz(mbGenres, mbTags, 4);
        require(!mb.contains("5646873") && !mb.toLowerCase(Locale.ROOT).contains("seen live"),
            "MusicBrainz rejects numeric ID and non-musical tags");
        require(mb.contains("Punk") && mb.contains("Grunge"), "MusicBrainz preserves genres + recognized musical tag");

        // 2. TH-AUDIO-010: PlaybackTimeline & SeekController
        PlaybackTimeline.SeekController sc = new PlaybackTimeline.SeekController();
        require(sc.uiState() == PlaybackTimeline.UI_UNAVAILABLE, "initial state Unavailable");

        PlaybackTimeline t1 = new PlaybackTimeline(1, "trackA", 1, 200_000, 50_000, 1000, 1.0,
            PlaybackTimeline.STATE_PLAYING, 0, 0, 0, false);
        require(sc.applySnapshot(t1, 1000) && sc.uiState() == PlaybackTimeline.UI_FOLLOWING, "enters Following");
        require(sc.displayedMs(1500) == 50_500, "monotonic audible projection");

        sc.beginDrag(0.8);
        require(sc.uiState() == PlaybackTimeline.UI_DRAGGING && sc.displayedMs(1600) == 160_000, "Dragging holds thumb");
        long target = sc.commitDrag(0.25, 1700);
        require(target == 50_000 && sc.uiState() == PlaybackTimeline.UI_PENDING, "backward seek enters Pending");

        // Stale remote poll does not pull back while Pending
        PlaybackTimeline stale = new PlaybackTimeline(1, "trackA", 2, 200_000, 52_000, 1800, 1.0,
            PlaybackTimeline.STATE_PLAYING, 0, 0, 0, false);
        sc.applySnapshot(stale, 1800);
        require(sc.uiState() == PlaybackTimeline.UI_PENDING && sc.displayedMs(1800) == 50_000, "stale poll ignored in Pending");

        // ACK moves to Settling
        PlaybackTimeline ack = new PlaybackTimeline(1, "trackA", 3, 200_000, 50_100, 1900, 1.0,
            PlaybackTimeline.STATE_PLAYING, sc.pendingSeekId(), 0, 0, false);
        sc.applySnapshot(ack, 1900);
        require(sc.uiState() == PlaybackTimeline.UI_SETTLING, "ACK transitions to Settling");

        // Crossfade handoff to trackB already at 4000 ms (no artificial reset to 0)
        PlaybackTimeline handoff = new PlaybackTimeline(1, "trackB", 4, 180_000, 4_000, 2600, 1.0,
            PlaybackTimeline.STATE_PLAYING, 0, 12, 0, false);
        sc.applySnapshot(handoff, 2600);
        require(sc.uiState() == PlaybackTimeline.UI_FOLLOWING && sc.displayedMs(2600) == 4_000,
            "handoff adopts trackB audibleMs without reset to 0");

        // LED contract (bulbReached)
        require(!PlaybackTimeline.bulbReached(0, 16, 0f), "0% lights 0 bulbs");
        require(PlaybackTimeline.bulbReached(0, 16, 0.05f) && !PlaybackTimeline.bulbReached(15, 16, 0.5f),
            "bulbs strictly follow fraction");
        require(PlaybackTimeline.bulbReached(15, 16, 1f), "100% lights last bulb");
        require(!PlaybackTimeline.bulbReached(10, 16, 0.2f), "backward seek turns trailing bulbs off");

        if (failures > 0) {
            System.out.println(failures + " Java living core check(s) failed");
            System.exit(1);
        }
        System.out.println("PASS Java living core checks: GenreFilter + PlaybackTimeline/SeekController/bulbReached");
    }
}
