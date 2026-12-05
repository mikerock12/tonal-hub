package app.tonal.android;
import org.json.*;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.util.*;

/**
 * 0.22.1 regression, reachable only through the debuggable test fixture: a track the engine reports
 * before its metadata is known must never be saved as "Faixa Spotify • <id>", older placeholder
 * titles are shown neutrally and flagged for repair, and the queue window of the shared C++ core
 * draws Random from the whole collection. Writes track-placeholder-checks.json.
 */
final class DebugTrackChecks {
    private static void require(boolean ok,String why){if(!ok)throw new AssertionError(why);}
    static void run(MainActivity host,MusicStore store){
        if(!BuildConfig.DEBUG)return;
        JSONObject report=new JSONObject();
        File out=new File(host.getExternalFilesDir(null),"track-placeholder-checks.json");
        try{
            int checks=0;
            String run=Long.toString(System.currentTimeMillis(),36);
            String uri="spotify:track:TonalCheck0"+run,key="Spotify|||"+uri;
            store.select(MusicStore.unresolvedSpotify(uri));
            require(store.current.optString("title").equals(MusicStore.UNRESOLVED_TITLE)&&store.current.optBoolean("unresolved"),"unresolved current");checks++;
            JSONObject saved=store.storedTrack(key);
            require(!saved.optString("title").startsWith("Faixa Spotify")&&MusicStore.unresolved(saved),"unresolved saved neutral and flagged");checks++;
            JSONObject item=new JSONObject().put("uri",uri).put("name","Real Title").put("duration_ms",200000)
                .put("artists",new JSONArray().put(new JSONObject().put("name","Real Band").put("id","band")))
                .put("album",new JSONObject().put("name","Real Album").put("id","album").put("release_date","2011"));
            store.select(MusicStore.spotifyTrack(item));
            require(store.current.optString("title").equals("Real Title")&&!store.current.has("unresolved"),"real title replaces placeholder");checks++;
            store.select(MusicStore.unresolvedSpotify(uri));
            require(store.storedTrack(key).optString("title").equals("Real Title")&&!MusicStore.unresolved(store.storedTrack(key)),"placeholder never overwrites a real title");checks++;

            String legacyUri="spotify:track:TonalCheck1"+run,legacyKey="Spotify|||"+legacyUri;
            JSONObject legacy=new JSONObject().put("provider","Spotify").put("id",legacyUri).put("uri",legacyUri).put("title","Faixa Spotify • heck1abc").put("playable",true);
            store.remember(legacy);
            JSONObject shown=store.storedTrack(legacyKey);
            require(shown.optString("title").equals(MusicStore.UNRESOLVED_TITLE)&&MusicStore.unresolved(shown),"legacy title shown neutrally");checks++;
            item.put("uri",legacyUri).put("name","Repaired Title");
            store.mergeMetadata(legacyKey,MusicStore.spotifyTrack(item));
            require(store.storedTrack(legacyKey).optString("title").equals("Repaired Title")&&!MusicStore.unresolved(store.storedTrack(legacyKey)),"repair clears the flag");checks++;
            String pendingKey="Spotify|||spotify:track:TonalCheck2"+run;
            store.remember(MusicStore.unresolvedSpotify("spotify:track:TonalCheck2"+run));

            int[] window=ListeningMixNative.window(2000,1500,true,9,PlaylistNative.queueMax());
            Set<Integer> distinct=new HashSet<>();int early=0;boolean chosen=false;
            for(int i:window){distinct.add(i);if(i<500)early++;if(i==1500)chosen=true;}
            require(window.length==500&&distinct.size()==500&&chosen&&early>50,"random window over the whole collection");checks++;
            int[] plain=ListeningMixNative.window(2000,1200,false,9,PlaylistNative.queueMax());
            require(plain.length==500&&plain[0]==1200,"plain window from the chosen track");checks++;
            require(ListeningMixNative.order(10000,7).length==10000,"shake covers 10,000");checks++;
            report.put("checks",checks).put("placeholderPersisted",false);
            // The repair query runs on the saved database: wait for the batched write, off the main thread.
            store.flush();
            new Thread(()->{
                List<String> keys=new ArrayList<>();
                for(int n=0;n<40&&!keys.contains(pendingKey);n++){
                    try{Thread.sleep(250);}catch(InterruptedException e){return;}
                    keys=store.unresolvedKeys(5000);
                }
                try{
                    report.put("repairQueryFindsUnresolved",keys.contains(pendingKey))
                          .put("repairQuerySkipsRepaired",!keys.contains(legacyKey)&&!keys.contains(key));
                    write(out,report.put("pass",report.optBoolean("repairQueryFindsUnresolved")&&report.optBoolean("repairQuerySkipsRepaired")));
                }catch(Exception error){write(out,new JSONObject());}
            },"TonalTrackChecks").start();
        }catch(Throwable error){
            try{write(out,report.put("pass",false).put("error",String.valueOf(error.getMessage())));}catch(JSONException ignored){}
        }
    }
    private static void write(File out,JSONObject report){
        try{java.nio.file.Files.write(out.toPath(),report.toString().getBytes(StandardCharsets.UTF_8));}catch(Exception ignored){}
    }
}
