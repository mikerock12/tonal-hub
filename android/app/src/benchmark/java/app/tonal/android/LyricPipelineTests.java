package app.tonal.android;
import android.app.Instrumentation;
import org.json.*;
import java.net.URLDecoder;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.atomic.*;

/**
 * Pipeline de letra e tradução do Android sobre o motor compartilhado (0.25.0), com HTTP sintético:
 * falhas temporárias com limite, lacuna marcada sem parar a tradução, nova tentativa só pelo pedido,
 * tradução pronta não refeita ao trocar de modo e atualização explícita ignorando o cache da letra.
 */
final class LyricPipelineTests {
    private static void require(boolean yes,String why){if(!yes)throw new AssertionError(why);}
    static final AtomicInteger uaMissing=new AtomicInteger();
    private static boolean tonalAgent(JSONArray headers){if(headers!=null)for(int i=0;i<headers.length();i++){JSONArray h=headers.optJSONArray(i);if(h!=null&&"User-Agent".equalsIgnoreCase(h.optString(0))&&h.optString(1).startsWith("TonalHub/"))return true;}return false;}
    private static String query(String url){for(String part:url.substring(url.indexOf('?')+1).split("&"))if(part.startsWith("q="))try{return URLDecoder.decode(part.substring(2),"UTF-8");}catch(Exception e){return "";}return "";}
    static String run(Instrumentation i)throws Exception{
        MusicStore[] store={null};MusicLyrics[] lyrics={null};AtomicInteger first=new AtomicInteger(),calls=new AtomicInteger(),fetched=new AtomicInteger();AtomicBoolean pendingFails=new AtomicBoolean(true);
        MusicLyrics.Http http=(method,url,headers,body,timeout)->{
            if(url.startsWith("https://lrclib.net/api/get"))try{return new WebRequest.Response(200,"",new JSONObject().put("id",7).put("trackName","Synthetic pipeline").put("artistName","Fixture Artist").put("duration",180).put("instrumental",false).put("plainLyrics","Reloaded verse "+fetched.incrementAndGet()).put("syncedLyrics","").toString());}catch(JSONException e){return new WebRequest.Response(0,"","");}
            // 0.25.1: como o Google real, sem o User-Agent do Tonal o pedido vai para o captcha (302).
            if(url.contains("translate.googleapis.com")&&!tonalAgent(headers)){uaMissing.incrementAndGet();return new WebRequest.Response(302,"","");}
            if(url.contains("translate.googleapis.com")){calls.incrementAndGet();String text=query(url);java.util.List<String> lines=java.util.Arrays.asList(text.split("\n"));
                // 0.25.0: versos vão em bloco; uma falha temporária repete o bloco uma vez, e 400 divide o bloco verso a verso.
                if(lines.contains("First")&&first.incrementAndGet()<2)return new WebRequest.Response(503,"","");
                if(lines.contains("Pending")&&pendingFails.get())return new WebRequest.Response(400,"","");
                StringBuilder out=new StringBuilder();for(String l:lines){if(out.length()>0)out.append('\n');out.append("PT ").append(l);}
                try{return new WebRequest.Response(200,"",new JSONArray().put(new JSONArray().put(new JSONArray().put(out.toString()).put(text))).toString());}catch(Exception e){return new WebRequest.Response(0,"","");}}
            return new WebRequest.Response(404,"","");
        };
        i.runOnMainSync(()->{store[0]=new MusicStore(i.getTargetContext(),"translation-pipeline-test.json");store[0].data=new JSONObject();JSONObject t=new JSONObject();MusicStore.put(t,"provider","Fixture");MusicStore.put(t,"id","pipeline");MusicStore.put(t,"title","Synthetic pipeline");MusicStore.put(t,"artist","Fixture Artist");MusicStore.put(t,"durationMs",180000);store[0].select(t);
            lyrics[0]=new MusicLyrics(store[0],http,(url,referer)->{throw new java.io.IOException("offline");});lyrics[0].importLyrics("First\nPending\nLast");lyrics[0].translateWith("google_web");});
        await(i,store[0]);
        i.runOnMainSync(()->{JSONObject info=store[0].translationInfo;require("partial".equals(info.optString("status")),"failed verse should leave a marked partial translation: "+info.optString("status"));
            require(store[0].lines.optJSONObject(0).optString("translation").equals("PT First"),"temporary failure not retried");
            require(store[0].lines.optJSONObject(1).optBoolean("gap"),"failed line falsely completed");
            require(store[0].lines.optJSONObject(2).optString("translation").equals("PT Last"),"one failure stopped remaining verses");
            pendingFails.set(false);lyrics[0].translateWith("google_web");});
        await(i,store[0]);int requests=calls.get();
        i.runOnMainSync(()->{require("ready".equals(store[0].translationInfo.optString("status"))&&store[0].lines.optJSONObject(1).optString("translation").equals("PT Pending"),"manual retry did not repair missing line");
            lyrics[0].translate("auto");});
        await(i,store[0]);
        i.runOnMainSync(()->require(calls.get()==requests,"ready translation requested again"));
        i.runOnMainSync(()->{store[0].lyricSourceLabel="";lyrics[0].fetch();});await(i,store[0]);
        i.runOnMainSync(()->lyrics[0].fetch());await(i,store[0]);require(fetched.get()==1,"ordinary fetch should reuse cache");
        i.runOnMainSync(()->lyrics[0].refresh());await(i,store[0]);i.runOnMainSync(()->{require(fetched.get()==2&&store[0].lines.optJSONObject(0).optString("text").equals("Reloaded verse 2"),"explicit refresh reused stale lyrics");lyrics[0].close();});
        // Circuito por fonte vindo do núcleo C++: quota pausa a fonte; outra fonte segue livre; trocar a chave libera.
        LyricSettings.report("karalyr","quota",0);require(LyricSettings.degraded("karalyr")&&!LyricSettings.degraded("google_web"),"quota should pause only that provider");
        LyricSettings.report("mymemory","quota",0);require(!LyricSettings.degraded("mymemory"),"MyMemory daily quota is the day's balance, not the circuit breaker");
        LyricSettings.report("google_web","transient",0);LyricSettings.report("google_web","transient",0);require(!LyricSettings.degraded("google_web"),"two transient failures must not pause");
        LyricSettings.report("google_web","transient",0);require(LyricSettings.degraded("google_web"),"three transient failures should pause");
        LyricSettings.setEnabled(i.getTargetContext(),"google_web",true);LyricSettings.setEnabled(i.getTargetContext(),"karalyr",true);
        require(!LyricSettings.degraded("google_web")&&!LyricSettings.degraded("karalyr"),"toggling a provider resets its pause");
        require(uaMissing.get()==0,"translation request sent without the Tonal User-Agent (Google answers 302 captcha)");
        require(MusicLyrics.withUserAgent(new JSONArray()).optJSONArray(0).optString(1).startsWith("TonalHub/"),"default User-Agent added");
        require(MusicLyrics.withUserAgent(new JSONArray().put(new JSONArray().put("user-agent").put("X"))).length()==1,"existing User-Agent kept");
        return new JSONObject().put("passed",true).put("checks",new JSONArray().put("translation_requests_carry_tonal_user_agent").put("provider_circuit_isolated").put("transient_failure_retries_bounded").put("failed_verse_marked_as_gap_without_stopping").put("explicit_retry_repairs_gap").put("ready_translation_not_requested_again").put("explicit_refresh_bypasses_current_lyric_cache")).toString();
    }
    private static void await(Instrumentation i,MusicStore s)throws Exception{long until=System.currentTimeMillis()+30000;AtomicBoolean busy=new AtomicBoolean(true);Thread.sleep(50);while(System.currentTimeMillis()<until){i.runOnMainSync(()->busy.set(s.busy));if(!busy.get())return;Thread.sleep(100);}throw new AssertionError("translation pipeline deadline");}
}
