package app.tonal.android;

import java.time.LocalDateTime;

final class ViradaClock {
    private ViradaClock() {}

    static int elapsed(LocalDateTime now) { return elapsed(now,false); }
    static int elapsed(LocalDateTime now, boolean christmas) {
        int ms = (int)(now.toLocalTime().toNanoOfDay()/1_000_000L);
        if (now.getMonthValue()==12 && now.getDayOfMonth()==(christmas ? 24 : 31) && ms>=86_390_000)
            return ms-86_400_000;
        if (now.getMonthValue()==(christmas ? 12 : 1) && now.getDayOfMonth()==(christmas ? 25 : 1) && ms<15_000)
            return ms;
        return -10001;
    }
}
