package app.tonal.android;
import android.os.*;
import org.json.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.atomic.AtomicInteger;

/**
 * Regressão sintética do motor de letras (0.25.0), só na fixture depurável e sem rede: LRCLIB sem
 * resultado exato cai para a busca validada (Unison fora do ar não interrompe); a tradução em bloco com
 * contagem de linhas diferente é refeita verso a verso; e os três modos mudam só a exibição.
 */
final class DebugLyricChecks {
    static void run(MainActivity host,MusicStore store,Runnable done){
        if(!BuildConfig.DEBUG)return;
        AtomicInteger calls=new AtomicInteger(),searches=new AtomicInteger(),translations=new AtomicInteger();
        String title=store.current.optString("title"),artist=store.current.optString("artist");int seconds=Math.max(0,store.current.optInt("durationMs")/1000);
        MusicLyrics client=new MusicLyrics(store,(method,url,headers,body,timeout)->{
            calls.incrementAndGet();
            try{
                if(url.startsWith("https://lrclib.net/api/get"))return new WebRequest.Response(404,"","{\"statusCode\":404}");
                if(url.startsWith("https://lrclib.net/api/search")){searches.incrementAndGet();JSONObject c=new JSONObject().put("id",1).put("trackName",title).put("artistName",artist).put("albumName",store.current.optString("album")).put("instrumental",false).put("plainLyrics","").put("syncedLyrics","[00:01.00]Synthetic first verse\n[00:03.00]Synthetic second verse\n[00:05.00]Synthetic last verse");if(seconds>0)c.put("duration",seconds);return new WebRequest.Response(200,"",new JSONArray().put(c).toString());}
                if(url.contains("translate.googleapis.com")){translations.incrementAndGet();return new WebRequest.Response(200,"",new JSONArray().put(new JSONArray().put(new JSONArray().put("Verso sintético").put("x"))).toString());}
            }catch(JSONException e){return new WebRequest.Response(0,"","");}
            return new WebRequest.Response(503,"","");
        },(url,referer)->{throw new IOException("offline fixture");});
        client.fetch();Handler handler=new Handler(Looper.getMainLooper());long deadline=SystemClock.elapsedRealtime()+20000;
        boolean[] translating={false};
        handler.postDelayed(new Runnable(){public void run(){
            if(store.busy&&SystemClock.elapsedRealtime()<deadline){handler.postDelayed(this,100);return;}
            if(!translating[0]&&!store.busy&&store.lines.length()==3){translating[0]=true;client.translateWith("google_web");handler.postDelayed(this,100);return;}
            try{
                String before=LyricSettings.viewMode(host,true);
                boolean bilingual=store.lines.length()==3&&!LyricView.secondText(store.lines.optJSONObject(0),LyricSettings.BILINGUAL,store.translationInfo).isEmpty();
                boolean only=LyricView.mainText(store.lines.optJSONObject(0),LyricSettings.TRANSLATION_ONLY,store.translationInfo).equals(LyricView.secondText(store.lines.optJSONObject(0),LyricSettings.BILINGUAL,store.translationInfo));
                boolean original=LyricView.secondText(store.lines.optJSONObject(0),LyricSettings.ORIGINAL,store.translationInfo).isEmpty()&&LyricView.mainText(store.lines.optJSONObject(0),LyricSettings.ORIGINAL,store.translationInfo).equals("Synthetic first verse");
                LyricSettings.setViewMode(host,LyricSettings.TRANSLATION_ONLY);boolean persisted=LyricSettings.viewMode(host,true).equals(LyricSettings.TRANSLATION_ONLY);LyricSettings.setViewMode(host,before);
                JSONObject report=new JSONObject().put("passed",!store.busy&&store.lines.length()==3&&searches.get()==1&&translations.get()>=1&&bilingual&&only&&original&&persisted)
                    .put("requests",calls.get()).put("search_fallback",searches.get()).put("translation_requests",translations.get()).put("busy_cleared",!store.busy).put("lines",store.lines.length())
                    .put("translation_status",store.translationInfo.optString("status")).put("translation_kind",store.translationInfo.optString("kind")).put("modes",new JSONObject().put("original",original).put("bilingual",bilingual).put("translation_only",only).put("persisted",persisted));
                java.nio.file.Files.write(new File(host.getExternalFilesDir(null),"lyrics-recovery-tests.json").toPath(),report.toString().getBytes(StandardCharsets.UTF_8));client.close();done.run();
            }catch(Exception e){throw new IllegalStateException(e);}
        }},100);
    }
}
