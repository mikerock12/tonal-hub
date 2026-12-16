package app.tonal.android;

import java.time.LocalDateTime;
import java.util.HashSet;

/** Host JVM + libtonal_muse. Does not need a device or a music account. */
public class ViradaChecks {
    private static void check(boolean ok,String detail) {
        if(!ok) throw new AssertionError(detail);
    }
    public static void main(String[] args) {
        for(int year : new int[]{2027,2028,2029}){
            LocalDateTime midnight=LocalDateTime.of(year,1,1,0,0);
            for(int i=-12;i<=17;i++) {
                int expected=i < -10 || i >= 15 ? -10001 : i*1000;
                check(ViradaClock.elapsed(midnight.plusSeconds(i))==expected,"calendar "+i);
            }
        }
        LocalDateTime natal=LocalDateTime.of(2026,12,25,0,0);
        check(ViradaClock.elapsed(natal.minusSeconds(10),true)==-10000,"Christmas countdown");
        check(ViradaClock.elapsed(natal.minusNanos(1),true)==-1,"Christmas last frame");
        check(ViradaClock.elapsed(natal,true)==0 && ViradaClock.elapsed(natal)==-10001,"Christmas only");
        check(ViradaClock.elapsed(natal.plusSeconds(15),true)==-10001,"Christmas ends");
        check(TransitionNative.READY && LivingNative.READY,"native library required");
        check(TransitionNative.IDS.length==11 && TransitionNative.NAMES.length==11
            && TransitionNative.DESCRIPTIONS.length==11,"complete transition catalog");
        // Percorre cada resíduo da operação módulo para todas as faixas anteriores.
        for(int last=0; last<=11; last++){
            HashSet<Integer> bag=new HashSet<>();
            for (int j=0; j<110; ++j) {
                int next=TransitionNative.pickRandom(last,j);
                check(next!=last && next>=0 && next<11,"random effect");
                bag.add(next);
            }
            check(bag.size()==(last==11 ? 11 : 10),"all eligible effects in random");
        }
        float[] f=new float[1260];
        check(LivingNative.viradaFrame(f,1200,2027,360,740,true) && f[0]==4 && f[3]>0,"year");
        check(!LivingNative.viradaFrame(new float[30],1,2027,740,360,true),"short buffer");
        check(LivingNative.christmasFrame(f,3000,360,760)>18,"airborne gifts");
        check(LivingNative.christmasFrame(f,15000,360,760)==0,"flight ends");
        long mix=TransitionNative.create(44100);
        try {
            for(int i=0;i<11;i++){
                check(TransitionNative.index(TransitionNative.IDS[i])==i,"index");
                check(TransitionNative.arm(mix,i,441000,176400,176400,true,1,false),"arm "+i);
                TransitionNative.reset(mix);
            }
        } finally {TransitionNative.destroy(mix);}
        long scene=LivingNative.createScene(11);
        try {
            float[] particles=new float[2400], state=new float[64];
            LivingNative.setLyricMode(scene,"Virada no Guaíba","tonal");
            for(boolean calm : new boolean[]{false,true}){
                LivingNative.configure(scene,3,1,1f,30,false,calm,true,1f,true,false,false,
                    true,1f,0,false,.3f,false,true,true,true,0,true);
                int n=LivingNative.step(scene,.033f,44100,false,500,particles,state);
                check(calm ? n==0 : n>0 && n<=300,"particle budget");
            }
        } finally {LivingNative.destroyScene(scene);}
        System.out.println("PASS Virada JNI, 90 clock boundaries, 11 effects and reduced motion");
    }
}
