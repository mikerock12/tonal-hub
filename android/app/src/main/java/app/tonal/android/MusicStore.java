package app.tonal.android;

import android.app.Application;
import android.content.Context;
import android.os.*;
import android.util.AtomicFile;
import org.json.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.concurrent.*;
import java.util.regex.*;

/** Private listening journal. No tokens, telemetry, lyrics or signed URLs on disk. */
final class MusicStore {
    private static MusicStore instance;
    static synchronized MusicStore get(Context c){if(instance==null)instance=new MusicStore(c.getApplicationContext());return instance;}
    final Handler main=new Handler(Looper.getMainLooper());
    private final ExecutorService disk=Executors.newSingleThreadExecutor();
    final Context app;private LocalStories stories;private boolean playbackPriority;
    void setPlaybackPriority(boolean desired){playbackPriority=desired;if(stories!=null)stories.setPlaying(desired);}
    LocalStories stories(){if(stories==null){stories=new LocalStories(app,module);stories.setPlaying(playing||playbackPriority);}return stories;}
    private final AtomicFile file;
    private final PersonalDatabase database;
    JSONObject data=new JSONObject(),current=new JSONObject(),rules=new JSONObject();
    JSONArray lines=new JSONArray();String lyricStatus="Busque a letra desta faixa • LRCLIB";
    // 0.24.0: letra original (ids L1…), tradução em blocos e origem, só em memória (nunca no backup).
    JSONArray lyricSource=new JSONArray();JSONObject lyricTranslation;JSONObject translationInfo=new JSONObject();String lyricProviderId="",lyricSourceLabel="";
    // 0.25.0: créditos da fonte (Unison exige link e quem enviou) e aviso de troca de tradutor.
    String lyricSourceUrl="",lyricContributor="",lyricContributorUrl="",translationNotice="";
    boolean busy;int generation,lyricVersion;
    private final String module=Application.getProcessName().endsWith(":indie")?"indie":"tonalify";
    private String session=UUID.randomUUID().toString();private int position;
    private long at=SystemClock.elapsedRealtime(),pending,total;private boolean playing;
    private final Runnable saveTask=this::flush;
    private MusicStore(Context c){this(c,"music-library-"+(Application.getProcessName().endsWith(":indie")?"indie":"tonalify")+"-v1.json");}
    MusicStore(Context c,String filename){
        app=c.getApplicationContext();file=new AtomicFile(new File(c.getFilesDir(),filename));
        database=new PersonalDatabase(c,filename.replace(".json",".sqlite"));
        try{data=database.read();if(data.length()==0&&file.getBaseFile().length()<8*1024*1024)data=new JSONObject(new String(file.readFully(),StandardCharsets.UTF_8));}catch(FileNotFoundException ignored){}catch(Exception error){Diagnostics.write("Biblioteca pessoal: falha ao ler SQLite");}
        try(InputStream in=c.getAssets().open("music-rules.json")){rules=new JSONObject(new String(in.readAllBytes(),StandardCharsets.UTF_8));}catch(Exception ignored){}
        stories();
    }
    static void put(JSONObject o,String k,Object v){try{o.put(k,v);}catch(JSONException ignored){}}
    static JSONArray array(JSONObject o,String k){JSONArray a=o.optJSONArray(k);return a==null?new JSONArray():a;}
    static JSONObject object(JSONObject o,String k){JSONObject v=o.optJSONObject(k);return v==null?new JSONObject():v;}
    static String key(JSONObject t){return t.optString("provider",t.optString("source"))+"|"+t.optString("server")+"|"+t.optString("account")+"|"+t.optString("id",t.optString("uri"));}
    static JSONObject safe(JSONObject t){JSONObject r=new JSONObject();for(String k:new String[]{"provider","source","id","uri","title","artist","album","genre","image","albumId","artistId","genreSource","metadataSource","year","durationMs","playable","server","account","localFile","unresolved"})if(t.has(k))put(r,k,t.opt(k));if(!r.has("provider"))put(r,"provider",t.optString("source"));legacyTitle(r);
        if(r.has("genre")&&!r.optString("genre").isEmpty()){String norm=GenreFilter.normalize(r.optString("genre"));put(r,"genre",norm);put(r,"genreSchemaVersion",2);put(r,"genreStatus",norm.isEmpty()?"invalid":"valid");}
        try{java.net.URI u=new java.net.URI(t.optString("stream"));if("https".equals(u.getScheme())&&u.getHost()!=null&&u.getUserInfo()==null&&u.getQuery()==null)put(r,"stream",u.toString());}catch(Exception ignored){}return r;}
    // The engine can report a track before its metadata is known (service alive, app closed or
    // API on cooldown). Never persist a made-up title: keep a neutral one flagged for repair.
    static final String UNRESOLVED_TITLE="Música do Spotify";
    static boolean unresolved(JSONObject t){String title=t.optString("title");return t.optBoolean("unresolved")||title.isEmpty()||title.startsWith("Faixa Spotify • ");}
    /** Older versions saved "Faixa Spotify • <id>" as the title: show the neutral title and flag it for repair. */
    static JSONObject legacyTitle(JSONObject t){if(t!=null&&t.optString("title").startsWith("Faixa Spotify • ")){put(t,"title",UNRESOLVED_TITLE);put(t,"unresolved",true);}return t;}
    static JSONObject unresolvedSpotify(String uri){JSONObject t=new JSONObject();put(t,"provider","Spotify");put(t,"id",uri);put(t,"uri",uri);put(t,"title",UNRESOLVED_TITLE);put(t,"playable",true);put(t,"unresolved",true);return t;}
    static JSONObject spotifyTrack(JSONObject item){JSONObject t=new JSONObject();String uri=item.optString("uri");put(t,"provider","Spotify");put(t,"id",uri);put(t,"uri",uri);put(t,"title",item.optString("name"));put(t,"artist",CatalogScreen.artists(item));put(t,"album",object(item,"album").optString("name"));put(t,"albumId",object(item,"album").optString("id"));try{put(t,"year",Integer.parseInt(object(item,"album").optString("release_date").substring(0,4)));}catch(Exception ignored){}JSONArray artists=array(item,"artists");if(artists.length()>0&&artists.optJSONObject(0)!=null)put(t,"artistId",artists.optJSONObject(0).optString("id"));put(t,"image",Artwork.large(item));put(t,"durationMs",item.optInt("duration_ms"));put(t,"playable",true);return t;}
    private final LinkedHashMap<String,JSONObject> trackCache=new LinkedHashMap<>(64,.75f,true){
        @Override protected boolean removeEldestEntry(Map.Entry<String,JSONObject> entry){return size()>512;}
    };
    private void rememberTrack(String id,JSONObject track){
        JSONObject pending=object(data,"tracks");
        put(pending,id,track);
        put(data,"tracks",pending);
        trackCache.put(id,track);
    }
    private JSONObject storedTracks(Collection<String> ids){
        JSONObject pending=object(data,"tracks"),result=new JSONObject();
        Set<String> missing=new LinkedHashSet<>();
        for(String id:ids){
            JSONObject row=pending.optJSONObject(id);
            if(row==null)row=trackCache.get(id);
            if(row!=null)put(result,id,row);else missing.add(id);
        }
        try{
            JSONObject persisted=database.tracksById(missing);
            for(Iterator<String> it=persisted.keys();it.hasNext();){
                String id=it.next();
                JSONObject row=legacyTitle(persisted.getJSONObject(id));
                trackCache.put(id,row);
                put(result,id,row);
            }
        }catch(Exception e){Diagnostics.write("Biblioteca pessoal: falha ao consultar faixas");}
        return result;
    }
    /** Track keys saved with a placeholder title by older versions, or still unresolved. Worker thread. */
    java.util.List<String> unresolvedKeys(int limit){try{return database.unresolvedSpotifyTracks(limit);}catch(Exception e){return new java.util.ArrayList<>();}}
    JSONObject storedTrack(String id){return object(storedTracks(Collections.singleton(id)),id);}
    JSONObject recentState(){
        JSONObject state=new JSONObject();
        Set<String> ids=new LinkedHashSet<>();
        JSONArray events=array(data,"events");
        for(Object v:values(events))if(v instanceof JSONObject)ids.add(((JSONObject)v).optString("key"));
        put(state,"events",events);
        put(state,"tracks",storedTracks(ids));
        return state;
    }
    private static JSONObject mergedTrack(JSONObject old,JSONObject patch)throws JSONException{
        JSONObject merged=new JSONObject(old.toString());
        boolean keepTitle=unresolved(patch)&&old.length()>0&&!unresolved(old);
        for(Iterator<String> it=patch.keys();it.hasNext();){
            String k=it.next();
            if(keepTitle&&(k.equals("title")||k.equals("unresolved")))continue;
            Object value=patch.get(k);
            if(!(value instanceof String)||!((String)value).isEmpty())merged.put(k,value);
        }
        if(!patch.optString("title").isEmpty()&&!unresolved(patch))merged.remove("unresolved");
        return merged;
    }
    void remember(JSONObject track){
        String id=key(track);
        try{
            JSONObject saved=mergedTrack(storedTrack(id),safe(track));
            rememberTrack(id,saved);
            if(id.equals(key(current)))current=saved;
            save();
        }catch(JSONException ignored){}
    }
    int metadataRevision;MusicMetadata metadata;private MusicLyrics sharedLyrics;
    String discoverySourceSignature="";final ArrayList<JSONObject> discoveryAccepted=new ArrayList<>();
    private DiscoveryLyrics discoveryLyrics;
    DiscoveryLyrics discoveryLyrics(){if(discoveryLyrics==null)discoveryLyrics=new DiscoveryLyrics(new File(file.getBaseFile().getParentFile(),"discovery-cache-"+module+".json"),disk);return discoveryLyrics;}
    MusicLyrics lyrics(){if(sharedLyrics==null)sharedLyrics=new MusicLyrics(this);return sharedLyrics;}
    void mergeMetadata(String key,JSONObject patch){
        JSONObject saved=storedTrack(key);
        if(saved.length()==0)return;
        JSONObject clean=safe(patch);
        for(String field:new String[]{"provider","source","id","uri","server","account"})clean.remove(field);
        try{
            saved=mergedTrack(saved,clean);
            rememberTrack(key,saved);
            if(key.equals(key(current)))current=saved;
            metadataRevision++;save();
        }catch(JSONException ignored){}
    }
    void mergeArtistMetadata(String artistId,JSONObject patch){
        // The cached records include unresolved catalog items that have not reached SQLite yet.
        Set<String> ids=new LinkedHashSet<>(trackCache.keySet());
        object(data,"tracks").keys().forEachRemaining(ids::add);
        for(String id:ids)if(artistId.equals(storedTrack(id).optString("artistId")))mergeMetadata(id,patch);
    }
    JSONObject summary(String kind,String value){return MusicInsights.summary(this,kind,value);}

    int revision;
    void save(){revision++;main.removeCallbacks(saveTask);main.postDelayed(saveTask,750);}
    String lastStorageError="";
    void persist(java.util.function.Consumer<Boolean> done){
        if(restoring){done.accept(false);return;}
        main.removeCallbacks(saveTask);
        String snapshot=data.toString();
        disk.execute(()->{
            String failure="";
            JSONObject sent=null;
            try{
                sent=new JSONObject(snapshot);
                database.write(snapshot);
            }catch(android.database.sqlite.SQLiteFullException error){
                failure="Armazenamento insuficiente";
            }catch(Exception error){
                failure="Não foi possível gravar a biblioteca";
            }
            String error=failure;
            JSONObject written=sent;
            main.post(()->{
                lastStorageError=error;
                if(error.isEmpty()&&!restoring&&written!=null)acknowledgeLibrary(written);
                done.accept(error.isEmpty());
            });
        });
    }
    private void acknowledgeLibrary(JSONObject state){
        JSONObject written=object(state,"tracks");
        JSONObject pending=object(data,"tracks");
        for(Iterator<String> it=written.keys();it.hasNext();){
            String id=it.next();
            JSONObject row=pending.optJSONObject(id);
            if(row!=null&&row.toString().equals(written.optJSONObject(id).toString()))pending.remove(id);
        }
        Map<String,String> confirmed=new HashMap<>();
        for(Object value:values(array(state,"playlists"))){
            JSONObject row=(JSONObject)value;
            if(row.has("tracks"))confirmed.put(row.optString("id"),row.toString());
        }
        JSONArray playlists=array(data,"playlists");
        for(int i=0;i<playlists.length();i++){
            JSONObject row=playlists.optJSONObject(i);
            if(!row.has("tracks")||!row.toString().equals(confirmed.get(row.optString("id"))))continue;
            try{playlists.put(i,PersonalDatabase.playlistSummary(row));}catch(JSONException ignored){}
        }
    }
    void flush(){if(!restoring)persist(ok->{if(!ok)Diagnostics.write("Biblioteca pessoal: "+lastStorageError);});}
    void select(JSONObject t){
        if(t.optString("title").isEmpty())return;String id=key(t);JSONObject old=storedTrack(id),next=safe(t);
        if(unresolved(next)&&old.length()>0&&!unresolved(old))next=safe(old);else if(!unresolved(next))next.remove("unresolved");
        for(String k:new String[]{"album","image","albumId","artistId","genre","genreSource","metadataSource","tone","lyricsAnalyzed","topics","topicVersion"})if(old.has(k)&&(!next.has(k)||next.optString(k).isEmpty()))put(next,k,old.opt(k));
        if(!id.equals(key(current))){checkpoint();session=UUID.randomUUID().toString();pending=total=0;position=0;playing=false;at=SystemClock.elapsedRealtime();generation++;busy=false;lines=new JSONArray();clearLyricSource();lyricStatus="Busque a letra desta faixa • LRCLIB";}
        current=next;
        rememberTrack(id,next);
        save();
    }
    void pulse(boolean active,int pos){if(stories!=null)stories.setPlaying(active||playbackPriority);long now=SystemClock.elapsedRealtime(),wall=now-at;at=now;int delta=pos-position;
        if(data.optBoolean("history",true)&&playing&&active&&delta>0&&delta<5000){long ms=Math.min(Math.min(2000,Math.max(0,wall)),delta);pending+=ms;total+=ms;if(pending>=5000)checkpoint();}
        int duration=current.optInt("durationMs");if(duration>1000&&position>=duration-1500&&pos<1000){checkpoint();session=UUID.randomUUID().toString();total=0;}
        position=pos;playing=active;if(!active)checkpoint();
    }
    void checkpoint(){if(pending<=0||current.length()==0)return;JSONArray events=array(data,"events");JSONObject e=null;for(int n=events.length()-1;n>=Math.max(0,events.length()-8);n--){JSONObject candidate=events.optJSONObject(n);if(candidate!=null&&candidate.optString("session").equals(session)){e=candidate;break;}}
        if(e==null){e=new JSONObject();put(e,"at",System.currentTimeMillis());events.put(e);}put(e,"session",session);put(e,"key",key(current));put(e,"ms",e.optLong("ms")+pending);int d=current.optInt("durationMs");put(e,"play",total>=(d>0?Math.min(30000,Math.max(1000,d/2)):30000));pending=0;
        JSONArray kept=new JSONArray();for(int n=Math.max(0,events.length()-10000);n<events.length();n++){JSONObject row=events.optJSONObject(n);if(row!=null)kept.put(row);}put(data,"events",kept);save();
    }
    boolean liked(JSONObject t){String k=key(t);for(Object v:values(array(data,"favorites")))if(k.equals(v))return true;return false;}
    void favorite(JSONObject t,boolean on){
        String id=key(t);
        try{rememberTrack(id,mergedTrack(storedTrack(id),safe(t)));}catch(JSONException ignored){return;}
        JSONArray next=new JSONArray();
        if(on)next.put(id);
        for(Object value:values(array(data,"favorites")))if(!id.equals(value))next.put(value);
        put(data,"favorites",next);
        save();
    }
    JSONArray favorites(){return resolve(array(data,"favorites"));}
    static String collectionKey(JSONObject item){return item.optString("provider",item.optString("source"))+"|"+item.optString("kind")+"|"+item.optString("id");}
    static JSONObject safeCollection(JSONObject item){JSONObject out=new JSONObject();for(String k:new String[]{"provider","source","id","kind","title","artist","image","detail","url"})if(item.has(k))put(out,k,item.optString(k));if(!out.has("provider"))put(out,"provider",out.optString("source"));for(String k:new String[]{"followers","playCount","favoriteCount","popularity"})if(item.has(k))put(out,k,Math.max(-1,item.optInt(k,-1)));return out;}
    boolean collectionLiked(JSONObject item){String key=collectionKey(item);for(Object value:values(array(data,"collectionFavorites")))if(collectionKey((JSONObject)value).equals(key))return true;return false;}
    void favoriteCollection(JSONObject item,boolean on){String key=collectionKey(item);String kind=item.optString("kind");if(item.optString("id").isEmpty()||!Arrays.asList("artist","album","playlist").contains(kind))return;JSONArray next=new JSONArray();if(on)next.put(safeCollection(item));for(Object value:values(array(data,"collectionFavorites")))if(!collectionKey((JSONObject)value).equals(key)&&next.length()<500)next.put(value);put(data,"collectionFavorites",next);save();}
    JSONArray collectionFavorites(){return array(data,"collectionFavorites");}
    JSONArray resolve(JSONArray ids){
        Set<String> keys=new LinkedHashSet<>();
        for(Object id:values(ids))keys.add(String.valueOf(id));
        JSONObject all=storedTracks(keys);
        JSONArray tracks=new JSONArray();
        for(Object id:values(ids)){
            JSONObject track=all.optJSONObject(String.valueOf(id));
            if(track!=null)tracks.put(track);
        }
        return tracks;
    }
    static final class LibraryPage {
        final JSONArray rows;final String next;final long count;
        LibraryPage(JSONArray rows,String next,long count){this.rows=rows;this.next=next;this.count=count;}
    }
    private JSONArray pendingKeys(String playlist,boolean favorites){
        if(favorites)return array(data,"favorites");
        for(Object value:values(array(data,"playlists"))){
            JSONObject row=(JSONObject)value;
            if(!playlist.equals(row.optString("id"))||!row.has("tracks"))continue;
            try{return new JSONArray(array(row,"tracks").toString());}catch(JSONException ignored){return null;}
        }
        return null;
    }
    private static final class CollectionWindow {
        final JSONArray keys=new JSONArray();
        final ArrayList<Integer> positions=new ArrayList<>();
    }
    private CollectionWindow collectionWindow(String playlist,JSONArray pending,int start,int limit,boolean shake,int seed)throws Exception{
        CollectionWindow window=new CollectionWindow();
        JSONArray keys=pending;
        if(keys==null&&!shake){
            JSONArray selected=database.playlistKeys(playlist,start,limit);
            for(int i=0;i<selected.length();i++)window.keys.put(selected.getString(i));
            for(int i=0;i<window.keys.length();i++)window.positions.add(start+i);
            return window;
        }
        if(keys==null)keys=database.playlistKeys(playlist,0,1000);
        List<Integer> order=new ArrayList<>();
        if(shake){
            for(int i=0;i<keys.length();i++)order.add(i);
            Collections.shuffle(order,new Random(seed));
        }
        for(int i=start;i<Math.min(keys.length(),start+limit);i++){
            int position=shake?order.get(i):i;
            window.keys.put(keys.getString(position));
            window.positions.add(position);
        }
        return window;
    }
    private JSONArray collectionRows(CollectionWindow window,JSONObject pending,int start,int limit)throws Exception{
        Set<String> ids=new LinkedHashSet<>();
        for(int i=0;i<Math.min(limit,window.keys.length());i++)ids.add(window.keys.getString(i));
        JSONObject persisted=database.tracksById(ids);
        JSONArray rows=new JSONArray();
        for(int i=0;i<Math.min(limit,window.keys.length());i++){
            String id=window.keys.getString(i);
            JSONObject row=pending.optJSONObject(id);
            if(row==null)row=persisted.optJSONObject(id);
            if(row!=null)rows.put(new JSONObject(row.toString()).put("libraryPosition",start+i)
                    .put("sourcePosition",window.positions.get(i)));
        }
        return rows;
    }
    private JSONObject pendingTrackSnapshot(){
        try{return new JSONObject(object(data,"tracks").toString());}catch(JSONException e){throw new IllegalStateException(e);}
    }
    void requestLibraryPage(String playlist,boolean favorites,String search,String after,boolean shake,int seed,java.util.function.BooleanSupplier active,java.util.function.Consumer<LibraryPage> done){
        if(restoring){done.accept(new LibraryPage(new JSONArray(),"",-1));return;}
        boolean collection=favorites||!playlist.isEmpty();
        JSONObject pending=pendingTrackSnapshot();
        if(!collection&&pending.length()>0)flush();
        JSONArray keys=collection?pendingKeys(playlist,favorites):null;
        disk.execute(()->{
            if(!active.getAsBoolean())return;
            LibraryPage result;
            try{
                JSONArray rows;
                String next="";
                long count;
                if(collection){
                    int start=after.isEmpty()?0:Integer.parseInt(after);
                    CollectionWindow window=collectionWindow(playlist,keys,start,101,shake,seed);
                    if(window.keys.length()>100)next=String.valueOf(start+100);
                    rows=collectionRows(window,pending,start,100);
                    count=keys==null?-1:keys.length();
                }else{
                    JSONArray page=database.trackPage(after,search,101);
                    rows=new JSONArray();
                    for(int i=0;i<Math.min(100,page.length());i++)rows.put(page.getJSONObject(i).getJSONObject("track"));
                    if(page.length()>100)next=page.getJSONObject(99).getString("key");
                    count=database.trackCount();
                }
                result=new LibraryPage(rows,next,count);
            }catch(Exception ignored){result=new LibraryPage(new JSONArray(),"",-1);}
            LibraryPage page=result;
            main.post(()->{if(active.getAsBoolean())done.accept(page);});
        });
    }
    void requestLibraryQueue(String playlist,int start,boolean shake,int seed,int limit,java.util.function.Consumer<JSONArray> done){
        if(restoring){done.accept(new JSONArray());return;}
        JSONObject pending=pendingTrackSnapshot();
        JSONArray keys=pendingKeys(playlist,playlist.isEmpty());
        disk.execute(()->{
            JSONArray result;
            try{result=collectionRows(collectionWindow(playlist,keys,start,limit,shake,seed),pending,start,limit);}
            catch(Exception ignored){result=new JSONArray();}
            JSONArray rows=result;
            main.post(()->done.accept(rows));
        });
    }
    String createPlaylist(String name){if(name.trim().isEmpty()||array(data,"playlists").length()>=100)return "";JSONObject p=new JSONObject();String id=UUID.randomUUID().toString();put(p,"id",id);put(p,"name",name.trim().substring(0,Math.min(100,name.trim().length())));put(p,"tracks",new JSONArray());JSONArray list=array(data,"playlists");list.put(p);put(data,"playlists",list);save();return id;}
    String importPlaylist(String name,String description,String cover,JSONArray selected)throws Exception{return importPlaylist(name,description,cover,selected,new JSONArray(),"","");}
    /** Text to Tonalify audit: requested reference, chosen URI, decision code and reason (no tokens, no lyrics). */
    static JSONArray safeImportAudit(JSONArray input){JSONArray out=new JSONArray();for(Object v:values(input)){if(!(v instanceof JSONObject)||out.length()>=500)continue;JSONObject o=(JSONObject)v,e=new JSONObject();
        String requested=o.optString("requested").trim(),reason=o.optString("reason").trim(),match=o.optString("match"),uri=o.optString("uri");
        put(e,"requested",requested.substring(0,Math.min(300,requested.length())));put(e,"reason",reason.substring(0,Math.min(300,reason.length())));put(e,"match",match.substring(0,Math.min(40,match.length())));
        if(uri.startsWith("spotify:track:")&&uri.length()<=64)put(e,"uri",uri);put(e,"manual",o.optBoolean("manual"));out.put(e);}return out;}
    String importPlaylist(String name,String description,String cover,JSONArray selected,JSONArray audit,String draftId,String targetId)throws Exception{
        String id=draftId.isEmpty()?UUID.randomUUID().toString():draftId;
        if(playlist(id).length()>0)return id;
        if(name.trim().isEmpty()||selected.length()==0||selected.length()>500||array(data,"playlists").length()>=100||cover.length()>262200)throw new IOException("Informe um nome e selecione músicas. Limite: 100 playlists / 500 músicas por importação.");
        if(restoring)throw new IOException("Aguarde a restauração da biblioteca");
        HashSet<String> ids=new HashSet<>();
        for(Object value:values(selected)){
            JSONObject t=safe((JSONObject)value);
            if(!t.optString("uri").startsWith("spotify:track:"))throw new IOException("Identificação de faixa inválida");
            ids.add(key(t));
        }
        JSONObject previous=storedTracks(ids),tracks=new JSONObject();
        JSONArray entries=new JSONArray();
        for(Object value:values(selected)){
            JSONObject track=safe((JSONObject)value);
            String key=key(track);
            JSONObject old=tracks.optJSONObject(key);
            tracks.put(key,mergedTrack(old==null?object(previous,key):old,track));
            entries.put(key);
        }
        JSONObject playlist=new JSONObject().put("id",id).put("name",name.trim().substring(0,Math.min(100,name.trim().length())))
                .put("description",description.substring(0,Math.min(300,description.length()))).put("cover",cover).put("tracks",entries)
                .put("importSource","Text to Tonalify").put("importAudit",safeImportAudit(audit));
        if(!targetId.isEmpty()){
            playlist.put("spotifyId",targetId).put("appendMode",true).put("appendBase",new JSONArray())
                    .put("appendBaseReady",false).put("syncedCount",0).put("cloudComplete",false)
                    .put("cloudUncertain",false).put("coverSynced",true);
        }
        tracks.keys().forEachRemaining(k->rememberTrack(k,object(tracks,k)));
        JSONArray lists=array(data,"playlists");
        lists.put(playlist);
        put(data,"playlists",lists);
        save();
        return id;
    }
    JSONObject playlist(String id){
        for(Object value:values(array(data,"playlists"))){
            JSONObject row=(JSONObject)value;
            if(!id.equals(row.optString("id")))continue;
            if(row.has("tracks"))return row;
            try{return database.playlistById(id);}catch(Exception ignored){break;}
        }
        return new JSONObject();
    }
    private void putPlaylist(String id,JSONObject record){
        JSONArray list=array(data,"playlists");
        for(int i=0;i<list.length();i++){
            if(!id.equals(list.optJSONObject(i).optString("id")))continue;
            try{list.put(i,record);}catch(JSONException ignored){return;}
            save();return;
        }
    }
    void patchPlaylist(String id,JSONObject patch){
        JSONObject row=playlist(id);
        if(row.length()==0)return;
        for(String key:new String[]{"spotifyId","syncedCount","cloudUncertain","spotifyPublic","cloudComplete","coverSynced","appendMode","appendBase","appendBaseReady"})
            if(patch.has(key))put(row,key,patch.opt(key));
        putPlaylist(id,row);
        flush();
    }
    void renamePlaylist(String id,String name){
        JSONObject row=playlist(id);
        if(row.length()==0||name.trim().isEmpty())return;
        put(row,"name",name.trim().substring(0,Math.min(100,name.trim().length())));
        putPlaylist(id,row);
    }
    void add(String id,JSONObject track){
        JSONObject row=playlist(id);
        if(row.length()==0)return;
        JSONArray entries=array(row,"tracks");
        String identity=key(track);
        if(entries.length()<1000&&!values(entries).contains(identity))entries.put(identity);
        try{rememberTrack(identity,mergedTrack(storedTrack(identity),safe(track)));}catch(JSONException ignored){return;}
        put(row,"tracks",entries);
        putPlaylist(id,row);
    }
    void remove(String id,int position){
        JSONObject row=playlist(id);
        JSONArray entries=array(row,"tracks");
        if(position<0||position>=entries.length())return;
        entries.remove(position);
        putPlaylist(id,row);
    }
    void delete(String id){JSONArray all=array(data,"playlists");for(int i=all.length()-1;i>=0;i--)if(id.equals(all.optJSONObject(i).optString("id")))all.remove(i);put(data,"playlists",all);save();}
    void clearHistory(){put(data,"historyEpoch",UUID.randomUUID().toString());put(data,"historyClearedAt",System.currentTimeMillis());pending=total=0;put(data,"events",new JSONArray());save();}
    String exportBackup()throws Exception{checkpoint();return new JSONObject().put("format","tonal-personal-backup").put("version",1).put("module",module).put("createdAt",new java.text.SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ssXXX",Locale.ROOT).format(new Date())).put("data",data).toString(2);}
    private boolean restoring;
    private static JSONObject validateBackup(String text,String module)throws Exception{
        if(text.getBytes(StandardCharsets.UTF_8).length>64*1024*1024)throw new IOException("Backup maior que 64 MiB");JSONObject doc=new JSONObject(text),incoming=doc.getJSONObject("data");JSONObject imported=incoming.getJSONObject("tracks");
        if(!doc.optString("format").equals("tonal-personal-backup")||doc.optInt("version")!=1||!module.equals(doc.optString("module"))||imported.length()>100000||array(incoming,"events").length()>250000||array(incoming,"playlists").length()>100)throw new IOException("Backup incompatível com este player");
        JSONObject clean=new JSONObject(),tracks=new JSONObject();for(Iterator<String> it=imported.keys();it.hasNext();){String k=it.next();JSONObject raw=imported.getJSONObject(k),t=safe(raw);if(!key(t).equals(k))throw new IOException("Identificação de música inválida");JSONObject tone=new JSONObject(),scores=object(raw,"tone");for(String name:new String[]{"intenso","contemplativo","afetivo","festivo"})if(scores.has(name))put(tone,name,Math.max(0,Math.min(11,scores.optDouble(name))));put(t,"tone",tone);put(t,"lyricsAnalyzed",raw.optBoolean("lyricsAnalyzed"));JSONObject topics=new JSONObject();for(String topic:MusicInsights.TOPICS){double score=object(raw,"topics").optDouble(topic,-1);if(Double.isFinite(score)&&score>=0)put(topics,topic,Math.min(1,score));}put(t,"topics",topics);put(t,"topicVersion",1);put(tracks,k,t);}
        put(clean,"tracks",tracks);JSONArray favorites=new JSONArray();for(Object k:values(array(incoming,"favorites")))if(k instanceof String&&tracks.has((String)k))favorites.put(k);put(clean,"favorites",favorites);
        JSONArray collections=new JSONArray();HashSet<String> collectionIds=new HashSet<>();for(Object value:values(array(incoming,"collectionFavorites"))){if(!(value instanceof JSONObject)||collections.length()>=500)continue;JSONObject item=safeCollection((JSONObject)value),raw=(JSONObject)value;String kind=item.optString("kind"),key=collectionKey(item);if(item.optString("id").isEmpty()||!Arrays.asList("artist","album","playlist").contains(kind)||!collectionIds.add(key))continue;for(String k:new String[]{"followers","playCount","favoriteCount","popularity"})if(raw.has(k))put(item,k,Math.max(-1,raw.optInt(k,-1)));collections.put(item);}put(clean,"collectionFavorites",collections);
        JSONArray playlists=new JSONArray();for(Object value:values(array(incoming,"playlists"))){JSONObject raw=(JSONObject)value,p=new JSONObject();put(p,"id",raw.getString("id"));put(p,"name",raw.optString("name").substring(0,Math.min(100,raw.optString("name").length())));JSONArray entries=new JSONArray();HashSet<String> seen=new HashSet<>();for(Object k:values(array(raw,"tracks")))if(k instanceof String&&tracks.has((String)k)&&entries.length()<1000)entries.put(k);put(p,"tracks",entries);put(p,"description",raw.optString("description").substring(0,Math.min(300,raw.optString("description").length())));String cover=raw.optString("cover");if(cover.startsWith("data:image/jpeg;base64,")&&cover.length()<=262200)put(p,"cover",cover);for(String key:new String[]{"spotifyId","syncedCount","cloudUncertain","spotifyPublic","cloudComplete","coverSynced","importSource","appendMode","appendBase","appendBaseReady"})if(raw.has(key))put(p,key,raw.opt(key));if(raw.opt("importAudit") instanceof JSONArray)put(p,"importAudit",safeImportAudit(raw.optJSONArray("importAudit")));playlists.put(p);}put(clean,"playlists",playlists);
        JSONArray events=new JSONArray();for(Object value:values(array(incoming,"events"))){JSONObject raw=(JSONObject)value;if(!tracks.has(raw.optString("key")))continue;JSONObject e=new JSONObject();put(e,"key",raw.optString("key"));put(e,"session",raw.optString("session",UUID.randomUUID().toString()));put(e,"at",raw.optLong("at"));put(e,"ms",Math.max(0,Math.min(86400000,raw.optLong("ms"))));put(e,"play",raw.optBoolean("play"));events.put(e);}put(clean,"events",events);
        for(String k:new String[]{"history","background","photo","translationDay","translationBytes","searches","lyricStyle","lyricSync","artistMetadata"})if(incoming.has(k))put(clean,k,incoming.opt(k));return clean;
    }
    private void applyRestored(JSONObject clean){data=clean;trackCache.clear();JSONArray validSearches=new JSONArray();for(Object q:values(searches()))if(q instanceof String&&validSearches.length()<20)validSearches.put(((String)q).substring(0,Math.min(200,((String)q).length())));put(data,"searches",validSearches);put(data,"lyricStyle",lyricStyle());pending=total=0;session=UUID.randomUUID().toString();playing=false;at=SystemClock.elapsedRealtime();generation++;lyricVersion++;lines=new JSONArray();busy=false;save();
statsRevision=-1;statsGeneration++;statisticsReport=new JSONObject();insightsReport=new JSONObject();storyRequest++;if(stories!=null)stories.resetSummary();}
    void restoreBackup(String text)throws Exception{JSONObject clean=validateBackup(text,module);checkpoint();put(clean,"libraryEpoch",UUID.randomUUID().toString());applyRestored(clean);}
    static final class BackupOperation {
        volatile long bytes;
        volatile boolean cancelled,committing;
        boolean update(long bytes){this.bytes=bytes;return !cancelled;}
        void cancel(){if(!committing)cancelled=true;}
    }
    BackupOperation backupOperation;
    private void finishBackup(BackupOperation operation,String error,long bytes,java.util.function.Consumer<Boolean> done){
        main.post(()->{
            if(backupOperation==operation)backupOperation=null;
            lastStorageError=error;
            if(error.isEmpty()&&bytes>0){
                put(data,"lastBackupBytes",bytes);
                put(data,"lastBackupAt",new Date().toString());save();
            }
            done.accept(error.isEmpty());
        });
    }
    BackupOperation exportFullBackup(android.net.Uri target,java.util.function.Consumer<Boolean> done){
        if(backupOperation!=null||syncing)return null;
        checkpoint();
        String snapshot=data.toString();
        BackupOperation operation=new BackupOperation();
        backupOperation=operation;
        disk.execute(()->{
            File staging=null;
            String failure="";
            long bytes=0;
            try{
                database.write(snapshot);
                staging=File.createTempFile("tonal-backup-",".tmp",app.getCacheDir());
                try(FileOutputStream file=new FileOutputStream(staging);BufferedOutputStream output=new BufferedOutputStream(file)){
                    bytes=database.writeBackup(output,module,operation::update);
                    file.getFD().sync();
                }
                operation.committing=true;
                if(operation.cancelled)throw new InterruptedIOException("Backup cancelado");
                try(InputStream input=new FileInputStream(staging);OutputStream output=app.getContentResolver().openOutputStream(target,"wt")){
                    if(output==null)throw new IOException("Não foi possível abrir o destino");
                    byte[] block=new byte[65536];
                    for(int n;(n=input.read(block))!=-1;)output.write(block,0,n);
                    output.flush();
                }
            }catch(android.database.sqlite.SQLiteFullException error){
                failure="Armazenamento insuficiente";
            }catch(IOException error){
                failure=storageError(error,"Não foi possível salvar o backup completo");
            }catch(Exception error){
                failure="Não foi possível salvar o backup completo";
            }finally{if(staging!=null)staging.delete();}
            finishBackup(operation,failure,bytes,done);
        });
        return operation;
    }
    private static String storageError(IOException error,String fallback){
        for(Throwable cause=error;cause!=null;cause=cause.getCause())
            if(cause instanceof android.system.ErrnoException&&((android.system.ErrnoException)cause).errno==android.system.OsConstants.ENOSPC)
                return "Armazenamento insuficiente";
        String message=error.getMessage();
        if(message!=null&&message.contains("ENOSPC"))return "Armazenamento insuficiente";
        if(error instanceof InterruptedIOException)return message;
        if(message!=null&&(message.startsWith("Registro excede ")||message.startsWith("Backup JSON legado maior")))
            return message;
        return fallback;
    }
    BackupOperation restoreFullBackup(android.net.Uri source,java.util.function.Consumer<Boolean> done){
        if(backupOperation!=null||syncing)return null;
        checkpoint();flush();main.removeCallbacks(saveTask);restoring=true;
        BackupOperation operation=new BackupOperation();
        backupOperation=operation;
        disk.execute(()->{
            JSONObject result=null;
            String failure="";
            try(InputStream raw=app.getContentResolver().openInputStream(source)){
                if(raw==null)throw new IOException();
                try(BufferedInputStream input=new BufferedInputStream(raw,65536)){
                    input.mark(2048);
                    ByteArrayOutputStream header=new ByteArrayOutputStream();
                    for(int i=0;i<2048;i++){
                        int value=input.read();
                        if(value==-1||value=='\n')break;
                        header.write(value);
                    }
                    input.reset();
                    if(PersonalDatabase.isStreamingBackup(header.toByteArray())){
                        result=database.readBackup(input,module,operation::update);
                    }else{
                        ByteArrayOutputStream bytes=new ByteArrayOutputStream();
                        byte[] block=new byte[8192];
                        for(int n;(n=input.read(block))!=-1;){
                            if(bytes.size()+n>64*1024*1024)throw new IOException("Backup JSON legado maior que 64 MiB");
                            bytes.write(block,0,n);
                            if(!operation.update(bytes.size()))throw new InterruptedIOException("Restauração cancelada");
                        }
                        JSONObject clean=validateBackup(bytes.toString("UTF-8"),module);
                        put(clean,"libraryEpoch",UUID.randomUUID().toString());
                        if(operation.cancelled)throw new InterruptedIOException("Restauração cancelada");
                        database.write(clean.toString());result=database.read();
                    }
                }
            }catch(android.database.sqlite.SQLiteFullException error){
                failure="Armazenamento insuficiente";
            }catch(IOException error){
                failure=storageError(error,"Backup inválido ou incompatível. A biblioteca anterior foi preservada.");
            }catch(Exception error){
                failure="Backup corrompido ou incompatível. A biblioteca anterior foi preservada.";
            }
            JSONObject restored=result;
            main.post(()->{restoring=false;if(restored!=null){applyRestored(restored);DriveSync.forgetBase(app,module);}else save();});
            finishBackup(operation,failure,0,done);
        });
        return operation;
    }
    // Backup no Google Drive (DriveSync): backup v2 em memória e restauração do resultado da mescla.
    interface SyncSnapshot{void done(byte[] backup,int revision,String error);}
    private boolean syncing;
    String module(){return module;}
    boolean playing(){return playing;}
    boolean syncBusy(){return syncing||restoring||backupOperation!=null;}
    boolean syncSnapshot(SyncSnapshot done){
        if(syncBusy())return false;
        checkpoint();syncing=true;
        String snapshot=data.toString();int rev=revision;
        disk.execute(()->{
            byte[] out=null;String failure="";
            try{database.write(snapshot);ByteArrayOutputStream buffer=new ByteArrayOutputStream();database.writeBackup(buffer,module,bytes->true);out=buffer.toByteArray();}
            catch(android.database.sqlite.SQLiteFullException error){failure="Armazenamento insuficiente";}
            catch(Exception error){failure="Falha ao ler a biblioteca local";}
            byte[] result=out;String message=failure;
            main.post(()->{syncing=false;done.done(result,rev,message);});
        });
        return true;
    }
    // Recusa se a biblioteca mudou desde syncSnapshot ou se está tocando: nada feito depois se perde.
    boolean syncRestore(byte[] backup,int expected,java.util.function.Consumer<String> done){
        if(syncBusy())return false;
        if(expected!=revision||playing||pending>0){done.accept("A biblioteca mudou durante a sincronização");return true;}
        flush();main.removeCallbacks(saveTask);restoring=true;syncing=true;
        disk.execute(()->{
            JSONObject result=null;String failure="";
            try{result=database.readBackup(new java.io.ByteArrayInputStream(backup),module,bytes->true);}
            catch(android.database.sqlite.SQLiteFullException error){failure="Armazenamento insuficiente";}
            catch(Exception error){failure="Falha ao gravar a biblioteca sincronizada";}
            JSONObject restored=result;String message=failure;
            main.post(()->{restoring=false;syncing=false;if(restored!=null)applyRestored(restored);else save();done.accept(message);});
        });
        return true;
    }
    static List<Object> values(JSONArray a){ArrayList<Object> r=new ArrayList<>();for(int i=0;i<a.length();i++)r.add(a.opt(i));return r;}
    JSONObject tone(String text,String genre){JSONObject result=new JSONObject(),defs=object(rules,"tones");List<String> words=Arrays.asList(IndieCatalog.normalize(text).split(" "));Iterator<String> it=defs.keys();while(it.hasNext()){String k=it.next();JSONObject d=object(defs,k);int hits=0;HashSet<String> lex=new HashSet<>();for(Object v:values(array(d,"words")))lex.add(IndieCatalog.normalize(String.valueOf(v)));for(String w:words)if(lex.contains(w))hits++;int bonus=0;for(Object g:values(array(d,"genres")))if(IndieCatalog.normalize(genre).contains(IndieCatalog.normalize(String.valueOf(g))))bonus=1;put(result,k,Math.min(10,hits)+bonus);}return result;}
    void analyze(){StringBuilder text=new StringBuilder();for(Object v:values(lines))text.append(((JSONObject)v).optString("text")).append('\n');stories().capture(current,text.toString());put(current,"tone",tone(text.toString(),current.optString("genre")));put(current,"lyricsAnalyzed",!text.toString().trim().isEmpty());JSONObject topics=text.toString().trim().isEmpty()?new JSONObject():MusicInsightModel.analyze(text.toString());put(current,"topics",topics);put(current,"topicVersion",1);rememberTrack(key(current),current);save();}
    JSONObject statisticsReport=new JSONObject(),insightsReport=new JSONObject();private int statsDays=-1,statsRevision=-1;private String statsDimension="";private boolean statsRunning;private int statsGeneration;
    boolean statisticsBusy(){return statsRunning;}
    long databaseBytes(){return database.bytes();}
    boolean homeHistoryError;
    void requestHomeAlbums(java.util.function.Consumer<JSONArray> done){
        if(restoring){done.accept(new JSONArray());return;}
        String snapshot=data.toString();
        disk.execute(()->{JSONArray albums;boolean failed=false;try{database.write(snapshot);albums=HomeAlbums.collect(database.historySnapshot(new JSONObject(snapshot),0));}
            catch(Exception e){failed=true;try{albums=HomeAlbums.collect(new JSONObject(snapshot));}catch(Exception ignored){albums=new JSONArray();}}
            JSONArray result=albums;boolean error=failed;main.post(()->{homeHistoryError=error;done.accept(result);});});
    }
    void requestStatistics(int days,String dimension,Runnable done){
        if(restoring)return;if(statsDays==days&&statsDimension.equals(dimension)&&statsRevision==revision)return;
        if(statsDays!=days||!statsDimension.equals(dimension)){statisticsReport=new JSONObject();insightsReport=new JSONObject();}statsDays=days;statsDimension=dimension;statsRevision=revision;int serial=++statsGeneration;if(statsRunning)return;statsRunning=true;
        String snapshot=data.toString();disk.execute(()->{JSONObject selected;try{database.write(snapshot);selected=database.historySnapshot(new JSONObject(snapshot),MusicInsights.cutoff(days));}catch(Exception e){try{selected=new JSONObject(snapshot);put(selected,"historyError",true);}catch(Exception ignored){selected=new JSONObject();}}
            JSONObject report=MusicInsights.report(this,days,dimension,30,selected),details=MusicInsights.details(this,days,selected);put(report,"historyError",selected.optBoolean("historyError"));
            main.post(()->{statsRunning=false;if(serial!=statsGeneration){statsRevision=-1;requestStatistics(statsDays,statsDimension,done);return;}statisticsReport=report;insightsReport=details;done.run();});
        });
    }
    private int storyRequest;
    void cancelStories(){
        storyRequest++;
        if(stories!=null){stories.detach();stories.cancel();}
    }
    void analyzeStories(int days){
        if(restoring){stories().fail("Aguarde a restauração da biblioteca para resumir o repertório.");return;}
        checkpoint();
        int request=++storyRequest;
        stories().begin(days);
        String snapshot=data.toString();
        disk.execute(()->{
            JSONArray tracks=null;
            try{
                database.write(snapshot);
                tracks=database.storyTracks(MusicInsights.cutoff(days));
            }catch(Exception error){Diagnostics.write("Resumo: falha ao consultar escutas");}
            JSONArray result=tracks;
            main.post(()->{
                if(request!=storyRequest)return;
                if(result==null)stories().fail("Não foi possível consultar as escutas. Tente novamente.");
                else stories().analyze(result,days);
            });
        });
    }

    JSONObject statistics(int days,String dimension){return MusicInsights.report(this,days,dimension);}
    JSONObject insights(int days){return statsDays==days&&insightsReport.length()>0?insightsReport:MusicInsights.details(this,days);}
    JSONArray searches(){return array(data,"searches");}
    void rememberSearch(String query){String q=query.trim();if(q.isEmpty())return;q=q.substring(0,Math.min(200,q.length()));JSONArray a=new JSONArray();a.put(q);for(Object v:values(searches()))if(v instanceof String&&!q.equalsIgnoreCase((String)v)&&a.length()<20)a.put(v);put(data,"searches",a);save();}
    void forgetSearch(String query){JSONArray a=new JSONArray();for(Object v:values(searches()))if(!query.isEmpty()&&!query.equals(v))a.put(v);put(data,"searches",a);save();}
    JSONObject lyricStyle(){JSONObject s=new JSONObject();put(s,"lyricFont","Sans");put(s,"translationFont","Sans");put(s,"lyricColor","#F5F5F5");put(s,"translationColor","#CEE9F0");put(s,"lyricSize",26);put(s,"translationSize",21);for(String prefix:new String[]{"lyric","translation"}){put(s,prefix+"OutlineColor","#101722");put(s,prefix+"Effect","Normal");put(s,prefix+"Bold",prefix.equals("lyric"));put(s,prefix+"Italic",false);put(s,prefix+"Underline",false);}JSONObject saved=object(data,"lyricStyle");for(Iterator<String> it=saved.keys();it.hasNext();){String k=it.next();Object v=validStyle(k,saved.opt(k));if(s.has(k)&&v!=null)put(s,k,v);}return s;}
    static Object validStyle(String key,Object value){if(key.endsWith("Effect"))return Arrays.asList(LyricAppearance.EFFECTS).contains(value)?value:null;if(key.endsWith("Bold")||key.endsWith("Italic")||key.endsWith("Underline"))return value instanceof Boolean?value:null;if(key.endsWith("Font"))return Arrays.asList(LyricAppearance.FONTS).contains(value)?value:null;if(key.endsWith("Color"))return String.valueOf(value).matches("#[0-9a-fA-F]{6}")?value:null;if(key.endsWith("Size")&&value instanceof Number)return Math.max(16,Math.min(44,((Number)value).intValue()));return null;}
    void setLyricStyle(String key,Object value){JSONObject s=lyricStyle();Object v=validStyle(key,value);if(!s.has(key)||v==null)return;put(s,key,v);put(data,"lyricStyle",s);save();}
    private JSONArray syncLines;private String syncIdentity="",syncHash="";
    String syncKey(){String identity=key(current);if(syncLines==lines&&syncIdentity.equals(identity))return syncHash;syncLines=lines;syncIdentity=identity;try{java.security.MessageDigest d=java.security.MessageDigest.getInstance("SHA-256");d.update(key(current).getBytes(StandardCharsets.UTF_8));for(Object v:values(lines)){JSONObject r=(JSONObject)v;d.update((r.optInt("time",-1)+"|"+r.optString("text")+"\n").getBytes(StandardCharsets.UTF_8));}StringBuilder hex=new StringBuilder();for(byte b:d.digest())hex.append(String.format(Locale.ROOT,"%02x",b&255));syncHash=hex.toString();return syncHash;}catch(Exception e){throw new IllegalStateException(e);}}
    JSONObject syncState(){return object(object(data,"lyricSync"),syncKey());}
    boolean syncEnabled(){return syncState().optBoolean("enabled",true);}
    void setSync(boolean on){JSONObject all=object(data,"lyricSync"),s=syncState();put(s,"enabled",on);put(all,syncKey(),s);if(all.length()>500)all.remove(all.keys().next());put(data,"lyricSync",all);lyricVersion++;save();}
    void align(int row,int position){if(row<0||row>=lines.length())return;JSONObject s=syncState();int time=lines.optJSONObject(row).optInt("time",-1);if(time>=0)put(s,"offsetMs",time-position);else {JSONObject marks=object(s,"marks");put(marks,String.valueOf(row),Math.max(0,position));put(s,"marks",marks);}put(s,"enabled",true);JSONObject all=object(data,"lyricSync");put(all,syncKey(),s);put(data,"lyricSync",all);lyricVersion++;save();}
    int lineAt(int position){JSONObject s=syncState();if(!s.optBoolean("enabled",true))return -1;int selected=-1;for(int i=0;i<lines.length();i++){int t=lines.optJSONObject(i).optInt("time",-1);if(t>=0){if(t<=position+s.optInt("offsetMs"))selected=i;}else {int mark=object(s,"marks").optInt(String.valueOf(i),-1);if(mark>=0&&mark<=position)selected=i;}}return selected;}
    String syncFeedback(){JSONObject result=new JSONObject();put(result,"format","tonal-lyrics-sync-feedback-v1");put(result,"track",safe(current));put(result,"lyricFingerprint",syncKey());put(result,"alignment",syncState());put(result,"provider","LRCLIB");put(result,"notice","Ajuste local para esta versão; revise antes de compartilhar. Nenhum envio automático.");return result.toString();}
    void clearLyricSource(){lyricSource=new JSONArray();lyricTranslation=null;translationInfo=new JSONObject();lyricProviderId="";lyricSourceLabel="";lyricSourceUrl="";lyricContributor="";lyricContributorUrl="";translationNotice="";}
    /** Linhas {time,text}. Com o motor compartilhado: mesmo leitor LRC do Windows ([offset:+N] adianta N ms, padrão LRC). */
    static JSONArray parseLyrics(String text){
        if(LyricsNative.READY){JSONObject args=new JSONObject();put(args,"text",text.substring(0,Math.min(100000,text.length())));JSONObject parsed=LyricsNative.call("parseLyrics",args);JSONArray rows=parsed.optJSONArray("lines");if(rows!=null){JSONArray out=new JSONArray();boolean synced=parsed.optBoolean("synced");for(int i=0;i<rows.length()&&i<1000;i++){JSONObject r=rows.optJSONObject(i),row=new JSONObject();put(row,"time",synced?r.optInt("time",-1):-1);put(row,"text",r.optString("text"));out.put(row);}return out;}}
        return parseLyricsJava(text);
    }
    static JSONArray parseLyricsJava(String text){JSONArray result=new JSONArray();Pattern stamp=Pattern.compile("\\[(\\d{1,3}):(\\d{2})(?:[.:](\\d{1,3}))?\\]");Matcher offsetMatcher=Pattern.compile("\\[offset:([+-]?\\d+)\\]",Pattern.CASE_INSENSITIVE).matcher(text);int offset=offsetMatcher.find()?Integer.parseInt(offsetMatcher.group(1)):0;ArrayList<JSONObject> rows=new ArrayList<>();boolean synced=false;
        for(String raw:text.substring(0,Math.min(100000,text.length())).split("\n",-1)){Matcher m=stamp.matcher(raw);ArrayList<Integer> times=new ArrayList<>();int end=0;while(m.find()){String fraction=m.group(3)==null?"0":m.group(3);fraction=(fraction+"000").substring(0,3);times.add(Math.max(0,Integer.parseInt(m.group(1))*60000+Integer.parseInt(m.group(2))*1000+Integer.parseInt(fraction)+offset));end=m.end();}String line=raw.substring(end).trim();if(!times.isEmpty())synced=true;if(times.isEmpty()&&line.startsWith("["))continue;if(times.isEmpty())times.add(-1);for(int time:times){JSONObject row=new JSONObject();put(row,"time",time);put(row,"text",line);rows.add(row);}if(rows.size()>=1000)break;}
        if(synced){rows.removeIf(r->r.optInt("time")<0);rows.sort(Comparator.comparingInt(r->r.optInt("time")));}for(JSONObject row:rows)result.put(row);return result;
    }
}
