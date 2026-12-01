package app.tonal.android;

import java.time.ZonedDateTime;
import java.time.format.DateTimeFormatter;
import java.util.ArrayDeque;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.function.Consumer;
import java.util.function.LongSupplier;

/** Operational state only. The token, request URL and response body never enter persistence. */
final class SpotifyRequestCoordinator {
    static final long UNKNOWN_PROBE_MS = 60_000;
    private static final long WINDOW_MS = 30_000;
    private static final int MASS_PER_WINDOW = 24;
    private final LongSupplier wall, monotonic;
    private final int bootCount;
    private final Consumer<String> persist;
    private final LinkedHashMap<String, Block> blocks = new LinkedHashMap<>();
    private final ArrayDeque<Long> starts = new ArrayDeque<>();
    private boolean massInFlight;
    private int foregroundInFlight;

    enum Reason {
        QUOTA_EXCEEDED, RATE_LIMIT, ENDPOINT_LIMIT, UNKNOWN_429;

        static Reason fromWire(String value) {
            try { return valueOf(value); }
            catch (IllegalArgumentException ignored) { return UNKNOWN_429; }
        }
    }

    static final class Block {
        final Reason reason;
        final String family;
        final long retryAfter, receivedAt, deadlineEpoch, receivedMonotonic;
        final long start, waitMillis, baseWall, baseElapsed;
        final int bootCount;

        Block(Reason reason, String family, long retryAfter, long receivedAt,
              long deadlineEpoch, long receivedMonotonic, long start, long waitMillis) {
            this(reason, family, retryAfter, receivedAt, deadlineEpoch, receivedMonotonic, start, waitMillis, -1, receivedAt, 0);
        }

        Block(Reason reason, String family, long retryAfter, long receivedAt,
              long deadlineEpoch, long receivedMonotonic, long start, long waitMillis,
              int bootCount, long baseWall, long baseElapsed) {
            this.reason = reason;
            this.family = family;
            this.retryAfter = retryAfter;
            this.receivedAt = receivedAt;
            this.deadlineEpoch = deadlineEpoch;
            this.receivedMonotonic = receivedMonotonic;
            this.start = start;
            this.waitMillis = waitMillis;
            this.bootCount = bootCount;
            this.baseWall = baseWall;
            this.baseElapsed = baseElapsed;
        }
    }

    SpotifyRequestCoordinator(LongSupplier wall, LongSupplier monotonic, String saved,
                              Consumer<String> persist) {
        this(wall, monotonic, -1, saved, persist);
    }

    SpotifyRequestCoordinator(LongSupplier wall, LongSupplier monotonic, int bootCount, String saved,
                              Consumer<String> persist) {
        this.wall = wall;
        this.monotonic = monotonic;
        this.bootCount = bootCount;
        this.persist = persist;
        if (saved == null || saved.isEmpty()) return;
        boolean resavedAfterReboot = false;
        for (String line : saved.split("\n", 66)) {
            String[] fields = line.split("\\|", -1);
            boolean v1 = fields.length == 7 && fields[0].equals("1");
            boolean v2 = fields.length == 10 && fields[0].equals("2");
            if ((!v1 && !v2) || !fields[2].matches("[A-Z]+ /v1/[A-Za-z_/:]+")) continue;
            try {
                Reason reason = Reason.valueOf(fields[1]);
                long retry = Long.parseLong(fields[3]), received = Long.parseLong(fields[4]);
                long until = Long.parseLong(fields[5]), reference = Long.parseLong(fields[6]);
                int savedBoot = v2 ? Integer.parseInt(fields[7]) : -1;
                long baseWall = v2 ? Long.parseLong(fields[8]) : received;
                long baseElapsed = v2 ? Long.parseLong(fields[9]) : 0;
                if (received <= 0 || until < received || retry < -1 || reference < 0 || baseWall < received || baseElapsed < 0) continue;
                long now = wall.getAsLong(), steady = monotonic.getAsLong();
                long amount = retry < 0 ? UNKNOWN_PROBE_MS : multiplySeconds(retry);
                boolean rebooted = savedBoot >= 0 && this.bootCount >= 0 && savedBoot != this.bootCount;
                long elapsed;
                int nextBoot = savedBoot;
                long nextBaseWall = baseWall, nextBaseElapsed = baseElapsed, nextRef = reference;
                if (rebooted) {
                    elapsed = Math.max(baseElapsed, now - received);
                    nextBoot = this.bootCount;
                    nextBaseWall = Math.max(received, now);
                    nextBaseElapsed = elapsed;
                    nextRef = steady;
                    resavedAfterReboot = true;
                } else {
                    long deltaWall = Math.max(0, now - baseWall);
                    long clampedDelta = steady >= reference ? Math.min(deltaWall, steady - reference) : deltaWall;
                    elapsed = baseElapsed + clampedDelta;
                }
                long remaining = amount == Long.MAX_VALUE ? amount : Math.max(0, amount - elapsed);
                if (remaining == 0 && retry >= 0) continue;
                Block block = new Block(reason, fields[2], retry, received, until, nextRef, steady, remaining,
                    nextBoot, nextBaseWall, nextBaseElapsed);
                blocks.put(key(block), block);
            } catch (IllegalArgumentException ignored) { }
        }
        if (resavedAfterReboot) save();
    }

    static long retryAfter(String raw, String serverDate, long receivedAt) {
        if (raw == null) return -1;
        String value = raw.trim();
        if (value.matches("[0-9]+")) {
            try { return Long.parseLong(value); }
            catch (NumberFormatException overflow) { return Long.MAX_VALUE; }
        }
        long target = httpDate(value), server = httpDate(serverDate);
        if (target < 0) return -1;
        return seconds(Math.max(0, target - (server >= 0 ? server : receivedAt)));
    }

    private static long httpDate(String value) {
        if (value == null) return -1;
        try { return ZonedDateTime.parse(value.trim(), DateTimeFormatter.RFC_1123_DATE_TIME).toInstant().toEpochMilli(); }
        catch (RuntimeException ignored) { return -1; }
    }

    private static long multiplySeconds(long seconds) {
        return seconds > Long.MAX_VALUE / 1_000 ? Long.MAX_VALUE : seconds * 1_000;
    }
    private static long seconds(long millis) { return millis / 1_000 + (millis % 1_000 == 0 ? 0 : 1); }
    private static long deadline(long now, long wait) { return wait > Long.MAX_VALUE - now ? Long.MAX_VALUE : now + wait; }
    private static String key(Block block) { return block.reason == Reason.ENDPOINT_LIMIT ? block.family : "*"; }
    private long remainingMillis(Block block) {
        return Math.max(0, block.waitMillis - Math.max(0, monotonic.getAsLong() - block.start));
    }
    long remaining(Block block) { return seconds(remainingMillis(block)); }

    synchronized Block observe(Reason reason, String family, long retryAfter, long receivedAt) {
        long duration = retryAfter < 0 ? UNKNOWN_PROBE_MS : multiplySeconds(retryAfter);
        if (!family.matches("[A-Z]+ /v1/[A-Za-z_/:]+")) family = "GET /v1/other";
        blocks.values().removeIf(block -> block.retryAfter >= 0 && remainingMillis(block) == 0);
        if (blocks.size() >= 64) reason = reason == Reason.ENDPOINT_LIMIT ? Reason.UNKNOWN_429 : reason;
        long now = monotonic.getAsLong();
        Block next = new Block(reason, family, retryAfter, receivedAt, deadline(receivedAt, duration), now, now, duration,
            bootCount, receivedAt, 0);
        Block previous = blocks.get(key(next));
        if (previous == null || duration >= remainingMillis(previous)
            || previous.retryAfter >= 0 && retryAfter < 0 && remainingMillis(previous) == 0)
            blocks.put(key(next), next);
        save();
        return next;
    }

    synchronized Block blocked(String family) {
        Block global = active("*"), scoped = active(family);
        if (global == null) return scoped;
        if (scoped == null || remainingMillis(global) >= remainingMillis(scoped)) return global;
        return scoped;
    }

    synchronized Block activeBlock() {
        Block global = active("*");
        if (global != null) return global;
        Block longest = null;
        for (Block block : blocks.values()) {
            if (block.retryAfter >= 0 && remainingMillis(block) == 0) continue;
            if (longest == null || remainingMillis(block) > remainingMillis(longest)) longest = block;
        }
        return longest;
    }

    synchronized void clearForClientChange() {
        if (blocks.isEmpty()) return;
        blocks.clear();
        save();
    }

    String unlockClock(long remainingSeconds) {
        if (remainingSeconds <= 0) return "";
        long addMs = remainingSeconds > Long.MAX_VALUE / 1_000 ? 86_400_000L * 30L : remainingSeconds * 1_000L;
        long now = wall.getAsLong();
        long target = addMs > Long.MAX_VALUE - now ? now : now + addMs;
        var zone = java.time.ZoneId.systemDefault();
        var nowTime = java.time.Instant.ofEpochMilli(now).atZone(zone);
        var unlockTime = java.time.Instant.ofEpochMilli(target).atZone(zone);
        if (unlockTime.toLocalDate().equals(nowTime.toLocalDate())) {
            return unlockTime.format(DateTimeFormatter.ofPattern("HH:mm", Locale.ROOT));
        }
        return unlockTime.format(DateTimeFormatter.ofPattern("dd/MM HH:mm", Locale.ROOT));
    }
    synchronized Block importBlock() {
        Block longest = null;
        for (String family : new String[]{"GET /v1/search","GET /v1/artists/:id/albums","GET /v1/albums/:id/tracks"}) {
            Block next = blocked(family);
            if (next != null && (longest == null || remainingMillis(next) > remainingMillis(longest))) longest = next;
        }
        return longest;
    }

    private Block active(String key) {
        Block block = blocks.get(key);
        return block != null && (block.retryAfter < 0 || remainingMillis(block) > 0) ? block : null;
    }

    synchronized boolean mayProbe(Block block) {
        return block != null && block.retryAfter < 0 && remainingMillis(block) == 0 && !massInFlight;
    }

    synchronized void completeProbe(Block block, int status) {
        if (block == null || blocks.get(key(block)) != block) return;
        if (status >= 200 && status < 300) {
            blocks.remove(key(block));
            save();
        } else if (status != 429) {
            observe(block.reason, block.family, -1, wall.getAsLong());
        }
    }

    // Interactive work has reserved capacity. One bulk lookup can be in flight, and it yields
    // while a foreground request is active. Delayed admissions are rechecked before dispatch.
    synchronized long admissionDelay(boolean mass) {
        long now = monotonic.getAsLong();
        while (!starts.isEmpty() && now - starts.peekFirst() >= WINDOW_MS) starts.removeFirst();
        if (mass && (massInFlight || foregroundInFlight > 0)) return 250;
        if (mass && starts.size() >= MASS_PER_WINDOW) return WINDOW_MS - (now - starts.peekFirst());
        if (mass) massInFlight = true;
        else foregroundInFlight++;
        starts.addLast(now);
        if (starts.size() > MASS_PER_WINDOW) starts.removeFirst();
        return 0;
    }

    synchronized void release(boolean mass) {
        if (mass) massInFlight = false;
        else foregroundInFlight--;
    }

    private void save() {
        StringBuilder out = new StringBuilder();
        for (Block block : blocks.values()) out.append("2|").append(block.reason).append('|')
            .append(block.family).append('|').append(block.retryAfter).append('|')
            .append(block.receivedAt).append('|').append(block.deadlineEpoch).append('|')
            .append(block.receivedMonotonic).append('|').append(block.bootCount).append('|')
            .append(block.baseWall).append('|').append(block.baseElapsed).append('\n');
        persist.accept(out.toString());
    }

    static String duration(long value, boolean spoken) {
        long days = value / 86_400, hours = value / 3_600 % 24, minutes = value / 60 % 60, seconds = value % 60;
        if (spoken) {
            String prefix = (days == 0 ? "" : units(days, "dia", "dias") + ", ")
                + (hours == 0 && days == 0 ? "" : units(hours, "hora", "horas") + ", ");
            if (minutes != 0 || !prefix.isEmpty()) prefix += units(minutes, "minuto", "minutos") + " e ";
            return prefix + units(seconds, "segundo", "segundos");
        }
        if (days != 0) return units(days, "dia", "dias") + String.format(Locale.ROOT, " %02d h %02d min %02d s", hours, minutes, seconds);
        if (hours != 0) return String.format(Locale.ROOT, "%d h %02d min %02d s", hours, minutes, seconds);
        if (minutes != 0) return String.format(Locale.ROOT, "%d min %02d s", minutes, seconds);
        return seconds + " s";
    }

    private static String units(long count, String singular, String plural) {
        return count + " " + (count == 1 ? singular : plural);
    }

    static String message(Reason reason, long seconds, boolean spoken) {
        if (seconds < 0)
            return reason == Reason.QUOTA_EXCEEDED
                ? "Quota de consultas do Spotify esgotada. Prazo de liberação não informado."
                : "Spotify limitou as consultas. Prazo de liberação não informado.";
        if (seconds == 0) return "Você já pode tentar novamente.";
        return (reason == Reason.QUOTA_EXCEEDED ? "Quota de consultas do Spotify esgotada. Novas tentativas em "
            : "Spotify temporariamente limitado. Tente novamente em ") + duration(seconds, spoken) + ".";
    }
}
