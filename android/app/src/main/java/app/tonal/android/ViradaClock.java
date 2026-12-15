package app.tonal.android;

import java.time.LocalDateTime;

final class ViradaClock {
    private ViradaClock() {}

    static int elapsed(LocalDateTime now) {
        int ms = (int)(now.toLocalTime().toNanoOfDay()/1_000_000L);
        if (now.getMonthValue()==12 && now.getDayOfMonth()==31 && ms>=86_390_000)
            return ms-86_400_000;
        if (now.getMonthValue()==1 && now.getDayOfMonth()==1 && ms<15_000)
            return ms;
        return -10001;
    }
}
