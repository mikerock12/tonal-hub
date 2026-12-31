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

            // 0.22.2: a Jam guest's track arrives only through the engine. Its metadata is kept
            // per engine generation, the row shown uses it, and a track with nothing known still
            // carries the engine duration (the bar starts from zero instead of freezing).
            String guestUri="spotify:track:TonalGuest"+run;
            String engineJson=new JSONObject().put("uri",guestUri).put("name","Guest Song").put("duration_ms",187000)
                .put("artists",new JSONArray().put(new JSONObject().put("name","Guest Band").put("id","guestband")))
                .put("album",new JSONObject().put("name","Guest Album").put("images",new JSONArray().put(new JSONObject().put("url","https://i.scdn.co/image/guest").put("width",640))))
                .put("source","engine").toString();
            NativeBridge.onTrackMetadata(NativeBridge.generation+1,guestUri,engineJson);
            require(NativeBridge.engineTrack(guestUri)==null,"metadata of another engine generation is ignored");checks++;
            NativeBridge.onTrackMetadata(NativeBridge.generation,"spotify:track:Other"+run,engineJson);
            require(NativeBridge.engineTrack("spotify:track:Other"+run)==null,"metadata for a different uri is ignored");checks++;
            NativeBridge.onTrackMetadata(NativeBridge.generation,guestUri,engineJson);
            JSONObject engine=NativeBridge.engineTrack(guestUri);
            require(engine!=null&&engine.optString("name").equals("Guest Song"),"engine metadata kept");checks++;
            engine.put("name","changed");
            require(NativeBridge.engineTrack(guestUri).optString("name").equals("Guest Song"),"engine metadata returned as a copy");checks++;
            List<JSONObject> queue=new ArrayList<>();
            queue.add(new JSONObject().put("uri","spotify:track:Known"+run).put("name","Known").put("duration_ms",100000));
            JSONObject row=MainActivity.engineRow(queue,0,guestUri,188000,new JSONObject(),NativeBridge.engineTrack(guestUri));
            JSONObject saved2=MusicStore.spotifyTrack(row);
            require(row.optString("name").equals("Guest Song")&&row.optInt("duration_ms")==188000&&!row.optBoolean("unresolved"),"guest row from the engine with its duration");checks++;
            require(saved2.optString("title").equals("Guest Song")&&saved2.optString("artist").equals("Guest Band")&&saved2.optString("image").equals("https://i.scdn.co/image/guest")&&!MusicStore.unresolved(saved2),"guest track saved with real name, artist and cover");checks++;
            JSONObject unknown=MainActivity.engineRow(queue,0,"spotify:track:Nothing"+run,201000,new JSONObject(),null);
            require(unknown.optBoolean("unresolved")&&unknown.optInt("duration_ms")==201000&&unknown.optString("name").equals(MusicStore.UNRESOLVED_TITLE),"unknown track still follows the engine duration");checks++;
            require(MainActivity.engineRow(queue,0,"spotify:track:Known"+run,0,new JSONObject(),NativeBridge.engineTrack(guestUri))==queue.get(0),"known queue row wins");checks++;
            JSONObject library=new JSONObject().put("title","Library Title").put("artist","Library Band").put("durationMs",150000);
            require(MainActivity.engineRow(queue,0,guestUri,0,library,NativeBridge.engineTrack(guestUri)).optString("name").equals("Library Title"),"library title wins over the engine");checks++;
            report.put("guestTrackChecks",true);

            // 0.23.0: memória de reprodução via núcleo C++ compartilhado (JNI libtonal_muse.so).
            require(PlaybackMemoryNative.READY,"PlaybackMemoryNative JNI loaded");checks++;
            require(PlaybackMemoryNative.preserveRestored(true,false)&&!PlaybackMemoryNative.preserveRestored(true,true),"preserveRestored JNI contract");checks++;
            require(!PlaybackMemoryNative.blocksEditing(true,true)&&PlaybackMemoryNative.blocksEditing(false,true),"windowBlocksEditing JNI contract");checks++;
            List<JSONObject> memQueue=new ArrayList<>();
            for(int i=1;i<=4;i++){
                String id=String.format(Locale.ROOT,"%022d",i);
                memQueue.add(new JSONObject().put("uri","spotify:track:"+id).put("name","Mem "+i).put("duration_ms",200000)
                    .put("artists",new JSONArray().put(new JSONObject().put("name","Mem Band").put("id","mb"+i)))
                    .put("album",new JSONObject().put("name","Mem Album").put("id","ma"+i)));
            }
            String memCtx="spotify:album:"+String.format(Locale.ROOT,"%022d",99);
            String albumJson=PlaybackMemory.buildTonalifyJson(memQueue.get(1),memQueue,1,false,memCtx,"Mem Album",55400,true,RepeatMode.QUEUE,false,false);
            PlaybackMemory.TonalifySnapshot albumSnap=PlaybackMemory.parseTonalify(albumJson);
            require(albumSnap!=null&&albumSnap.positionMs==55400&&albumSnap.queueIndex==1&&albumSnap.queue.size()==4
                &&memCtx.equals(albumSnap.contextUri)&&albumSnap.repeatMode==RepeatMode.QUEUE
                &&albumSnap.restoreCommand.equals("restore|55400|"+memQueue.get(1).getString("uri")+"|context|1|"+memCtx),"album memory round-trip via JNI");checks++;
            memQueue.get(3).put("_mixExternal",true);
            String mixJson=PlaybackMemory.buildTonalifyJson(memQueue.get(1),memQueue,1,false,memCtx,"Mem Album",31000,false,RepeatMode.TRACK,true,true);
            PlaybackMemory.TonalifySnapshot mixSnap=PlaybackMemory.parseTonalify(mixJson);
            require(mixSnap!=null&&mixSnap.queueOrdered&&mixSnap.mixDiscovery&&mixSnap.queue.get(3).optBoolean("_mixExternal")
                &&mixSnap.restoreCommand.startsWith("restore|31000|"+memQueue.get(1).getString("uri")+"|queue|1|"),"discovery queue memory via JNI");checks++;
            List<IndieCatalog.Item> indieMem=new ArrayList<>();
            IndieCatalog.Item sub=new IndieCatalog.Item("OpenSubsonic","sub-1","track","Secret Stream");
            sub.artist="Indie";sub.server="https://music.example.com";sub.account="user";sub.stream="https://music.example.com/rest/stream.view?t=secret&s=salt";sub.playable=true;
            IndieCatalog.Item aud=new IndieCatalog.Item("Audius","aud-1","track","Public Track");
            aud.artist="Indie";aud.stream="https://api.audius.co/v1/tracks/aud-1/stream?app_name=IndieTonal";aud.playable=true;
            indieMem.add(sub);indieMem.add(aud);
            String indieJson=PlaybackMemory.buildIndieJson(indieMem,0,42000,"Show Indie");
            require(!indieJson.contains("secret")&&!indieJson.contains("salt"),"JNI strips OpenSubsonic secrets");checks++;
            PlaybackMemory.IndieSnapshot indieSnap=PlaybackMemory.parseIndie(indieJson);
            require(indieSnap!=null&&indieSnap.queue.size()==2&&indieSnap.positionMs==42000&&"Show Indie".equals(indieSnap.contextTitle)&&indieSnap.queue.get(0).stream.isEmpty(),"indie memory round-trip via JNI");checks++;
            report.put("playbackMemoryChecks",true);
            // 0.29.0: uma gravação que só conhece a música atual não apaga a fila salva, e a posição continua.
            JSONObject alone=memQueue.get(2);
            String single=PlaybackMemory.buildTonalifyJson(alone,List.of(alone),0,false,"","",91000,false,RepeatMode.OFF,false,false);
            PlaybackMemory.TonalifySnapshot kept=PlaybackMemory.parseTonalify(PlaybackMemory.merge(albumJson,single,PlaybackMemory.QUEUE_UNKNOWN));
            require(kept!=null&&kept.queue.size()==4&&kept.queueIndex==2&&kept.positionMs==91000&&memCtx.equals(kept.contextUri),"single-song save keeps the queue and the position");checks++;
            PlaybackMemory.TonalifySnapshot moved=PlaybackMemory.parseTonalify(PlaybackMemory.advance(albumJson,memQueue.get(3).getString("uri"),12000,PlaybackMemory.spotifyItemToMemoryTrack(memQueue.get(3))));
            require(moved!=null&&moved.queue.size()==4&&moved.queueIndex==3&&moved.positionMs==12000,"background advance moves the cursor inside the saved queue");checks++;
            PlaybackMemory.TonalifySnapshot replaced=PlaybackMemory.parseTonalify(PlaybackMemory.merge(albumJson,single,PlaybackMemory.QUEUE_KNOWN));
            require(replaced!=null&&replaced.queue.size()==1,"a queue the person really changed is saved as it is");checks++;
            report.put("resumeChecks",true);
            require(DevLogNative.READY,"DevLogNative JNI loaded");checks++;
            require(SpotifyClient.route("https://api.spotify.com/v1/playlists/"+String.format(Locale.ROOT,"%022d",7)+"/items?limit=50").equals("/v1/playlists/:id/items"),"log route without IDs or query");checks++;
            String crash=DevLog.describe("main",new RuntimeException("outer",new IllegalStateException("inner")));
            require(crash.contains("IllegalStateException (inner)")&&crash.contains("DebugTrackChecks.run"),"crash line names the root cause");checks++;
            DevLog.write(DevLog.ERROR,"teste","Falha de teste 🎵 pessoa@example.com Bearer abcdef123456 "+memQueue.get(0).getString("uri"));
            report.put("devLogChecks",true);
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
