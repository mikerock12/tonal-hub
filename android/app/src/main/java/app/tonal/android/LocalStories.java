package app.tonal.android;

import android.content.Context;
import org.json.*;
import java.io.File;
import java.util.*;

/** Deterministic genre/mood summary. No model, network, inference or playback dependency. */
final class LocalStories {
    private final File modelDir,root;
    private Runnable observer;
    private int period=7;
    private static final String IDLE="Resumo de gêneros e clima por regras locais, sem modelo.";
    private String status=IDLE,summary="",sources="";
    private boolean busy;
    private JSONArray items=new JSONArray();

    LocalStories(Context context,String module){
        modelDir=new File(context.getFilesDir(),"stories-model");root=new File(context.getCacheDir(),"stories-"+module);
        removeLegacyFiles();
    }
    private void removeLegacyFiles(){
        for(String name:new String[]{"Qwen3.5-2B-Q4_K_M.gguf","qwen2.5-0.5b-instruct-q4_k_m.gguf","verified.json","download.lock"})new File(modelDir,name).delete();
        File[] partials=modelDir.listFiles((dir,name)->name.startsWith("download-")&&name.endsWith(".part"));if(partials!=null)for(File file:partials)file.delete();
        for(String name:new String[]{"resume-v5.bin","resume-v5.bin.tmp"})new File(root,name).delete();
        File[] old=new File(root,"summaries").listFiles((dir,name)->name.endsWith(".json"));if(old!=null)for(File file:old)file.delete();
    }
    void setPlaying(boolean value){}
    void selectPeriod(int days){
        if(period==days)return;
        period=days;
        clear();busy=false;status=IDLE;notifyChanged();
    }
    private void clear(){summary=sources="";items=new JSONArray();}
    void begin(int days){
        period=days;clear();busy=true;status="Consultando as escutas do período…";notifyChanged();
    }
    void fail(String message){busy=false;status=message;notifyChanged();}
    void resetSummary(){clear();busy=false;status=IDLE;notifyChanged();}
    void observe(Runnable update){observer=update;}
    void detach(){observer=null;}
    private void notifyChanged(){if(observer!=null)observer.run();}
    JSONObject state(){JSONObject o=new JSONObject();MusicStore.put(o,"playbackPrioritized",false);MusicStore.put(o,"ready",true);MusicStore.put(o,"busy",busy);MusicStore.put(o,"downloading",false);MusicStore.put(o,"status",status);MusicStore.put(o,"summary",summary);MusicStore.put(o,"sources",sources);MusicStore.put(o,"items",items);MusicStore.put(o,"partial",false);MusicStore.put(o,"progress",0);MusicStore.put(o,"legacyBytes",0);MusicStore.put(o,"modelBytes",0);MusicStore.put(o,"cacheBytes",0);MusicStore.put(o,"engine","Regras locais • sem modelo");return o;}
    void capture(JSONObject track,String lyrics){}
    void cancel(){if(busy){busy=false;status=IDLE;notifyChanged();}}
    void download(){status="Nenhum modelo ou download é necessário.";notifyChanged();}
    void removeModel(){removeLegacyFiles();status="Os pesos antigos foram removidos. Este resumo não usa modelo.";notifyChanged();}

    void analyze(JSONArray tracks,int days){
        period=days;clear();busy=false;
        if(tracks.length()==0){status="Não há músicas ouvidas neste período.";notifyChanged();return;}
        LinkedHashMap<String,Double> genres=new LinkedHashMap<>();LinkedHashMap<String,Integer> moods=new LinkedHashMap<>();
        String[] moodNames={"intenso","contemplativo","afetivo","festivo"};
        ArrayList<String> labels=new ArrayList<>();int counted=0,analyzed=0;long totalMs=0;
        for(Object value:MusicStore.values(tracks)){
            if(!(value instanceof JSONObject))continue;JSONObject track=(JSONObject)value;counted++;
            long ms=Math.max(1L,track.optLong("listenedMs",1L));totalMs+=ms;
            List<GenreFilter.Item> parsed=GenreFilter.parseList(track.optString("genre"),6);
            String genre=parsed.isEmpty()?"Não identificado":GenreFilter.normalize(track.optString("genre"));
            if(!parsed.isEmpty()){double share=(double)ms/parsed.size();for(GenreFilter.Item g:parsed)genres.put(g.label,genres.getOrDefault(g.label,0.)+share);}
            String mood="clima não identificado",bestMood="";double best=0;
            JSONObject tone=MusicStore.object(track,"tone");for(String name:moodNames){double score=tone.optDouble(name);if(score>best){best=score;bestMood=name;}}
            if(!bestMood.isEmpty()){mood=bestMood;moods.put(bestMood,moods.getOrDefault(bestMood,0)+1);}
            if(track.optBoolean("lyricsAnalyzed"))analyzed++;
            if(items.length()<8){
                JSONObject item=new JSONObject();MusicStore.put(item,"title",track.optString("title"));MusicStore.put(item,"artist",track.optString("artist"));MusicStore.put(item,"accepted",true);MusicStore.put(item,"pending",false);MusicStore.put(item,"theme",genre+" • "+mood);MusicStore.put(item,"meaning","Exemplo que mais contribuiu na agregação integral do período.");items.put(item);
                labels.add(track.optString("title")+" — "+track.optString("artist"));
            }
        }
        sources=String.join(" • ",labels);
        if(counted==0){status="Não há músicas ouvidas neste período.";notifyChanged();return;}
        String topGenres=topDouble(genres,2),topMoods=top(moods,2);
        StringBuilder text=new StringBuilder("Agregação integral de ").append(counted).append(counted==1?" música":" músicas").append(" no período: estilos mais ouvidos ");
        text.append(topGenres.isEmpty()?"ainda não identificados":topGenres).append(".");
        if(!topMoods.isEmpty())text.append(" Pistas de clima mais presentes nas letras: ").append(topMoods).append(".");
        else text.append(" Ainda não há pistas de letras suficientes.");
        text.append(" Letras analisadas: ").append(analyzed).append("/").append(counted).append(". Sem IA externa.");
        summary=text.toString();status="Repertório integral • "+counted+(counted==1?" música":" músicas")+" • "+analyzed+"/"+counted+" letras • sem modelo.";notifyChanged();
    }
    private static String topDouble(LinkedHashMap<String,Double> counts,int limit){ArrayList<Map.Entry<String,Double>> rows=new ArrayList<>(counts.entrySet());rows.sort((a,b)->Double.compare(b.getValue(),a.getValue()));ArrayList<String> names=new ArrayList<>();for(int i=0;i<Math.min(limit,rows.size());i++)names.add(rows.get(i).getKey());return String.join(" e ",names);}
    private static String top(LinkedHashMap<String,Integer> counts,int limit){ArrayList<Map.Entry<String,Integer>> rows=new ArrayList<>(counts.entrySet());rows.sort((a,b)->Integer.compare(b.getValue(),a.getValue()));ArrayList<String> names=new ArrayList<>();for(int i=0;i<Math.min(limit,rows.size());i++)names.add(rows.get(i).getKey());return String.join(" e ",names);}
}
