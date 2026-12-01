package app.tonal.android;

import java.nio.file.Files;
import java.nio.file.Path;

public final class SpotifyCatalogPolicyChecks {
    private static int checks;
    private static void check(boolean value,String message){if(!value)throw new AssertionError(message);checks++;}
    public static void main(String[] args) throws Exception {
        long[] now={1000};SpotifyCatalogPolicy policy=new SpotifyCatalogPolicy(()->now[0]);
        String url="https://api.spotify.com/v1/artists/band/albums?include_groups=album&limit=10";
        policy.remember(url,"albums");check("albums".equals(policy.cached(url)),"revisit cache");
        check(policy.cached(url.replace("=album&","=single&"))==null,"categories mixed");
        policy.remember("https://api.spotify.com/v1/me/tracks","private");check(policy.cached("https://api.spotify.com/v1/me/tracks")==null,"private data cached");
        var wall=new long[]{1_800_000_000_000L};
        var saved=new String[]{""};
        var coordinator=new SpotifyRequestCoordinator(()->wall[0],()->now[0],"",state->saved[0]=state);
        var source=SpotifyCatalogPolicy.scope("GET",url);
        var other=SpotifyCatalogPolicy.scope("GET","https://api.spotify.com/v1/albums/record?market=BR");
        var scoped=coordinator.observe(SpotifyRequestCoordinator.Reason.ENDPOINT_LIMIT,source,7200,wall[0]);
        check(coordinator.blocked(other)==null,"explicit endpoint limit blocked unrelated endpoint");
        check(coordinator.blocked(SpotifyCatalogPolicy.scope("GET",url.replace("/band/","/other/")))==scoped,"ID bypassed service wait");
        var quota=coordinator.observe(SpotifyRequestCoordinator.Reason.QUOTA_EXCEEDED,"GET /v1/search",63367,wall[0]);
        check(coordinator.blocked(other)==quota&&coordinator.remaining(quota)==63367,"quota wait not shared or truncated");
        check(quota.deadlineEpoch==wall[0]+63367000&&quota.retryAfter==63367,"precision lost");
        check("albums".equals(policy.cached(url)),"cache unavailable while blocked");
        int epoch=policy.epoch();policy.clear();check(policy.cached(url)==null&&coordinator.blocked(other)==quota,"logout erased cooldown");
        policy.remember(url,"late previous account",epoch);check(policy.cached(url)==null,"late response repopulated cleared cache");
        now[0]+=3600000;wall[0]+=3600000;
        var restarted=new SpotifyRequestCoordinator(()->wall[0],()->now[0],saved[0],state->saved[0]=state);
        check(restarted.remaining(restarted.blocked(other))==59767,"restart did not subtract real elapsed time");
        wall[0]+=900000000L;
        var skew=new SpotifyRequestCoordinator(()->wall[0],()->now[0],saved[0],state->{});
        check(skew.remaining(skew.blocked(other))==59767,"forward clock adjustment bypassed wait");
        wall[0]-=900000000L;
        restarted.observe(SpotifyRequestCoordinator.Reason.RATE_LIMIT,other,1,wall[0]);
        check(restarted.remaining(restarted.blocked(other))==59767,"short response shortened active cooldown");
        now[0]+=59767000;wall[0]+=59767000;
        check(restarted.blocked(other)==null,"cooldown failed to expire");
        var unknown=restarted.observe(SpotifyRequestCoordinator.Reason.UNKNOWN_429,source,-1,wall[0]);
        check(restarted.blocked(other)==unknown&&!restarted.mayProbe(unknown),"invalid wait can probe immediately");
        now[0]+=60000;
        check(restarted.blocked(other)==unknown&&restarted.mayProbe(unknown),"manual probe did not unlock");
        check(restarted.admissionDelay(true)==0&&restarted.admissionDelay(true)>0,"mass is not serialized");
        check(restarted.admissionDelay(false)==0,"mass did not reserve foreground capacity");
        restarted.release(true);
        check(restarted.admissionDelay(true)>0,"mass did not yield to interactive work");
        restarted.release(false);
        restarted.completeProbe(unknown,200);
        check(restarted.blocked(other)==null,"successful manual probe did not clear indefinite wait");
        now[0]+=30000;
        for(int i=0;i<24;i++){check(restarted.admissionDelay(true)==0,"bulk window early stop");restarted.release(true);}
        check(restarted.admissionDelay(true)==30000,"bulk exceeded local window");
        check(restarted.admissionDelay(false)==0,"bulk budget blocked interactive work");restarted.release(false);
        check(SpotifyRequestCoordinator.retryAfter("63367",null,0)==63367,"seconds header");
        check(SpotifyRequestCoordinator.retryAfter("Wed, 21 Oct 2015 07:28:10 GMT","Wed, 21 Oct 2015 07:28:00 GMT",wall[0])==10,"HTTP date and clock skew");
        check(SpotifyRequestCoordinator.retryAfter("999999999999999999999999999999",null,0)==Long.MAX_VALUE,"overflow");
        check(SpotifyRequestCoordinator.retryAfter("-1",null,0)==-1&&SpotifyRequestCoordinator.retryAfter(null,null,0)==-1,"invalid header");
        check(SpotifyRequestCoordinator.Reason.fromWire("")==SpotifyRequestCoordinator.Reason.UNKNOWN_429,"unknown 429 reason");
        check(SpotifyRequestCoordinator.message(quota.reason,63367,true).endsWith("17 horas, 36 minutos e 7 segundos."),"screen reader phrase");
        check(SpotifyRequestCoordinator.message(unknown.reason,-1,false).equals("Spotify limitou as consultas. Prazo de liberação não informado."),"no invented release time");
        for(String line:Files.readAllLines(Path.of("tests/spotify/retry-durations.tsv"))){
            var fields=line.split("\t",2);
            check(SpotifyRequestCoordinator.duration(Long.parseLong(fields[0]),false).equals(fields[1]),"display fixture "+fields[0]);
        }
        policy.remember(url,"albums");now[0]+=600000;check(policy.cached(url)==null,"TTL expiration");
        for(int i=0;i<33;i++)policy.remember(url+"&offset="+i,"page"+i);
        check(policy.cached(url+"&offset=0")==null&&"page32".equals(policy.cached(url+"&offset=32")),"bounded pages");
        policy.remember(url,"x".repeat(65537));check(policy.cached(url)==null,"oversize page cached");

        // 0.19.1: reboot detection using bootCount prevents extended lockouts after reboot
        var bootSaved=new String[]{""};
        long[] bootWall={1_800_000_000_000L}, bootMono={600_000L};
        var beforeReboot=new SpotifyRequestCoordinator(()->bootWall[0],()->bootMono[0],10,"",s->bootSaved[0]=s);
        beforeReboot.observe(SpotifyRequestCoordinator.Reason.QUOTA_EXCEEDED,"GET /v1/me/player",21_600,bootWall[0]);
        check(beforeReboot.activeBlock()!=null,"activeBlock missing during lockout");
        // Reboot occurred (bootCount 10 -> 11) and new uptime (1_200_000) exceeds old reference (600_000):
        // must still subtract real wall elapsed time (5 hours) rather than clamping by steady - reference.
        bootWall[0]+=5L*3600_000L; bootMono[0]=1_200_000L;
        var afterReboot=new SpotifyRequestCoordinator(()->bootWall[0],()->bootMono[0],11,bootSaved[0],s->bootSaved[0]=s);
        var rbBlock=afterReboot.activeBlock();
        check(rbBlock!=null&&afterReboot.remaining(rbBlock)==3600,"reboot froze cooldown countdown");
        // Same boot (bootCount 11 -> 11) still rejects forward wall clock tampering.
        bootWall[0]+=900_000_000L;
        var sameBootTamper=new SpotifyRequestCoordinator(()->bootWall[0],()->bootMono[0],11,bootSaved[0],s->{});
        check(sameBootTamper.remaining(sameBootTamper.activeBlock())==3600,"same boot accepted wall clock jump");
        bootWall[0]-=900_000_000L;
        // Switching Client ID clears cooldown; empty-save stays clean.
        afterReboot.clearForClientChange();
        check(afterReboot.activeBlock()==null&&bootSaved[0].isEmpty(),"clientId change kept old cooldown");
        var clockCheck=beforeReboot.unlockClock(3600);
        check(clockCheck.matches("([0-9]{2}/[0-9]{2} )?[0-9]{2}:[0-9]{2}"),"unlock clock format invalid: "+clockCheck);

        // 0.19.1: SpotifySessionCache fresh hits, uncacheable endpoints, stale-while-429 fallback, mutations & persistence
        long[] scWall={1_800_000_000_000L};
        SpotifySessionCache sc=new SpotifySessionCache(()->scWall[0]);
        String playlistsUrl="https://api.spotify.com/v1/me/playlists?limit=20";
        String albumUrl="https://api.spotify.com/v1/albums/abc1234567890123456789";
        String playerUrl="https://api.spotify.com/v1/me/player";
        String queueUrl="https://api.spotify.com/v1/me/player/queue";
        String searchUrl="https://api.spotify.com/v1/search?type=track&q=muffs";
        check(sc.remember(playlistsUrl,"{\"items\":[{\"id\":\"p1\"}]}"),"playlists not cached");
        check(sc.remember(albumUrl,"{\"id\":\"abc\",\"tracks\":{\"items\":[1,2]}}"),"album not cached");
        check(!sc.remember(playerUrl,"{\"is_playing\":true}"),"real-time me/player must never be cached");
        check(!sc.remember(queueUrl,"{\"queue\":[]}"),"real-time queue must never be cached");
        check(!sc.remember(searchUrl,"{\"tracks\":{}}"),"ad-hoc search must never be cached");
        check("{\"items\":[{\"id\":\"p1\"}]}".equals(sc.cachedFresh(playlistsUrl)),"fresh session cache miss");
        scWall[0]+=6L*60_000L; // past 5-min playlist fresh TTL, still inside 10-min album TTL & 7-day stale window
        check(sc.cachedFresh(playlistsUrl)==null,"expired playlist stayed fresh");
        check(sc.cachedStale(playlistsUrl)!=null,"stale fallback missing for 429 recovery");
        check(sc.cachedFresh(albumUrl)!=null,"10-min album TTL expired early");
        String serialized=sc.serialize();
        SpotifySessionCache restored=new SpotifySessionCache(()->scWall[0]);
        restored.restore(serialized);
        check(restored.cachedStale(playlistsUrl)!=null&&restored.cachedFresh(albumUrl)!=null,"session cache restore lost entries");
        restored.invalidateForMutation("POST","https://api.spotify.com/v1/me/playlists");
        check(restored.cachedStale(playlistsUrl)==null&&restored.cachedFresh(albumUrl)!=null,"mutation invalidation wrong scope");
        restored.clear();
        check(restored.cachedStale(albumUrl)==null,"session cache survived clear()");
        System.out.println("SPOTIFY_CATALOG_POLICY_PASS: "+checks+" checks");
    }
}
