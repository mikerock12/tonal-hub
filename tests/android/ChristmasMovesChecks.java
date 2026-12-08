package app.tonal.android;

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Host JVM checks (no Android SDK) for the Christmas 0.23.2 rules: pose → clip, tap
 * reactions and their lengths against santa-clips.json and the Windows QML, the touch
 * squash, and the gold/silver seek star. Run from the repository root.
 */
public final class ChristmasMovesChecks {
    private static int failures = 0;

    private static void require(boolean ok, String what) {
        if (!ok) {
            System.out.println("FAIL " + what);
            failures++;
        }
    }

    private static long manifestCycleMs(String manifest, String clipId) {
        Matcher m = Pattern.compile("\"id\"\\s*:\\s*\"" + Pattern.quote(clipId) + "\"[^}]*?\"frames\"\\s*:\\s*(\\d+)\\s*,\\s*\"durationMs\"\\s*:\\s*(\\d+)",
            Pattern.DOTALL).matcher(manifest);
        return m.find() ? Long.parseLong(m.group(1)) * Long.parseLong(m.group(2)) : -1L;
    }

    public static void main(String[] args) throws Exception {
        Path root = Paths.get(args.length > 0 ? args[0] : ".");
        Path assets = root.resolve("android/app/src/main/assets");
        String manifest = new String(Files.readAllBytes(assets.resolve("seasonal/santa-clips.json")), StandardCharsets.UTF_8);
        String qml = new String(Files.readAllBytes(root.resolve("qml/companion/ChristmasSanta.qml")), StandardCharsets.UTF_8);

        // 1. Every engine pose (0..13) has a clip that ships in the APK.
        for (int pose = 0; pose <= 13; pose++) {
            String clip = ChristmasMoves.clipAssetForPose(pose);
            require(Files.isRegularFile(assets.resolve(clip)), "pose " + pose + " clip exists: " + clip);
        }
        require(ChristmasMoves.clipAssetForPose(ChristmasMoves.POSE_BEER).endsWith("santa_beer.webp"), "beer clip");
        require(ChristmasMoves.clipAssetForPose(ChristmasMoves.POSE_GUITAR).endsWith("santa_guitar.webp"), "guitar clip");
        require(ChristmasMoves.clipAssetForPose(ChristmasMoves.POSE_SING).endsWith("santa_sing.webp"), "sing clip");
        require(ChristmasMoves.clipAssetForPose(ChristmasMoves.POSE_TICKLE).endsWith("santa_tickle.webp"), "tickle clip");
        require(ChristmasMoves.clipAssetForPose(99).equals(ChristmasMoves.DEFAULT_CLIP), "unknown pose keeps the original clip");
        require(ChristmasMoves.isUrgentPose(ChristmasMoves.POSE_TICKLE) && !ChristmasMoves.isUrgentPose(ChristmasMoves.POSE_GUITAR),
            "tickle switches at once; choreography clips wait");

        // 2. Reaction length = one clip cycle (two for tickles), same numbers as the Windows QML.
        String[][] reactions = {{"accent", "4"}, {"farewell", "7"}, {"beer", "10"}, {"guitar", "11"}, {"sing", "12"}, {"tickle", "13"}};
        for (String[] r : reactions) {
            int pose = Integer.parseInt(r[1]);
            long cycle = manifestCycleMs(manifest, r[0]);
            long expected = pose == ChristmasMoves.POSE_TICKLE ? 2 * cycle : cycle;
            require(cycle > 0 && ChristmasMoves.reactionMs(pose) == expected, r[0] + " reaction lasts its clip (" + expected + " ms)");
            long qmlCycle = expected / (pose == ChristmasMoves.POSE_TICKLE ? 2 : 1);
            require(qml.contains("\"" + r[0] + "\": " + qmlCycle), r[0] + " has the same length in ChristmasSanta.qml");
        }

        // 3. Tap draw: 30% tickle, 70% after a quick repeat; otherwise one of five reactions.
        require(ChristmasMoves.pickReaction(0.29, 0.5, false) == ChristmasMoves.POSE_TICKLE, "low roll tickles");
        require(ChristmasMoves.pickReaction(0.31, 0.5, false) != ChristmasMoves.POSE_TICKLE, "30% threshold");
        require(ChristmasMoves.pickReaction(0.69, 0.5, true) == ChristmasMoves.POSE_TICKLE, "quick repeats tickle more");
        boolean[] seen = new boolean[14];
        for (int i = 0; i < 100; i++) seen[ChristmasMoves.pickReaction(0.99, i / 100.0, false)] = true;
        require(seen[4] && seen[7] && seen[10] && seen[11] && seen[12], "all five tap reactions are reachable");
        require(ChristmasMoves.pickReaction(0.99, 1.0, false) != 0, "pick 1.0 stays in range");
        require(ChristmasMoves.showsBalloon(ChristmasMoves.POSE_TICKLE) && ChristmasMoves.showsBalloon(ChristmasMoves.POSE_SING)
            && !ChristmasMoves.showsBalloon(ChristmasMoves.POSE_BEER), "balloon only for tickle and song");

        // 4. Touch squash returns to 1 and stays within 0.9..1.05.
        float min = 2f, max = 0f;
        for (long t = 0; t <= 400; t += 5) {
            float v = ChristmasMoves.squashAt(t);
            min = Math.min(min, v);
            max = Math.max(max, v);
        }
        require(Math.abs(min - 0.9f) < 0.01f && Math.abs(max - 1.05f) < 0.01f, "squash range 0.9..1.05");
        require(ChristmasMoves.squashAt(-1) == 1f && ChristmasMoves.squashAt(ChristmasMoves.SQUASH_MS) == 1f, "squash ends at 1");

        // 5. Seek star: gold at 0 s, silver at 3.5 s, back to gold at 7 s; turns 20°/s.
        require(ChristmasMoves.starSilver(0f) < 0.001f, "star starts gold");
        require(ChristmasMoves.starSilver(3.5f) > 0.999f, "star is silver halfway");
        require(ChristmasMoves.starSilver(7f) < 0.001f, "star is gold again after 7 s");
        require(Math.abs(ChristmasMoves.starSpin(1f) - 20f) < 1e-4f && ChristmasMoves.starSpin(18f) < 1e-3f, "star spins 20°/s");
        require(qml.length() > 0, "QML read");

        if (failures > 0) {
            System.out.println(failures + " christmas check(s) failed");
            System.exit(1);
        }
        System.out.println("PASS christmas moves: 14 pose clips, 6 reaction lengths = manifest = QML, tap draw, squash, gold/silver star");
    }
}
