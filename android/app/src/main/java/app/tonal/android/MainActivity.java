package app.tonal.android;

import android.Manifest;
import android.app.*;
import android.content.*;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.function.Consumer;
import org.json.*;

public final class MainActivity extends Activity {
    private final AppUpdate updates = new AppUpdate(this);
    // Cores do tema ativo (AppTheme); o shell lê Ui.* ao ser construído.
    private LinearLayout root,body;
    private TextView status,now,byline,time;
    private ImageButton toggle,favoriteButton;
    private ImageView nowCover;
    private ProgressBar progress;
    private Ui ui;
    private Artwork artwork;private MusicMetadata musicMetadata;
    private CatalogScreen catalog;
    private final ArrayList<TextView> tabs=new ArrayList<>();
    private JSONObject currentTrack;
    private Runnable pendingPlayback;
    private JamClient jamClient;
    private int queueRevision;
    private int playlistLoadRevision;
    private final ContextQueue contextQueue=new ContextQueue();
    private ContextQueue.Reader queueTestReader;
    private String queueContext="",sourceContextUri="",contextTitle="";
    private boolean queueShuffled;
    private final ArrayList<JSONObject> contextTracks=new ArrayList<>();
    private int contextCursor;
    private PlaybackMemory.TonalifySnapshot restoredMemory;
    private boolean restoredPending;
    // Retomada já enviada ao motor e ainda não confirmada por ele.
    private PlaybackMemory.TonalifySnapshot resuming;
    private long resumingAt;
    // Fila que este aparelho já aceitou (memória ou edição). A janela parcial do Spotify não a trava.
    private boolean deviceQueueKnown;
    private File currentLocalFile;
    private String currentLocalTitle="";
    private long lastMemorySaveAt;
    private final java.util.function.BiConsumer<Integer,Boolean> queueEditObserver=(revision,accepted)->{
        if(!accepted&&revision==queueRevision){
            this.orderedQueue.clear();
            this.orderedCursor=0;
            queueRevision++;
            notice("A música mudou antes da edição da fila. Tente novamente.");
        }
    };
    private final Consumer<String> commandObserver=command->{if(jamClient!=null)jamClient.quiet();if(command.equals("next"))saveRepeat();if(command.equals("next")||command.equals("prev"))queueRevision++;if(command.equals("pause")){pendingPlayback=null;savePlaybackMemory(true);}if(command.equals("pause")||command.equals("stop")||command.equals("toggle")||command.equals("next")||command.equals("prev"))playlistLoadRevision++;if(command.equals("pause")||command.equals("toggle")||command.equals("next")||command.equals("prev")||command.startsWith("seek|"))cancelMix();if(command.startsWith("seek|")){anchorSeek(command.substring(5));savePlaybackMemory(false);}};
    // The engine seeks locally. Keep the shown clock on the requested position until
    // its Seeked event arrives; a late Web API poll must not pull the bar back.
    private final java.util.function.BiConsumer<String,Integer> progressObserver=(uri,position)->{confirmResume(uri);if(this.local||!uri.equals(this.currentUri))return;long now=SystemClock.elapsedRealtime();if(now<this.seekGuardUntil&&Math.abs(position-this.seekTarget)>SEEK_TOLERANCE_MS)return;this.positionMs=PositionSync.reconcile(currentPosition(),position,this.clockPlaying);this.positionAt=now;this.lastEnginePositionAt=now;};
    private final java.util.function.BiConsumer<String,Integer> trackInfoObserver=this::onEngineTrackInfo;
    private void onEngineTrackInfo(String uri,int duration){
        if(destroyed||this.local||uri==null||uri.isEmpty())return;
        // O motor carregou uma faixa por conta própria (recuperação do serviço): a tela segue o motor.
        if(restoredPending&&NativeBridge.intent.desired){restoredPending=false;restoredMemory=null;}
        if(uri.equals(this.currentUri)){
            if(duration>0&&this.durationMs<=0)this.durationMs=duration;
            return;
        }
        JSONObject stored=MusicStore.get(this).storedTrack("Spotify|||"+uri),engine=NativeBridge.engineTrack(uri);
        JSONObject row=engineRow(orderedQueue,orderedCursor,uri,duration,stored,engine);
        positionMs=0;positionAt=SystemClock.elapsedRealtime();
        expectedUri="";setTrack(row);
        // Missing album id/date (engine) or everything (placeholder): one read when allowed.
        if(row.optBoolean("unresolved")||row.optString("source").equals("engine")&&stored.optString("albumId").isEmpty())resolveTrack(uri);
    }
    /**
     * Row shown for the track the engine just loaded (0.22.2): the known queue, then the
     * library, then the engine's own metadata (a Jam guest's track), else a neutral placeholder
     * that still carries the engine duration, so the bar follows the new track from zero
     * instead of staying frozen at the end of the previous one.
     */
    static JSONObject engineRow(List<JSONObject> queue,int cursor,String uri,int duration,JSONObject stored,JSONObject engine){
        for(int n=0;n<queue.size();n++){
            int i=(cursor+n)%queue.size();
            if(uri.equals(queue.get(i).optString("uri")))return queue.get(i);
        }
        JSONObject row=new JSONObject();
        MusicStore.put(row,"uri",uri);
        if(stored!=null&&stored.length()>0&&!MusicStore.unresolved(stored)){
            MusicStore.put(row,"name",stored.optString("title"));
            MusicStore.put(row,"duration_ms",duration>0?duration:stored.optInt("durationMs"));
            JSONObject artist=new JSONObject();
            MusicStore.put(artist,"name",stored.optString("artist"));
            MusicStore.put(artist,"id",stored.optString("artistId"));
            MusicStore.put(row,"artists",new JSONArray().put(artist));
            JSONObject album=new JSONObject();
            MusicStore.put(album,"name",stored.optString("album"));
            MusicStore.put(album,"id",stored.optString("albumId"));
            if(!stored.optString("image").isEmpty()){
                JSONObject img=new JSONObject();
                MusicStore.put(img,"url",stored.optString("image"));
                MusicStore.put(album,"images",new JSONArray().put(img));
            }
            MusicStore.put(row,"album",album);
            return row;
        }
        if(engine!=null&&uri.equals(engine.optString("uri"))&&!engine.optString("name").trim().isEmpty()){
            if(duration>0)MusicStore.put(engine,"duration_ms",duration);
            return engine;
        }
        MusicStore.put(row,"name",MusicStore.UNRESOLVED_TITLE);
        MusicStore.put(row,"duration_ms",duration);
        MusicStore.put(row,"unresolved",true);
        return row;
    }
    // Unknown track from the engine: read its metadata instead of showing a placeholder.
    private String resolvingUri="";
    private void resolveTrack(String uri){
        if(destroyed||api==null||!api.loggedIn()||uri.equals(resolvingUri))return;
        String id=uri.startsWith("spotify:track:")?uri.substring(14):"";
        String path="tracks/"+id;
        if(!id.matches("[A-Za-z0-9]{22}")||(api.isBlocked("GET",path)&&!api.hasCached(path))){
            if(foreground&&!polling&&!api.isBlocked("GET","me/player"))pollPlayerState();
            return;
        }
        resolvingUri=uri;
        api.get(path,item->{
            resolvingUri="";
            if(destroyed||!uri.equals(item.optString("uri")))return;
            String engine;synchronized(NativeBridge.intent){engine=NativeBridge.intent.track;}
            boolean shown=uri.equals(currentUri);
            if(uri.equals(engine)&&!this.local){
                if(!shown){positionMs=0;positionAt=SystemClock.elapsedRealtime();expectedUri="";}
                setTrack(item);
            }else MusicStore.get(this).remember(MusicStore.spotifyTrack(item));
        },error->resolvingUri="");
    }
    // Earlier versions saved "Faixa Spotify • <id>" titles; repair a small batch per run.
    private static boolean trackRepairStarted;
    private void repairUnresolvedTracks(){
        if(trackRepairStarted||api==null||!api.loggedIn())return;
        trackRepairStarted=true;
        MusicStore store=MusicStore.get(this);
        Thread worker=new Thread(()->{java.util.List<String> keys=store.unresolvedKeys(20);if(!keys.isEmpty())handler.post(()->repairTrack(keys,0));},"TonalTrackRepair");
        worker.setPriority(Thread.MIN_PRIORITY);worker.start();
    }
    private void repairTrack(java.util.List<String> keys,int index){
        if(destroyed||index>=keys.size()||api==null||!api.loggedIn())return;
        String key=keys.get(index),uri=key.substring(key.lastIndexOf('|')+1);
        String id=uri.startsWith("spotify:track:")?uri.substring(14):"",path="tracks/"+id;
        if(!id.matches("[A-Za-z0-9]{22}")){repairTrack(keys,index+1);return;}
        if(api.isBlocked("GET",path))return;
        Runnable next=()->handler.postDelayed(()->repairTrack(keys,index+1),1500);
        api.get(path,item->{if(!destroyed&&uri.equals(item.optString("uri")))MusicStore.get(this).mergeMetadata(key,MusicStore.spotifyTrack(item));next.run();},error->next.run());
    }
    private static final int SEEK_TOLERANCE_MS=1500;private long seekGuardUntil;private int seekTarget;
    private void anchorSeek(String value){try{seekTarget=Math.max(0,Math.min(durationMs>0?durationMs:Integer.MAX_VALUE,Integer.parseInt(value)));}catch(NumberFormatException ignored){return;}positionMs=seekTarget;positionAt=SystemClock.elapsedRealtime();seekGuardUntil=positionAt+3000;}
    private boolean connecting,diagnostics,shuffle,repeat,clockPlaying;
    private int positionMs,durationMs,playbackRevision;
    private String expectedUri="",engineDeviceId="";
    private long expectedUntil;
    private long positionAt,lastEnginePositionAt;
    private SpotifyClient api,engineApi;private ListeningMix listeningMix;
    private final Handler handler=new Handler(Looper.getMainLooper());
    
    private boolean destroyed,polling,local,authorizingEngine,foreground;
    private long lastPoll;
    private String currentUri="",queriedLikeUri="";
    private final Consumer<String> statusListener=value->{if(clockPlaying)positionMs=currentPosition();positionAt=SystemClock.elapsedRealtime();clockPlaying=NativeBridge.playing;if(status!=null)status.setText(value);if(value.startsWith("Pronto •")){connecting=false;if(pendingPlayback!=null){Runnable run=pendingPlayback;pendingPlayback=null;run.run();}}if(value.startsWith("Falha")||value.startsWith("Tempo")||value.startsWith("Sessão")){connecting=false;}if(value.startsWith("Reconectando"))connecting=true;updateTransport();};
    private void pollPlayerState(){
        if(destroyed||local||!NativeBridge.ready||api==null||!api.loggedIn()||polling)return;
        if(api.isBlocked("GET","me/player"))return;
        polling=true;lastPoll=SystemClock.elapsedRealtime();
        int revision=playbackRevision;
        api.get("me/player",json->{polling=false;if(revision==playbackRevision)updatePlayer(json);},error->{polling=false;});
    }
    private final Runnable ticker=new Runnable(){public void run(){
        if(destroyed)return;
        updateTransport();
        if(!local&&api.loggedIn())jamClient.check();
        long now=SystemClock.elapsedRealtime();
        boolean freshEngine=lastEnginePositionAt>0&&now-lastEnginePositionAt<15000;
        long pollInterval=NativeBridge.playing?(freshEngine?60000:30000):0;
        if(NativeBridge.playing&&now-lastMemorySaveAt>=10000){
            lastMemorySaveAt=now;
            savePlaybackMemory(false);
        }
        retryUnconfirmedResume(now);
        if(!local&&NativeBridge.ready&&api.loggedIn()&&!polling&&pollInterval>0&&now-lastPoll>=pollInterval){
            pollPlayerState();
        }
        handler.postDelayed(this,diagnostics?2500:NativeBridge.playing||api.loggedIn()?1000:5000);
    }};
    private int dp(int n){return Math.round(n*getResources().getDisplayMetrics().density);}
    private TextView label(String text,int size,int color){TextView v=new TextView(this);v.setText(text);v.setTextSize(size);v.setTextColor(color);v.setPadding(0,dp(4),0,dp(4));return v;}
    @Override public void onCreate(Bundle savedInstanceState){
        super.onCreate(savedInstanceState);DevLog.start(this,"tonalify");LivingConfig.load(this);String themeFixture=BuildConfig.DEBUG?getIntent().getStringExtra("themeFixture"):null;if(themeFixture!=null&&AppTheme.find(this,themeFixture)!=null)AppTheme.choose(this,themeFixture);else AppTheme.apply(this);NativeBridge.repeatMode=RepeatMode.sanitize(getSharedPreferences("settings",MODE_PRIVATE).getInt("repeatMode",0));getWindow().setStatusBarColor(Ui.BG);getWindow().setNavigationBarColor(Ui.BG);
        importTestSession();
        api=new SpotifyClient(this);engineApi=new SpotifyClient(this,true);ui=new Ui(this);artwork=new Artwork(this);jamClient=new JamClient(this,api);
        diagnostics=BuildConfig.DEBUG&&(getIntent().getBooleanExtra("benchmark",false)||getIntent().getBooleanExtra("selfTest",false)||getIntent().getBooleanExtra("streamingBenchmark",false)||getIntent().getBooleanExtra("catalogTest",false));
        buildShell();catalog=new CatalogScreen(this,api,artwork,body);
        setContentView(root);updates.onOpen();if(BuildConfig.DEBUG&&getIntent().getBooleanExtra("songPageFixture",false))handler.post(()->DebugSongPage.show(this,api));if(BuildConfig.DEBUG&&getIntent().getBooleanExtra("openSetlists",false))handler.post(()->DebugSongPage.setlists(this,api));if(BuildConfig.DEBUG&&(getIntent().getBooleanExtra("mixUiFixture",false)||queueFixture()))handler.post(this::mixUiFixture);if(BuildConfig.DEBUG&&getIntent().getBooleanExtra("openTextPlaylist",false))handler.post(()->TextPlaylistWizard.show(this,api));if(BuildConfig.DEBUG&&getIntent().getBooleanExtra("openLyricStyle",false))handler.post(()->LyricAppearance.show(this,MusicStore.get(this),()->{}));NativeBridge.listeners.add(statusListener);NativeBridge.commandListeners.add(commandObserver);NativeBridge.progressObserver=progressObserver;NativeBridge.trackInfoObserver=trackInfoObserver;NativeBridge.queueEditObserver=queueEditObserver;home();if(!anyFixtureIntent()&&currentTrack==null&&!adoptRunningPlayback()&&!NativeBridge.playing)restorePlaybackMemory();String literal=getIntent().getStringExtra("literalQuery");if(literal!=null)catalog.search(literal);
        if(Build.VERSION.SDK_INT>=33)getOnBackInvokedDispatcher().registerOnBackInvokedCallback(android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT,()->{if(!catalog.back())leaveToHub();});
        if(Build.VERSION.SDK_INT>=33&&checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)!=android.content.pm.PackageManager.PERMISSION_GRANTED)requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS},10);
        loadDsp();
        if(BuildConfig.DEBUG&&getIntent().getBooleanExtra("audioSuite",false))api.worker.execute(()->AudioSelfTest.run(this));
        if(BuildConfig.DEBUG&&getIntent().getBooleanExtra("transitionSuite",false))new Thread(()->{JSONObject result;try{result=AudioSelfTest.transitions(this);}catch(Throwable error){result=new JSONObject();MusicStore.put(result,"pass",false);MusicStore.put(result,"error",String.valueOf(error));}try{java.nio.file.Files.write(new File(getExternalFilesDir(null),"transition-checks.json").toPath(),result.toString().getBytes(StandardCharsets.UTF_8));}catch(IOException ignored){}android.util.Log.i("TonalTest","TRANSITION_SUITE "+result);},"TonalTransitionSuite").start();
        if(BuildConfig.DEBUG&&getIntent().getBooleanExtra("transitionRealSuite",false))new Thread(()->{JSONObject result;try{result=AudioSelfTest.realisticTransitions(this);}catch(Throwable error){result=new JSONObject();MusicStore.put(result,"pass",false);MusicStore.put(result,"error",String.valueOf(error));}try{java.nio.file.Files.write(new File(getExternalFilesDir(null),"transition-real-checks.json").toPath(),result.toString().getBytes(StandardCharsets.UTF_8));}catch(IOException ignored){}android.util.Log.i("TonalTest","TRANSITION_REAL_SUITE "+result);},"TonalTransitionRealSuite").start();
        if(BuildConfig.DEBUG&&getIntent().getBooleanExtra("streamingBenchmark",false)){
            String uri=getIntent().getStringExtra("trackUri");
            Consumer<String> autoPlay=new Consumer<>(){public void accept(String value){if(value.startsWith("Pronto •")){NativeBridge.listeners.remove(this);if(uri!=null)NativeBridge.command(uri);}}};
            NativeBridge.listeners.add(autoPlay);connectSpotify();
        }
        if(BuildConfig.DEBUG&&(getIntent().getBooleanExtra("selfTest",false)||getIntent().getBooleanExtra("benchmark",false))){
            boolean effects=getIntent().getBooleanExtra("effects",false);
            api.worker.execute(()->{try{Dsp.selfTest();android.util.Log.i("TonalTest","DSP_SELF_TEST PASS");
                if(effects){float[] gains={3,2,0,-1,0,1,2,3,2,1};NativeBridge.audio.dsp.settings=new Dsp.Settings(gains,3,true);}
                File test=copyAsset();runOnUiThread(()->playLocal(test,"Ensaio Vorbis • 60 segundos"));
            }catch(Exception|AssertionError error){android.util.Log.e("TonalTest","SELF_TEST FAIL",error);runOnUiThread(()->status.setText(error.toString()));}});
        }
    }
    private void importTestSession(){
        if(!BuildConfig.DEBUG)return;
        File input=new File(getFilesDir(),"test-auth.json");if(!input.isFile())return;
        try{
            JSONObject seed=new JSONObject(new String(java.nio.file.Files.readAllBytes(input.toPath()),StandardCharsets.UTF_8));
            new Secrets(this).save(seed.getJSONObject("tokens"));
            getSharedPreferences("settings",0).edit().putString("clientId",seed.getString("clientId")).apply();
            File cache=new File(getFilesDir(),SpotifyClient.ENGINE_CACHE);cache.mkdirs();
            if(seed.has("credentials"))java.nio.file.Files.write(new File(cache,"credentials.json").toPath(),seed.getJSONObject("credentials").toString().getBytes(StandardCharsets.UTF_8));
            android.util.Log.i("TonalTest","SESSION_IMPORT PASS");
        }catch(Exception error){android.util.Log.e("TonalTest","SESSION_IMPORT FAILED (details withheld)");}
        finally{input.delete();}
    }
    private void home(){catalog.home();}
    void openArtist(String id){catalog.openCatalogPage("artist",id);}
    void openAlbum(String id){catalog.openCatalogPage("album",id);}
    void showHome(){home();}
    void songPageClosed(){catalog.refreshLocalHome();}
    boolean isForeground(){return foreground&&!destroyed;}
    void showJam(){jamClient.show();}
    boolean isCurrentTrack(String uri){return !local&&uri.equals(currentUri);}
    private void search(){catalog.search();}
    private void library(){catalog.library();}
    // Repeat applies now when the engine is ready; NativeBridge reapplies it after
    // every new selection, which librespot would otherwise reset.
    void cycleRepeat(){NativeBridge.repeatMode=RepeatMode.next(NativeBridge.repeatMode);saveRepeat();if(restoredPending&&restoredMemory!=null){restoredMemory.repeatMode=NativeBridge.repeatMode;savePlaybackMemory(true);}else{if(NativeBridge.ready&&!local)NativeBridge.applyRepeat();savePlaybackMemory(false);}notice(RepeatMode.notice(NativeBridge.repeatMode));}
    private void saveRepeat(){getSharedPreferences("settings",MODE_PRIVATE).edit().putInt("repeatMode",NativeBridge.repeatMode).apply();}
    void notice(String message){DevLog.write(DevLog.GUESS,"aviso na tela",message);status.setText(message);}
    void login(){
        LinearLayout content=new LinearLayout(this);content.setOrientation(LinearLayout.VERTICAL);content.setPadding(dp(20),dp(8),dp(20),0);
        TextView help=label("Use o Client ID do mesmo aplicativo configurado no Tonal para Windows. Cadastre este endereço no painel Spotify:\n"+SpotifyClient.REDIRECT,14,Ui.MUTED);help.setTextIsSelectable(true);content.addView(help);
        EditText id=new EditText(this);id.setSingleLine(true);id.setTextColor(Ui.TEXT);id.setText(getSharedPreferences("settings",0).getString("clientId",""));id.setHint("Client ID");content.addView(id);
        new AlertDialog.Builder(this).setTitle("Conectar Spotify").setView(content).setNegativeButton("Cancelar",null).setPositiveButton("Entrar",(dialog,which)->{
            PlaybackService.start(this,"authorize",null);
            status.setText("Conclua o login no navegador…");api.login(id.getText().toString().trim(),message->{status.setText(message);if(message.equals("Login concluído")){home();connectSpotify();}else if(!NativeBridge.ready)stopService(new Intent(this,PlaybackService.class));});
        }).show();
    }
    void authorizeTextPlaylist(){String id=getSharedPreferences("settings",0).getString("clientId","");if(id.isEmpty()){login();return;}api.login(id,this::notice);}
    void createPlaylist(){new AlertDialog.Builder(this).setTitle("Criar playlist").setItems(new String[]{"Playlist pessoal","Criar com Text to Tonalify…","Criar com setlist.fm…"},(d,n)->{if(n==2)SetlistWizard.show(this,api);else if(n==1)TextPlaylistWizard.show(this,api);else MusicPanel.show(this,api);}).show();}
    private void connectSpotify(){
        AudioFiles.cancel();
        if(authorizingEngine){status.setText("Conclua a autorização de reprodução no navegador…");return;}
        // O motor novo começa vazio: sem isto, Reproduzir ficava sem fila e sem posição.
        if(pendingPlayback==null)holdForResume();
        connecting=true;local=false;NativeBridge.ready=false;NativeBridge.command("stop");NativeBridge.audio.release();status.setText("Preparando conexão…");
        boolean cached=new File(new File(getFilesDir(),SpotifyClient.ENGINE_CACHE),"credentials.json").isFile();
        if(!cached&&!engineApi.loggedIn()){
            authorizingEngine=true;PlaybackService.start(this,"authorize",null);
            status.setText("Autorize também a reprodução de áudio no navegador…");
            engineApi.login(SpotifyClient.ENGINE_CLIENT_ID,message->{authorizingEngine=false;status.setText(message);if(engineApi.loggedIn())connectSpotify();else{connecting=false;pendingPlayback=null;stopService(new Intent(this,PlaybackService.class));}});
            return;
        }
        engineApi.worker.execute(()->{try{String token=cached?"":engineApi.accessToken();runOnUiThread(()->PlaybackService.start(this,"connect",token));}catch(Exception error){runOnUiThread(()->{connecting=false;pendingPlayback=null;status.setText(error.getMessage());stopService(new Intent(this,PlaybackService.class));});}});
    }
    private void clearAudioCredentials(){for(String name:new String[]{"librespot",SpotifyClient.ENGINE_CACHE})new File(new File(getFilesDir(),name),"credentials.json").delete();}
    private void mixUiFixture(){if(!BuildConfig.DEBUG)return;try{MusicStore store=MusicStore.get(this);DebugTrackChecks.run(this,store);java.nio.file.Files.write(new File(getExternalFilesDir(null),"discovery-retention-checks.json").toPath(),DebugDiscoveryChecks.run(api,store).toString().getBytes(StandardCharsets.UTF_8));for(int i=1;i<=6;i++){JSONObject t=new JSONObject();MusicStore.put(t,"provider","Fixture");MusicStore.put(t,"id","mix-fixture-"+i);MusicStore.put(t,"uri","fixture:"+i);MusicStore.put(t,"title","Mix Fixture "+i);MusicStore.put(t,"artist","Test Band");MusicStore.put(t,"album","Test Album");MusicStore.put(t,"genre","grunge");MusicStore.put(t,"year",1994);MusicStore.put(t,"durationMs",180000);store.favorite(t,true);if(i==1)store.select(t);}store.lines=new JSONArray().put(new JSONObject().put("text","Synthetic line for layout verification").put("time",-1));store.lyricStatus="Letra sintética de teste local";
        ArrayList<String> source=new ArrayList<>(),pool=new ArrayList<>();for(int i=0;i<6;i++)Collections.addAll(source,"s"+i,"Source Band","album","grunge","1994","0","0");for(int i=0;i<3;i++)Collections.addAll(pool,"p"+i,"New Band "+i,"other","grunge","1993","0","0");int[] plan=ListeningMixNative.plan(source.toArray(new String[0]),pool.toArray(new String[0]),0,false,true,42,true);JSONArray sequence=new JSONArray(),order=new JSONArray();for(int n:plan)sequence.put(n);for(int n:ListeningMixNative.order(6,42))order.put(n);JSONObject report=new JSONObject().put("native_cpp_via_jni",true).put("sequence",sequence).put("shaken_order",order).put("real_spotify_writes",0);java.nio.file.Files.write(new File(getExternalFilesDir(null),"listening-mix-tests.json").toPath(),report.toString().getBytes(StandardCharsets.UTF_8));orderedQueue.clear();for(int i=1;i<=6;i++){JSONObject t=new JSONObject().put("uri","fixture:"+i).put("name","Mix Fixture "+i).put("artists",new JSONArray().put(new JSONObject().put("name","Test Band"))).put("duration_ms",180000).put("album",new JSONObject().put("name","Test Album").put("release_date","1994"));orderedQueue.add(t);}if(getIntent().getBooleanExtra("mixWithDiscovery",false)){for(JSONObject row:orderedQueue)MusicStore.put(row,"_mixDiscoveryEnabled",true);for(int i=1;i<=2;i++)orderedQueue.add(new JSONObject().put("uri","fixture:outside-"+i).put("name","Accepted Discovery "+i).put("artists",new JSONArray().put(new JSONObject().put("name","Outside Band "+i))).put("album",new JSONObject().put("name","Outside Album")).put("duration_ms",180000).put("_mixExternal",true).put("_mixDiscoveryEnabled",true));}
        if(queueFixture() && getIntent().getBooleanExtra("queueLongFixture",false)){longQueueFixture();return;}
        orderedCursor=0;currentTrack=orderedQueue.get(0);currentUri=currentTrack.optString("uri");if(queueFixture())showQueue();else DebugLyricChecks.run(this,store,()->MusicPanel.showSong(this,api));
        }catch(Exception e){throw new IllegalStateException("Native mix fixture failed",e);}}
    private void longQueueFixture() throws Exception {
        String name="Tonal-Android-0.16.1-arm64-v8a.apk";
        JSONObject metadata=new JSONObject().put("version","v0.16.1").put("name",name).put("size",100)
            .put("url","https://github.com/mikerock12/tonal-hub/releases/download/v0.16.1/"+name)
            .put("sha256","a".repeat(64)).put("notes","Fila de teste.");
        if(AppUpdate.parse(metadata,"0.16.0")==null || AppUpdate.parse(metadata,"0.16.1")!=null)
            throw new IllegalStateException("Update metadata or version rejected");
        AppUpdate.Release cut=AppUpdate.parse(metadata.put("notes","Texto longo. ".repeat(300)),"0.16.0");
        if(cut==null || cut.notes().length()>CatalogFormat.UPDATE_NOTES_LIMIT)
            throw new IllegalStateException("Long release notes refused the update");
        metadata.remove("notes");
        try {
            AppUpdate.parse(metadata,"0.16.0");
            throw new IllegalStateException("Update offered without release notes");
        } catch(IOException expected) {}
        String id="FixturePlaylist0000000";
        String uri="spotify:playlist:"+id;
        String endpoint="playlists/"+id+"/items?limit=50";
        String nextPage="https://api.spotify.com/v1/"+endpoint+"&offset=";
        boolean fromPlayer=getIntent().getBooleanExtra("queueContextFromPlayer",false);
        boolean unknown=getIntent().getBooleanExtra("queueContextUnknown",false);
        ArrayList<JSONObject> catalog=new ArrayList<>();
        for(int i=0;i<500;i++)catalog.add(new JSONObject().put("uri",String.format(Locale.ROOT,"spotify:track:%022d",i==70?0:i))
            .put("name","Faixa de teste "+i).put("duration_ms",180000));
        orderedQueue.clear();
        currentTrack=catalog.get(0);
        currentUri=currentTrack.optString("uri");
        queueContext="";
        synchronized(NativeBridge.intent){
            NativeBridge.intent.selection=fromPlayer||unknown?"":"context|0|"+uri;
        }
        JSONArray window=new JSONArray();
        for(int i=1;i<=20;i++)window.put(catalog.get(i));
        ArrayList<JSONObject> observed=new ArrayList<>(catalog.subList(0,21));
        if(JamClient.mergeWindow(new ArrayList<>(),new ArrayList<>(observed))!=null)
            throw new IllegalStateException("Jam treated the first 20 tracks as a complete queue");
        ArrayList<JSONObject> merged=JamClient.mergeWindow(catalog,observed);
        if(merged==null||merged.size()!=500||!ContextQueue.sameTrack(merged.get(499),catalog.get(499)))
            throw new IllegalStateException("Jam lost the confirmed playlist tail");
        JSONObject queue=new JSONObject().put("currently_playing",currentTrack).put("queue",window);
        JSONObject player=new JSONObject().put("item",currentTrack).put("shuffle_state",false)
            .put("context",unknown?JSONObject.NULL:new JSONObject().put("uri",
                fromPlayer?"spotify:user:fixture:playlist:"+id:JSONObject.NULL));
        Map<String,JSONObject> responses=new HashMap<>();
        responses.put("me/player/queue",queue);
        responses.put("me/player",player);
        if(!unknown)for(int offset=0;offset<catalog.size();offset+=50){
            JSONArray items=new JSONArray();
            for(int i=offset;i<Math.min(offset+50,catalog.size());i++)items.put(new JSONObject().put("item",catalog.get(i)));
            responses.put(offset==0?endpoint:nextPage+offset,new JSONObject().put("items",items)
                .put("next",offset+50<catalog.size()?nextPage+(offset+50):JSONObject.NULL));
        }
        // The catalog failure is simulated only after the first full read delivered its last page.
        // A fixed timer raced with that read on a slow emulator: the revision changed mid-read and
        // the dialog showed "A música ou o dispositivo mudou" instead of the 500 tracks.
        String lastPage=catalog.size()>50?nextPage+((catalog.size()-1)/50*50):endpoint;
        boolean[] failureArmed={unknown};
        Runnable failCatalog=()->{
            ContextQueue.Reader available=queueTestReader;
            queueTestReader=(path,ready,error)->{
                if(path.startsWith("playlists/")||path.contains("/v1/playlists/"))handler.post(()->error.accept("HTTP 503"));
                else available.get(path,ready,error);
            };
            contextQueue.expireCatalog();
            queueRevision++;
        };
        queueTestReader=(path,ready,error)->{
            JSONObject response=responses.get(path);
            if(response==null)throw new IllegalStateException("Unexpected fixture request "+path);
            handler.post(()->{
                ready.accept(response);
                if(path.equals(lastPage)&&!failureArmed[0]){failureArmed[0]=true;handler.postDelayed(failCatalog,1500);}
            });
        };
        showQueue();
    }
    View toolbar(Runnable leave,Runnable favorites){return toolbar(leave,favorites,()->MusicPanel.showStats(this,api),()->MusicPanel.showBackup(this,api));}
    View toolbar(Runnable leave,Runnable favorites,Runnable stats,Runnable backup){
        LinearLayout header=ui.row();ui.pad(header,12,4);ImageView logo=new ImageView(this);logo.setImageDrawable(new Ui.Symbol("logo",Ui.BLUE));header.addView(logo,new LinearLayout.LayoutParams(dp(30),dp(30)));TextView brand=ui.title("  Tonalify",20);brand.setSingleLine();if(getResources().getDisplayMetrics().widthPixels/getResources().getDisplayMetrics().density<430)brand.setText("");brand.setContentDescription("Tonal Hub");ui.clickable(brand,()->{leave.run();home();});ui.weight(header,brand);
        header.addView(ui.icon("search","Buscar no Spotify",()->{leave.run();search();}),new LinearLayout.LayoutParams(dp(44),dp(44)));
        header.addView(ui.icon("heart","Biblioteca pessoal, estatísticas e letras",favorites),new LinearLayout.LayoutParams(dp(44),dp(44)));
        header.addView(ui.icon("chart","Estatísticas",stats),new LinearLayout.LayoutParams(dp(44),dp(44)));
        header.addView(ui.icon("save","Backup e restauração",backup),new LinearLayout.LayoutParams(dp(44),dp(44)));
        header.addView(ui.icon("audio","Áudio",this::audioSettings),new LinearLayout.LayoutParams(dp(44),dp(44)));
        header.addView(ui.icon("account","Conta",this::account),new LinearLayout.LayoutParams(dp(44),dp(44)));return header;
    }
    private void buildShell(){
        root=ui.column();root.setBackgroundColor(Ui.BG);
        Ui.insets(root);
        root.addView(toolbar(()->{},()->MusicPanel.show(this,api)));
        status=ui.text(NativeBridge.status,11,Ui.MUTED);status.setId(R.id.playback_status);status.setMaxLines(2);ui.pad(status,16,2);root.addView(status);
        body=ui.column();root.addView(body,new LinearLayout.LayoutParams(-1,0,1));
        LinearLayout transport=ui.column();ui.pad(transport,10,4);LinearLayout mini=ui.row();ui.pad(mini,8,5);ui.rounded(mini,Ui.CARD,8);
        nowCover=new ImageView(this);nowCover.setScaleType(ImageView.ScaleType.CENTER_CROP);ui.rounded(nowCover,Ui.PANEL,4);nowCover.setImageDrawable(new Ui.Symbol("image",Ui.MUTED));mini.addView(nowCover,new LinearLayout.LayoutParams(dp(44),dp(44)));
        LinearLayout labels=ui.column();ui.pad(labels,10,0);now=ui.line("Escolha sua música",14,Ui.TEXT);now.setId(R.id.now_title);now.setTypeface(null,Typeface.BOLD);byline=ui.line("Spotify e arquivos locais",12,Ui.MUTED);byline.setId(R.id.now_artist);labels.addView(now);ui.space(labels,4);labels.addView(byline);ui.clickable(labels,this::player);ui.weight(mini,labels);
        favoriteButton=ui.icon("heart","Favoritar música",()->MusicPanel.toggleFavorite(this,api));mini.addView(favoriteButton,new LinearLayout.LayoutParams(dp(44),dp(44)));ui.clickable(nowCover,this::player);
        toggle=ui.icon("play","Reproduzir",()->handleTransport("toggle"));ui.halloweenTransport(toggle);toggle.setId(R.id.play_pause);mini.addView(toggle,new LinearLayout.LayoutParams(dp(44),dp(44)));
        mini.addView(ui.icon("next","Próxima",()->handleTransport("next")),new LinearLayout.LayoutParams(dp(40),dp(44)));transport.addView(mini);
        progress=new ProgressBar(this,null,android.R.attr.progressBarStyleHorizontal);ui.progress(progress);progress.setMax(1000);progress.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);transport.addView(progress,new LinearLayout.LayoutParams(-1,dp(3)));
        time=ui.text("",10,Ui.MUTED);time.setId(R.id.pcm_metrics);time.setVisibility(diagnostics?View.VISIBLE:View.GONE);transport.addView(time);root.addView(transport);
        LinearLayout nav=ui.row();String[] names={"Início","Buscar","Biblioteca"},icons={"home","search","library"};Runnable[] actions={this::home,this::search,this::library};
        for(int i=0;i<3;i++){LinearLayout cell=ui.column();cell.setGravity(Gravity.CENTER);ImageView icon=new ImageView(this);icon.setImageDrawable(new Ui.Symbol(icons[i],Ui.MUTED));cell.addView(icon,new LinearLayout.LayoutParams(dp(22),dp(22)));TextView label=ui.text(names[i],11,Ui.MUTED);label.setGravity(Gravity.CENTER);ui.pad(label,0,5);cell.addView(label);tabs.add(label);final Runnable action=actions[i];ui.clickable(cell,action);nav.addView(cell,new LinearLayout.LayoutParams(0,dp(60),1));}root.addView(nav);
    }
    // New theme: rebuild the shell and catalog views in place. The engine, the
    // applied queue and its discoveries stay as they are; nothing is reloaded.
    void restyle(){CharSequence title=now.getText(),artist=byline.getText();android.graphics.drawable.Drawable cover=nowCover.getDrawable();getWindow().setStatusBarColor(Ui.BG);getWindow().setNavigationBarColor(Ui.BG);tabs.clear();CatalogScreen old=catalog;buildShell();catalog=new CatalogScreen(this,api,artwork,body);old.close();setContentView(root);home();now.setText(title);byline.setText(artist);if(cover!=null)nowCover.setImageDrawable(cover);updateTransport();}
    void selectTab(String page){int active=page.equals("search")?1:page.equals("library")?2:0;for(int i=0;i<tabs.size();i++)tabs.get(i).setTextColor(i==active?Ui.TEXT:Ui.MUTED);}
    private void account(){
        String[] names=api.loggedIn()?new String[]{"Atualizar autorização da biblioteca","Conectar motor Spotify","Áudio","Temas","Configurações gráficas","Escolher fontes das letras das músicas","Logs dev","Abrir arquivo de áudio","Testar áudio por 60 segundos","Refazer autorização do áudio","Parar motor de áudio","Sobre","Sair do Spotify"}:new String[]{"Entrar com Spotify","Áudio","Temas","Configurações gráficas","Escolher fontes das letras das músicas","Logs dev","Abrir arquivo de áudio","Testar áudio por 60 segundos","Sobre"};
        new AlertDialog.Builder(this).setTitle("Tonalify • "+BuildConfig.VERSION_NAME).setItems(names,(dialog,index)->{switch(names[index]){
            case "Entrar com Spotify":case "Atualizar autorização da biblioteca":login();break;
            case "Conectar motor Spotify":connectSpotify();break;case "Áudio":audioSettings();break;case "Temas":AppTheme.pick(this,this::restyle);break;case "Configurações gráficas":GraphicsSettingsDialog.show(this);break;case "Escolher fontes das letras das músicas":LyricSourcesDialog.show(this);break;case "Logs dev":DevLogDialog.show(this);break;case "Abrir arquivo de áudio":openFile();break;
            case "Testar áudio por 60 segundos":api.worker.execute(()->{try{File test=copyAsset();runOnUiThread(()->playLocal(test,"Ensaio de áudio Vorbis"));}catch(IOException e){runOnUiThread(()->notice(e.getMessage()));}});break;
            case "Refazer autorização do áudio":stopService(new Intent(this,PlaybackService.class));engineApi.logout();clearAudioCredentials();connectSpotify();break;
            case "Parar motor de áudio":pendingPlayback=null;connecting=false;stopService(new Intent(this,PlaybackService.class));notice("Motor parado");break;
            case "Sobre":updates.about();break;
            case "Sair do Spotify":pendingPlayback=null;connecting=false;restoredPending=false;restoredMemory=null;resuming=null;deviceQueueKnown=false;PlaybackMemory.clearTonalify(this);stopService(new Intent(this,PlaybackService.class));api.logout();engineApi.logout();clearAudioCredentials();contextQueue.clear();contextTracks.clear();contextCursor=0;queueContext="";sourceContextUri="";contextTitle="";queueRevision++;local=false;currentLocalFile=null;currentLocalTitle="";currentTrack=null;currentUri="";now.setText("Escolha sua música");byline.setText("Spotify e arquivos locais");nowCover.setImageDrawable(new Ui.Symbol("image",Ui.MUTED));home();break;
        }}).setNegativeButton("Fechar",null).show();
    }
    final ArrayList<JSONObject> orderedQueue=new ArrayList<>();int orderedCursor;
    void cancelMix(){if(listeningMix!=null)listeningMix.cancel();}
    void playMix(ArrayList<JSONObject> tracks,int selected,boolean random,boolean discovery,boolean album){playMix(tracks,selected,random,discovery,album,"");}
    void playMix(ArrayList<JSONObject> tracks,int selected,boolean random,boolean discovery,boolean album,String title){if(listeningMix==null)listeningMix=new ListeningMix(api,MusicStore.get(this));listeningMix.prepare(tracks,selected,random,discovery,album,result->{if(!destroyed&&foreground&&!result.isEmpty()){contextTitle=title==null?"":title;sourceContextUri="";NativeBridge.command("shuffle:off");playTracks(result,0,"",result.get(0),false,title);}},this::notice);}
    void playTracks(ArrayList<JSONObject> tracks,int index,String context,JSONObject selected){
        playTracks(tracks,index,context,selected,false,"");
    }
    void playTracks(ArrayList<JSONObject> tracks,int index,String context,JSONObject selected,boolean completeCatalog){
        playTracks(tracks,index,context,selected,completeCatalog,"");
    }
    void playTracks(ArrayList<JSONObject> tracks,int index,String context,JSONObject selected,boolean completeCatalog,String title){
        int request=++playlistLoadRevision;
        final String safeTitle=title==null?"":title;
        if(foreground&&api.loggedIn()&&context.startsWith("spotify:playlist:")&&index>=0&&index<tracks.size()
                && !selected.optBoolean("is_local")&&selected.optBoolean("is_playable",true)){
            int occurrence=0;
            for(int i=0;i<index;i++){
                JSONObject row=tracks.get(i);
                if(!row.optBoolean("is_local")&&row.optBoolean("is_playable",true)&&ContextQueue.sameTrack(selected,row))
                    occurrence++;
            }
            final int chosen=occurrence;
            Consumer<ArrayList<JSONObject>> launch=rows->{
                int seen=0;
                for(int i=0;i<rows.size();i++){
                    JSONObject row=rows.get(i);
                    if(!ContextQueue.sameTrack(row,selected)||row.optBoolean("is_local")||
                            !row.optBoolean("is_playable",true)||seen++!=chosen)continue;
                    sourceContextUri=context;contextTitle=safeTitle;
                    startTracks(rows,i,"",row,false,context,safeTitle);
                    return;
                }
                notice("A lista completa não pôde ser carregada. A fila pode aparecer parcial.");
                startTracks(tracks,index,context,selected,false,context,safeTitle);
            };
            if(completeCatalog)launch.accept(tracks);
            else {
                notice("Carregando as faixas da playlist…");
                int transport=playbackRevision;
                contextQueue.playlistForPlayback(api::get,context,
                        ()->foreground&&!destroyed&&request==playlistLoadRevision&&transport==playbackRevision,launch);
            }
            return;
        }
        startTracks(tracks,index,context,selected,completeCatalog,context,safeTitle);
    }
    private void startTracks(ArrayList<JSONObject> tracks,int index,String context,JSONObject selected,boolean completeCatalog,String memoryContextUri,String memoryContextTitle){
        if(!foreground)return;
        restoredPending=false;restoredMemory=null;resuming=null;
        cancelMix();
        if(!api.loggedIn()){login();return;}if(index<0||index>=tracks.size())return;
        if(!selected.optString("uri").startsWith("spotify:track:")||selected.optBoolean("is_local")||(selected.has("is_playable")&&!selected.optBoolean("is_playable"))){notice("Esta faixa não está disponível para streaming nesta conta.");return;}
        // 0.22.0: coleções podem ter até 10.000 faixas carregadas; só a janela que vai à fila é lembrada.
        for(int i=Math.max(0,index-250);i<tracks.size()&&i<Math.max(0,index-250)+PlaylistNative.queueMax();i++)MusicStore.get(this).remember(MusicStore.spotifyTrack(tracks.get(i)));
        orderedQueue.clear();
        orderedCursor=0;
        contextTracks.clear();
        contextCursor=0;
        contextQueue.clear();
        deviceQueueKnown=false;
        if(completeCatalog)contextQueue.rememberCatalog(context,tracks);
        queueRevision++;
        ArrayList<String> uris=new ArrayList<>();
        int selectedIndex=0;
        for(int i=Math.max(0,index-250);i<tracks.size()&&uris.size()<500;i++){
            JSONObject track=tracks.get(i);
            String uri=track.optString("uri");
            if(!uri.startsWith("spotify:track:")||track.optBoolean("is_local")||
                    (track.has("is_playable")&&!track.optBoolean("is_playable")))continue;
            if(i==index)selectedIndex=uris.size();
            uris.add(uri);
            if(context.isEmpty())orderedQueue.add(track);
            else contextTracks.add(track);
        }
        if(uris.isEmpty())return;
        prefetchOrigins(tracks.subList(index,Math.min(tracks.size(),index+PlaylistNative.queueMax())));
        if(context.isEmpty())orderedCursor=selectedIndex;
        else contextCursor=selectedIndex;
        deviceQueueKnown=!uris.isEmpty()&&(context.isEmpty()||completeCatalog);
        queueContext=context;sourceContextUri=memoryContextUri==null?"":memoryContextUri;contextTitle=memoryContextTitle==null?"":memoryContextTitle;queueShuffled=false;
        String command=context.isEmpty()?"queue|"+selectedIndex+"|"+String.join(",",uris):"context|"+selected.optInt("_contextIndex",index)+"|"+context;
        final String selectionCommand=command;
        AudioFiles.cancel();playbackRevision++;expectedUri=selected.optString("uri");expectedUntil=SystemClock.elapsedRealtime()+15000;local=false;currentLocalFile=null;currentLocalTitle="";setTrack(selected);clockPlaying=false;positionMs=0;positionAt=SystemClock.elapsedRealtime();pendingPlayback=()->{NativeBridge.command(selectionCommand);lastPoll=0;};
        savePlaybackMemory(false);
        if(NativeBridge.ready){Runnable run=pendingPlayback;pendingPlayback=null;run.run();}else if(!connecting)connectSpotify();
    }
    void showQueue(){new MixQueueDialog(this,api,MusicStore.get(this)).show();}

    enum QueuePlacement { ADDED, NEXT, LAST }
    private record QueueInsertion(JSONObject track, QueuePlacement placement) {}
    private final ArrayList<QueueInsertion> queueInsertions = new ArrayList<>();
    private int queueRequested;
    int queueRevision(){return queueRevision;}
    private boolean queueFixture(){return BuildConfig.DEBUG&&getIntent().getBooleanExtra("queueEditorFixture",false);}
    boolean canEditQueue(){
        return isForeground()&&!local&&(NativeBridge.ready||queueFixture()||(restoredPending&&restoredMemory!=null&&"spotify".equals(restoredMemory.mode)))&&!currentUri.isEmpty()
                &&(jamClient==null||!jamClient.active()||!jamClient.capacityExceeded);
    }

    void replaceKnownQueue(ArrayList<JSONObject> rows){
        cancelMix();
        contextQueue.clear();
        contextTracks.clear();
        contextCursor=0;
        orderedQueue.clear();
        orderedQueue.addAll(rows);
        orderedCursor=0;
        deviceQueueKnown=!rows.isEmpty();
        queueRevision++;
        prefetchOrigins(rows);
        savePlaybackMemory(false);
    }
    /** 0.22.1: the queue search needs every artist's origin; fill the cache quietly (MusicBrainz batches, low priority). */
    private void prefetchOrigins(java.util.List<JSONObject> rows){
        if(rows.isEmpty())return;
        ArrayList<String[]> wanted=new ArrayList<>();
        for(int i=0;i<rows.size()&&i<PlaylistNative.queueMax();i++)ArtistOrigins.combine(null,rows.get(i).optJSONArray("artists"),wanted);
        if(!wanted.isEmpty())ArtistOrigins.get(this).prefetch(wanted);
    }

    ArrayList<JSONObject> knownQueueForJam(String anchor) {
        if (orderedCursor<orderedQueue.size() && anchor.equals(orderedQueue.get(orderedCursor).optString("uri")))
            return new ArrayList<>(orderedQueue.subList(orderedCursor,orderedQueue.size()));
        return contextQueue.knownForJam(anchor,queueContext);
    }

    boolean editQueue(ArrayList<JSONObject> rows,int revision){
        if(!canEditQueue()||revision!=queueRevision||rows.isEmpty()||rows.size()>500
                ||!isCurrentTrack(rows.get(0).optString("uri")))return false;
        ArrayList<String> uris=new ArrayList<>(rows.size());
        for(JSONObject row:rows){
            String uri=row.optString("uri");
            if(!queueFixture()&&!uri.matches("spotify:track:[A-Za-z0-9]{22}"))return false;
            uris.add(uri);
        }
        replaceKnownQueue(rows);
        if(restoredPending&&restoredMemory!=null&&"spotify".equals(restoredMemory.mode)){
            ArrayList<JSONObject> updated=new ArrayList<>();
            for(int i=0;i<restoredMemory.queueIndex&&i<restoredMemory.queue.size();i++)updated.add(restoredMemory.queue.get(i));
            updated.addAll(rows);
            restoredMemory.queue.clear();
            restoredMemory.queue.addAll(updated);
            restoredMemory.queueOrdered=true;
            rebuildRestoredCommand();
            savePlaybackMemory(true);
            return true;
        }
        if(!queueFixture())
            NativeBridge.command("editqueue|"+queueRevision+"|"+currentUri+"|queue|0|"+String.join(",",uris));
        return true;
    }

    /** Reorders only the upcoming entries by a TrackSort mode; the current track keeps playing. */
    void sortQueue(String mode,boolean descending){
        queueSnapshot(snapshot->{
            ArrayList<JSONObject> tracks=snapshot.tracks();int revision=queueRevision;
            if(snapshot.partial()){notice("Fila parcial do Spotify: a ordem da fila não foi alterada.");return;}
            if(tracks.size()<3)return;
            ArrayList<JSONObject> next=new ArrayList<>(tracks.subList(1,tracks.size()));
            TrackSort.whenReady(api,next,mode,()->!isFinishing()&&revision==queueRevision,()->{
                ArrayList<JSONObject> rows=new ArrayList<>();rows.add(tracks.get(0));rows.addAll(TrackSort.sorted(next,t->t,mode,descending,MusicStore.get(this)));
                notice(editQueue(rows,revision)?"Fila ordenada: "+TrackSort.label(mode,descending):"A fila mudou ou não está disponível para edição.");
            },this::notice);
        },error->notice("Não foi possível consultar a fila. "+error));
    }

    boolean playQueueEntry(ArrayList<JSONObject> rows,String anchor,int revision,boolean skipping) {
        if(!canEditQueue()||revision!=queueRevision||!isCurrentTrack(anchor)||rows.isEmpty())return false;
        if(queueFixture()){
            replaceKnownQueue(rows);
            currentTrack=rows.get(0);
            currentUri=currentTrack.optString("uri");
            return true;
        }
        if(!api.loggedIn()||rows.stream().anyMatch(row->!row.optString("uri").matches("spotify:track:[A-Za-z0-9]{22}")
                ||row.optBoolean("is_local")||!row.optBoolean("is_playable",true)))return false;
        if(skipping){
            NativeBridge.repeatMode=RepeatMode.afterCommand(NativeBridge.repeatMode,"next");
            saveRepeat();
        }
        playTracks(rows,0,"",rows.get(0));
        return true;
    }

    // _queueAdded > 0: "Adicionar à fila" em ordem de inclusão; < 0: "Colocar como
    // próxima"; 0: faixa comum. A próxima escolhida entra logo após a atual e o
    // bloco contíguo de próximas fica sempre à frente das adições (igual ao Windows).
    static int queueInsertionIndex(java.util.List<JSONObject> rows,QueuePlacement placement){
        if(placement==QueuePlacement.LAST)return rows.size();
        if(placement==QueuePlacement.NEXT)return Math.min(1,rows.size());
        int at=1;while(at<rows.size()&&rows.get(at).optLong("_queueAdded")<0)at++;
        long lastAdded=0;
        for(int i=1;i<rows.size();i++){long sequence=rows.get(i).optLong("_queueAdded");if(sequence>lastAdded){lastAdded=sequence;at=Math.max(at,i+1);}}
        return Math.min(at,rows.size());
    }
    static long queueInsertionMarker(java.util.List<JSONObject> rows,QueuePlacement placement){
        if(placement==QueuePlacement.NEXT)return -1;
        if(placement==QueuePlacement.LAST)return 0;
        long lastAdded=0;for(int i=1;i<rows.size();i++)lastAdded=Math.max(lastAdded,rows.get(i).optLong("_queueAdded"));
        return lastAdded+1;
    }
    void insertInQueue(JSONObject track,QueuePlacement placement){
        insertTracksInQueue(Collections.singletonList(track),placement);
    }
    void insertTracksInQueue(java.util.List<JSONObject> tracks,QueuePlacement placement){
        insertTracksInQueue(tracks,placement,tracks.size());
    }
    // 0.20.0: teto único da fila (PlaylistNative.queueMax, núcleo C++ compartilhado). Entra só o que
    // cabe e o aviso diz quantas entraram. sourceTotal > tracks.size() quando a origem tinha mais
    // músicas do que as carregadas para a fila (playlist ou álbum cortado no próprio teto).
    void insertTracksInQueue(java.util.List<JSONObject> tracks,QueuePlacement placement,int sourceTotal){
        ArrayList<JSONObject> accepted=new ArrayList<>();
        for(JSONObject track:tracks)if(track.optString("uri").matches("spotify:track:[A-Za-z0-9]{22}"))accepted.add(track);
        if(!canEditQueue()||accepted.isEmpty()){
            notice("Inicie uma seleção no Tonalify antes de editar a fila.");
            return;
        }
        final int max=PlaylistNative.queueMax();
        final int requested=accepted.size()+Math.max(0,sourceTotal-tracks.size());
        if(queueInsertions.size()>=max){notice(PlaylistNative.queueLimitMessage(0,requested));return;}
        boolean start=queueInsertions.isEmpty();
        queueRequested+=requested;
        for(JSONObject track:accepted){if(queueInsertions.size()>=max)break;queueInsertions.add(new QueueInsertion(track,placement));}
        if(!start)return;
        int revision=queueRevision;
        queueSnapshot(snapshot->{
            ArrayList<JSONObject> rows=snapshot.tracks();
            ArrayList<QueueInsertion> additions=new ArrayList<>(queueInsertions);
            int requestedAll=Math.max(queueRequested,additions.size());
            queueInsertions.clear();queueRequested=0;
            if(snapshot.partial()){notice("A fila disponível é parcial. A ordem atual foi preservada.");return;}
            if(revision!=queueRevision||rows.isEmpty()){
                notice("A música mudou. Tente adicionar novamente.");
                return;
            }
            int fits=PlaylistNative.queueFit(rows.size(),additions.size())[0];
            int added=0;
            for(QueueInsertion insertion:additions){
                if(added>=fits||rows.size()>=max)break;
                JSONObject item=new JSONObject();
                for(Iterator<String> keys=insertion.track().keys();keys.hasNext();){
                    String key=keys.next();
                    MusicStore.put(item,key,insertion.track().opt(key));
                }
                int at=queueInsertionIndex(rows,insertion.placement());
                MusicStore.put(item,"_queueAdded",queueInsertionMarker(rows,insertion.placement()));
                rows.add(at,item);
                added++;
            }
            if(added>0&&!editQueue(rows,revision)){notice("Não foi possível editar esta fila.");return;}
            if(added<requestedAll)notice(PlaylistNative.queueLimitMessage(added,requestedAll));
            else notice(PlaylistNative.queueAddedMessage(added));
        },error->{queueInsertions.clear();queueRequested=0;notice(error);});
    }

    void queueSnapshot(Consumer<ContextQueue.Snapshot> ready,Consumer<String> error){
        if(restoredPending&&restoredMemory!=null&&"spotify".equals(restoredMemory.mode)&&!restoredMemory.queue.isEmpty()){
            int start=Math.max(0,Math.min(restoredMemory.queueIndex,restoredMemory.queue.size()-1));
            ready.accept(new ContextQueue.Snapshot(new ArrayList<>(restoredMemory.queue.subList(start,restoredMemory.queue.size())),PlaybackMemoryNative.blocksEditing(true,false)));
            return;
        }
        if(orderedCursor<orderedQueue.size()&&isCurrentTrack(orderedQueue.get(orderedCursor).optString("uri"))){
            ready.accept(new ContextQueue.Snapshot(new ArrayList<>(orderedQueue.subList(orderedCursor,orderedQueue.size())),PlaybackMemoryNative.blocksEditing(true,false)));
            return;
        }
        if(deviceQueueKnown&&contextCursor>=0&&contextCursor<contextTracks.size()&&isCurrentTrack(contextTracks.get(contextCursor).optString("uri"))){
            ready.accept(new ContextQueue.Snapshot(new ArrayList<>(contextTracks.subList(contextCursor,contextTracks.size())),PlaybackMemoryNative.blocksEditing(true,false)));
            return;
        }
        int revision=queueRevision;
        String anchor=currentUri,context=queueContext;
        String selected;
        synchronized(NativeBridge.intent){selected=ContextQueue.selectionUri(NativeBridge.intent.selection);}
        ContextQueue.Reader reader=BuildConfig.DEBUG&&queueTestReader!=null?queueTestReader:api::get;
        contextQueue.read(reader,currentTrack,anchor,context,selected,queueShuffled,
                ()->revision==queueRevision&&isCurrentTrack(anchor),snapshot->{
                    if(deviceQueueKnown&&contextCursor>=0&&contextCursor<contextTracks.size()&&isCurrentTrack(contextTracks.get(contextCursor).optString("uri"))
                            &&!PlaybackMemoryNative.blocksEditing(true,snapshot.partial())){
                        ready.accept(new ContextQueue.Snapshot(new ArrayList<>(contextTracks.subList(contextCursor,contextTracks.size())),false));
                        return;
                    }
                    if(!snapshot.partial()&&!snapshot.tracks().isEmpty()){
                        contextTracks.clear();
                        contextTracks.addAll(snapshot.tracks());
                        contextCursor=0;
                        savePlaybackMemory(false);
                    }
                    ready.accept(snapshot);
                },error);
    }

    void applyPreparedQueue(ArrayList<JSONObject> queue,String anchor){
        if(!isCurrentTrack(anchor)||!editQueue(queue,queueRevision))
            notice("A fila mudou ou não está disponível para edição.");
    }
    void searchArtist(String query){catalog.search(query);}
    void playPersonal(JSONArray values){playPersonalMix(values,false,false);}
    void insertPersonalInQueue(JSONArray values){
        ArrayList<JSONObject> tracks=new ArrayList<>();
        for(Object value:MusicStore.values(values)){
            JSONObject t=(JSONObject)value;if(!t.optString("provider").equals("Spotify"))continue;
            JSONObject item=new JSONObject();MusicStore.put(item,"uri",t.optString("uri"));MusicStore.put(item,"name",t.optString("title"));MusicStore.put(item,"duration_ms",t.optInt("durationMs"));
            JSONObject artist=new JSONObject();MusicStore.put(artist,"name",t.optString("artist"));MusicStore.put(artist,"id",t.optString("artistId"));MusicStore.put(item,"artists",new JSONArray().put(artist));
            JSONObject album=new JSONObject();MusicStore.put(album,"name",t.optString("album"));MusicStore.put(album,"id",t.optString("albumId"));JSONObject image=new JSONObject();MusicStore.put(image,"url",t.optString("image"));MusicStore.put(album,"images",new JSONArray().put(image));MusicStore.put(item,"album",album);tracks.add(item);
        }
        if(!tracks.isEmpty())insertTracksInQueue(tracks,QueuePlacement.ADDED);
    }
    void playPersonalMix(JSONArray values,boolean random,boolean discovery){ArrayList<JSONObject> tracks=new ArrayList<>();for(Object v:MusicStore.values(values)){JSONObject t=(JSONObject)v;if(t.optString("provider").equals("Local")){if(tracks.isEmpty()){playLocal(new File(t.optString("localFile")),t.optString("title"));return;}continue;}if(!t.optString("provider").equals("Spotify"))continue;JSONObject item=new JSONObject();MusicStore.put(item,"uri",t.optString("uri"));MusicStore.put(item,"name",t.optString("title"));MusicStore.put(item,"duration_ms",t.optInt("durationMs"));JSONObject artist=new JSONObject();MusicStore.put(artist,"name",t.optString("artist"));MusicStore.put(artist,"id",t.optString("artistId"));MusicStore.put(item,"artists",new JSONArray().put(artist));JSONObject album=new JSONObject();MusicStore.put(album,"name",t.optString("album"));MusicStore.put(album,"id",t.optString("albumId"));if(t.optInt("year")>0)MusicStore.put(album,"release_date",String.valueOf(t.optInt("year")));JSONObject img=new JSONObject();MusicStore.put(img,"url",t.optString("image"));MusicStore.put(album,"images",new JSONArray().put(img));MusicStore.put(item,"album",album);tracks.add(item);}if(!tracks.isEmpty()){if(random||discovery)playMix(tracks,0,random,discovery,false);else playTracks(tracks,0,"",tracks.get(0));}}
    void trackPersonalMenu(JSONObject track){MusicPanel.trackMenu(this,api,track);}
    /** Ocorrência mais próxima do cursor (a de frente vence o empate): Anterior e volta ao começo não perdem a fila. */
    static int nearestRow(List<JSONObject> queue,int cursor,JSONObject item){
        int size=queue.size(),from=Math.max(0,Math.min(cursor,size-1));
        for(int distance=0;distance<size;distance++)for(int at:new int[]{from+distance,from-distance})
            if(at>=0&&at<size&&ContextQueue.sameTrack(queue.get(at),item))return at;
        return -1;
    }
    private void setTrack(JSONObject item){boolean changed=!item.optString("uri").equals(currentUri);if(changed){seekGuardUntil=0;lastEnginePositionAt=0;queueRevision++;}if(changed&&!orderedQueue.isEmpty()){boolean holdRestored=restoredPending||(!expectedUri.isEmpty()&&!item.optString("uri").equals(expectedUri)&&SystemClock.elapsedRealtime()<expectedUntil);if(!holdRestored){int found=nearestRow(orderedQueue,orderedCursor,item);if(found<0){if(jamClient==null||!jamClient.active()){orderedQueue.clear();orderedCursor=0;deviceQueueKnown=false;}}else orderedCursor=found;}}if(changed&&!contextTracks.isEmpty()){int found=nearestRow(contextTracks,contextCursor,item);if(found>=0)contextCursor=found;}MusicStore journal=MusicStore.get(this);journal.select(item.optBoolean("unresolved")?MusicStore.unresolvedSpotify(item.optString("uri")):MusicStore.spotifyTrack(item));if(musicMetadata==null){if(journal.metadata!=null)journal.metadata.close();musicMetadata=new MusicMetadata(journal,api);journal.metadata=musicMetadata;}musicMetadata.enrich(journal.current);currentTrack=item;currentUri=item.optString("uri");if(!currentUri.isEmpty()&&!currentUri.equals(queriedLikeUri)){queriedLikeUri=currentUri;String requested=currentUri;String likePath="me/library/contains?uris="+SpotifyClient.encode(requested);if(!api.isBlocked("GET",likePath)||api.hasCached(likePath))api.get(likePath,r->{JSONArray items=r.optJSONArray("items");if(requested.equals(currentUri)&&items!=null&&items.length()>0)MusicStore.get(this).favorite(MusicStore.spotifyTrack(item),items.optBoolean(0));},error->{});}now.setText(item.optString("name"));byline.setText(CatalogScreen.artists(item));durationMs=item.optInt("duration_ms");artwork.load(nowCover,journal.current.optString("image"));if(changed&&!restoredPending)savePlaybackMemory(false);}
    private void updatePlayer(JSONObject json){if(local||!NativeBridge.ready)return;if(PlaybackMemoryNative.preserveRestored(restoredPending,json.optBoolean("is_playing")))return;JSONObject device=json.optJSONObject("device");if(engineDeviceId.isEmpty())try{engineDeviceId=new String(java.nio.file.Files.readAllBytes(new File(new File(getFilesDir(),SpotifyClient.ENGINE_CACHE),"device-id").toPath()),StandardCharsets.UTF_8).trim();}catch(IOException ignored){}boolean ours=device!=null&&!engineDeviceId.isEmpty()&&engineDeviceId.equals(device.optString("id"));if(restoredPending&&json.optBoolean("is_playing")){if(!ours||json.optJSONObject("item")==null)return;restoredPending=false;restoredMemory=null;}if(!ours)return;JSONObject item=json.optJSONObject("item");if(item!=null){if(!expectedUri.isEmpty()){if(!expectedUri.equals(item.optString("uri"))&&SystemClock.elapsedRealtime()<expectedUntil)return;expectedUri="";}String confirmedContext=ContextQueue.contextUri(json);boolean confirmedShuffle=json.optBoolean("shuffle_state");if(!confirmedContext.isEmpty()&&!confirmedContext.equals(queueContext)){queueContext=confirmedContext;if(orderedQueue.isEmpty())queueRevision++;}if(json.has("shuffle_state")&&confirmedShuffle!=queueShuffled){queueShuffled=confirmedShuffle;if(orderedQueue.isEmpty())queueRevision++;}if(!item.optString("uri").equals(currentUri)||currentTrack==null||Artwork.url(currentTrack).isEmpty()){if(!item.optString("uri").equals(currentUri)){durationMs=item.optInt("duration_ms");positionMs=json.optInt("progress_ms");positionAt=SystemClock.elapsedRealtime();}setTrack(item);}int remote=json.optInt("progress_ms");long now=SystemClock.elapsedRealtime();if((lastEnginePositionAt==0||now-lastEnginePositionAt>10000)&&(now>=seekGuardUntil||Math.abs(remote-seekTarget)<=SEEK_TOLERANCE_MS)){positionMs=PositionSync.reconcile(currentPosition(),remote,clockPlaying);positionAt=now;}else{positionMs=currentPosition();positionAt=now;}clockPlaying=NativeBridge.playing&&json.optBoolean("is_playing");durationMs=item.optInt("duration_ms");}}
    private static void changedText(TextView view,String value){if(!value.contentEquals(view.getText()))view.setText(value);}
    /** Posição no som: desconta a pré-rolagem das transições (o motor está adiantado). */
    int audiblePosition(){return Math.max(0,currentPosition()-NativeBridge.audio.transitionLatencyMs());}
    int currentPosition(){return (int)Math.min(durationMs,positionMs+(clockPlaying?SystemClock.elapsedRealtime()-positionAt:0));}
    private void updateTransport(){if(favoriteButton!=null){boolean liked=MusicStore.get(this).liked(MusicStore.get(this).current);String label=liked?"Remover das favoritas":"Favoritar música";if(!label.contentEquals(favoriteButton.getContentDescription())){favoriteButton.setContentDescription(label);favoriteButton.setImageDrawable(new Ui.Symbol(liked?"heart_filled":"heart",liked?Ui.BLUE:Ui.TEXT));}}if(toggle!=null){String description=NativeBridge.playing?"Pausar":"Reproduzir";if(!description.contentEquals(toggle.getContentDescription())){toggle.setContentDescription(description);ui.setTransport(toggle,NativeBridge.playing);}}if(progress!=null)progress.setProgress(durationMs>0?(int)(audiblePosition()*1000L/durationMs):0);if(time!=null&&diagnostics){long frames=NativeBridge.audio.frames.get(),blocks=NativeBridge.audio.blocks.get();double micros=blocks==0?0:NativeBridge.audio.dspNanos.get()/1000.0/blocks;changedText(time,String.format(java.util.Locale.ROOT,"PCM: %,d frames · DSP %.0f µs/bloco · underruns %d",frames,micros,NativeBridge.audio.underruns()));}}
    private void player(){MusicPanel.showSong(this,api);}
    private ScrollView playerScroll(View panel){ScrollView scroll=new ScrollView(this);scroll.addView(panel);return scroll;}
    // API 33+ uses the registered OnBackInvokedCallback; this fallback is for API 28–32.
    @android.annotation.SuppressLint("GestureBackNavigation")
    @Override public void onBackPressed(){if(Build.VERSION.SDK_INT<33&&(catalog==null||!catalog.back()))leaveToHub();}
    // Tonalify has its own task now; leaving it returns to the Hub as before.
    private void leaveToHub(){HubActivity.open(this,HubActivity.class,"");finish();}
    private void openFile(){Intent intent=new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").putExtra(Intent.EXTRA_MIME_TYPES,new String[]{"audio/*","application/octet-stream"}).addCategory(Intent.CATEGORY_OPENABLE);startActivityForResult(intent,20);}
    @Override protected void onActivityResult(int request,int result,Intent data){super.onActivityResult(request,result,data);TextPlaylistWizard.photoResult(this,request,result,data);TextPlaylistWizard.logResult(this,request,result,data);DevLogDialog.result(this,request,result,data);PlaylistExportDialog.folderResult(this,request,result,data);MusicPanel.photoResult(this,request,result,data);MusicPanel.backupResult(this,request,result,data);LyricSourcesDialog.importResult(this,request,result,data);DriveSync.authorizationResult(this,request,result,data);if(request==20&&result==RESULT_OK&&data!=null&&data.getData()!=null){Uri uri=data.getData();api.worker.execute(()->{try{
        File file=new File(getCacheDir(),"audio-open-"+System.nanoTime());try(InputStream input=getContentResolver().openInputStream(uri);OutputStream output=new FileOutputStream(file)){if(input==null)throw new IOException("Arquivo inacessível");byte[] bytes=new byte[65536];int n;long total=0;while((n=input.read(bytes))!=-1){total+=n;if(total>512L*1024*1024)throw new IOException("Limite desta prévia: 512 MB por arquivo");output.write(bytes,0,n);}}
        runOnUiThread(()->playLocal(file,"Arquivo local"));
    }catch(Exception error){runOnUiThread(()->status.setText(error.getMessage()));}});}}
    private File copyAsset() throws IOException {File file=new File(getCacheDir(),"benchmark.ogg");if(!file.exists())try(InputStream input=getAssets().open("benchmark.ogg");OutputStream output=new FileOutputStream(file)){byte[] bytes=new byte[65536];int n;while((n=input.read(bytes))!=-1)output.write(bytes,0,n);}return file;}
    private void playLocal(File file,String name){
        restoredPending=false;restoredMemory=null;resuming=null;deviceQueueKnown=false;
        NativeBridge.playing=false;NativeBridge.ready=false;clockPlaying=false;positionMs=0;
        playbackRevision++;queueRevision++;expectedUri="";local=true;currentLocalFile=file;currentLocalTitle=name;NativeBridge.command("stop");NativeBridge.audio.release();pendingPlayback=null;connecting=false;currentTrack=null;currentUri="";durationMs=0;now.setText(name);byline.setText("Preparando áudio local…");nowCover.setImageDrawable(new Ui.Symbol("image",Ui.MUTED));
        JSONObject localTrack=new JSONObject();MusicStore.put(localTrack,"provider","Local");MusicStore.put(localTrack,"id",file.getAbsolutePath());MusicStore.put(localTrack,"title",name);MusicStore.put(localTrack,"localFile",file.getAbsolutePath());MusicStore.put(localTrack,"playable",true);MusicStore.get(this).select(localTrack);
        savePlaybackMemory(false);
        long generation=AudioFiles.cancel();NativeBridge.onStatus("Decodificando e analisando volume do arquivo…");
        api.worker.execute(()->{try{AudioFiles.Prepared prepared=AudioFiles.prepare(this,file,generation);runOnUiThread(()->{if(destroyed||!foreground||AudioFiles.serial.get()!=generation){prepared.file.delete();return;}prepared.activate();byline.setText(prepared.info.optBoolean("binaural")?"IAMF binaural • libiamf/OAR":"Arquivo local • FFmpeg");PlaybackService.start(this,"file",prepared.file.getAbsolutePath());});}catch(Exception error){if(AudioFiles.serial.get()==generation)runOnUiThread(()->NativeBridge.onStatus("Falha ao preparar áudio: "+error.getMessage()));}});
    }
    private void loadDsp(){NativeBridge.audio.initialize(this);}
    private void audioSettings(){AudioPanel.show(this);}
    void reconnectAudio(){AudioFiles.cancel();synchronized(NativeBridge.intent){PlaybackIntent saved=NativeBridge.intent;if(saved.desired&&!saved.resumeSelection().isEmpty()){String command=saved.restoreCommand();pendingPlayback=()->NativeBridge.command(command);}}connectSpotify();}
    @Override public void onConfigurationChanged(android.content.res.Configuration newConfig){super.onConfigurationChanged(newConfig);MusicPanel.configurationChanged(this);}
    @Override protected void onNewIntent(Intent intent){
        super.onNewIntent(intent);
        String literal=intent.getStringExtra("literalQuery");if(literal!=null)catalog.search(literal);
        if(!BuildConfig.DEBUG)return;
        try{
            if(intent.getBooleanExtra("audioTestSettings",false)){
                AudioOutput audio=NativeBridge.audio;AudioConfig c=AudioConfig.load(audio.prefs(),audio.routeKey);
                c.preset(Math.max(0,Math.min(5,intent.getIntExtra("audioPreset",0))));c.spatial=intent.getBooleanExtra("audioHrtf",false)?1:0;c.profile=c.spatial==1?1:0;c.buffer=Math.max(0,Math.min(2,intent.getIntExtra("audioBuffer",0)));c.enabled=!intent.getBooleanExtra("audioBypass",false);audio.updateConfig(c,audio.routeKey);
            }
            if(intent.getBooleanExtra("audioRecover",false))NativeBridge.audio.testDeadObject();
            if(intent.hasExtra("audioCommand"))NativeBridge.command(intent.getStringExtra("audioCommand"));
            if(intent.getBooleanExtra("audioSnapshot",false))java.nio.file.Files.write(new File(getFilesDir(),"audio-snapshot.json").toPath(),NativeBridge.audio.testSnapshot().put("engineStatus",NativeBridge.status).put("currentUri",currentUri).put("positionMs",currentPosition()).toString().getBytes(StandardCharsets.UTF_8));
        }catch(Exception error){android.util.Log.e("TonalTest","Audio test hook failed",error);}
    }
    @Override protected void onStart(){
        super.onStart();foreground=true;if(jamClient!=null)jamClient.foreground(true);
        if(!local&&NativeBridge.ready&&api!=null&&api.loggedIn()&&(lastPoll==0||SystemClock.elapsedRealtime()-lastPoll>=120000))pollPlayerState();
        if(!local&&api!=null&&api.loggedIn()){
            String engine;synchronized(NativeBridge.intent){engine=NativeBridge.intent.local?"":NativeBridge.intent.track;}
            JSONObject shown=MusicStore.get(this).current;
            if(!engine.isEmpty()&&engine.equals(shown.optString("uri"))&&MusicStore.unresolved(shown))resolveTrack(engine);
            repairUnresolvedTracks();
        }
        handler.removeCallbacks(ticker);handler.post(ticker);
    }
    private boolean anyFixtureIntent(){
        if(!BuildConfig.DEBUG)return false;
        Intent i=getIntent();
        return diagnostics||i.getBooleanExtra("songPageFixture",false)||i.getBooleanExtra("openSetlists",false)
                ||i.getBooleanExtra("mixUiFixture",false)||queueFixture()||i.getBooleanExtra("openTextPlaylist",false)
                ||i.getBooleanExtra("openLyricStyle",false)||i.getBooleanExtra("audioSuite",false)
                ||i.getBooleanExtra("transitionSuite",false)||i.getBooleanExtra("transitionRealSuite",false);
    }

    private void rebuildRestoredCommand(){
        if(restoredMemory==null||!"spotify".equals(restoredMemory.mode))return;
        String json=PlaybackMemory.buildTonalifyJson(restoredMemory.currentTrack,restoredMemory.queue,
                restoredMemory.queueIndex,restoredMemory.queueOrdered,restoredMemory.contextUri,
                restoredMemory.contextTitle,restoredMemory.positionMs,restoredMemory.shuffle,
                restoredMemory.repeatMode,restoredMemory.mixRandom,restoredMemory.mixDiscovery);
        PlaybackMemory.TonalifySnapshot refreshed=PlaybackMemory.parseTonalify(json);
        if(refreshed!=null)restoredMemory.restoreCommand=refreshed.restoreCommand;
    }

    private void applyRestoredToUi(PlaybackMemory.TonalifySnapshot snap){
        restoredMemory=snap;
        restoredPending=true;
        if("local".equals(snap.mode)){
            local=true;
            currentLocalFile=new File(snap.localFile);
            currentLocalTitle=snap.currentTrack.optString("title",currentLocalFile.getName());
            currentTrack=null;
            currentUri="";
            durationMs=snap.currentTrack.optInt("durationMs");
            positionMs=Math.max(0,snap.positionMs);
            positionAt=SystemClock.elapsedRealtime();
            clockPlaying=false;
            now.setText(currentLocalTitle);
            byline.setText("Pronto para continuar • Arquivo local");
            nowCover.setImageDrawable(new Ui.Symbol("image",Ui.MUTED));
            MusicStore.get(this).select(snap.currentTrack);
            updateTransport();
            return;
        }
        local=false;
        currentLocalFile=null;
        currentLocalTitle="";
        queueContext=snap.contextUri;
        sourceContextUri=snap.contextUri;
        contextTitle=snap.contextTitle;
        queueShuffled=snap.shuffle;
        NativeBridge.repeatMode=RepeatMode.sanitize(snap.repeatMode);
        orderedQueue.clear();
        orderedCursor=0;
        contextTracks.clear();
        contextCursor=0;
        if(snap.queueOrdered){
            orderedQueue.addAll(snap.queue);
            orderedCursor=Math.max(0,Math.min(snap.queueIndex,orderedQueue.size()-1));
        }else{
            contextTracks.addAll(snap.queue);
            contextCursor=Math.max(0,Math.min(snap.queueIndex,contextTracks.size()-1));
        }
        deviceQueueKnown=!snap.queue.isEmpty();
        currentTrack=snap.currentTrack;
        currentUri=currentTrack.optString("uri");
        durationMs=currentTrack.optInt("duration_ms");
        positionMs=Math.max(0,Math.min(durationMs>0?durationMs:Integer.MAX_VALUE,snap.positionMs));
        positionAt=SystemClock.elapsedRealtime();
        clockPlaying=false;
        queueRevision++;
        MusicStore journal=MusicStore.get(this);
        journal.select(MusicStore.spotifyTrack(currentTrack));
        now.setText(currentTrack.optString("name"));
        byline.setText(CatalogScreen.artists(currentTrack));
        artwork.load(nowCover,journal.current.optString("image"));
        String label=snap.contextTitle.isEmpty()?currentTrack.optJSONObject("album")!=null?currentTrack.optJSONObject("album").optString("name"):"":snap.contextTitle;
        status.setText(label.isEmpty()?"Pronto para continuar de onde parou":"Pronto para continuar • "+label);
        synchronized(NativeBridge.intent){
            NativeBridge.intent.track=currentUri;
            NativeBridge.intent.position=positionMs;
            NativeBridge.intent.desired=false;
            NativeBridge.intent.local=false;
        }
        updateTransport();
    }

    private void restorePlaybackMemory(){
        PlaybackMemory.TonalifySnapshot snap=PlaybackMemory.loadTonalify(this);
        if(snap==null)return;
        if("local".equals(snap.mode)){
            if(!new File(snap.localFile).isFile()){
                PlaybackMemory.clearTonalify(this);
                return;
            }
            applyRestoredToUi(snap);
            return;
        }
        // A AVD de teste não tem conta: resumeFixture só existe na variante depurável.
        if((api==null||!api.loggedIn())&&!(BuildConfig.DEBUG&&getIntent().getBooleanExtra("resumeFixture",false)))return;
        applyRestoredToUi(snap);
    }

    void handleTransport(String command){
        if(command==null||command.isEmpty())return;
        if(restoredPending&&restoredMemory!=null){
            if(command.equals("toggle")||command.equals("play")){
                resumeRestoredPlayback();
                return;
            }
            if(command.equals("pause")){
                pendingPlayback=null;
                savePlaybackMemory(true);
                return;
            }
            if(command.startsWith("seek|")){
                try{
                    int target=Math.max(0,Math.min(durationMs>0?durationMs:Integer.MAX_VALUE,Integer.parseInt(command.substring(5))));
                    positionMs=target;
                    positionAt=SystemClock.elapsedRealtime();
                    restoredMemory.positionMs=target;
                    synchronized(NativeBridge.intent){NativeBridge.intent.position=target;}
                    rebuildRestoredCommand();
                    updateTransport();
                    savePlaybackMemory(false);
                }catch(NumberFormatException ignored){}
                return;
            }
            if("spotify".equals(restoredMemory.mode)){
                if(command.equals("next")){
                    if(restoredMemory.queueIndex+1<restoredMemory.queue.size()){
                        restoredMemory.queueIndex++;
                        restoredMemory.currentTrack=restoredMemory.queue.get(restoredMemory.queueIndex);
                        restoredMemory.positionMs=0;
                        NativeBridge.repeatMode=RepeatMode.afterCommand(NativeBridge.repeatMode,"next");
                        restoredMemory.repeatMode=NativeBridge.repeatMode;
                        saveRepeat();
                        rebuildRestoredCommand();
                        applyRestoredToUi(restoredMemory);
                        savePlaybackMemory(true);
                        resumeRestoredPlayback();
                    }
                    return;
                }
                if(command.equals("prev")||command.equals("previous")){
                    if(positionMs>3000||restoredMemory.queueIndex<=0){
                        restoredMemory.positionMs=0;
                    }else{
                        restoredMemory.queueIndex--;
                        restoredMemory.currentTrack=restoredMemory.queue.get(restoredMemory.queueIndex);
                        restoredMemory.positionMs=0;
                        NativeBridge.repeatMode=RepeatMode.afterCommand(NativeBridge.repeatMode,"prev");
                        restoredMemory.repeatMode=NativeBridge.repeatMode;
                        saveRepeat();
                    }
                    rebuildRestoredCommand();
                    applyRestoredToUi(restoredMemory);
                    savePlaybackMemory(true);
                    resumeRestoredPlayback();
                    return;
                }
            }
        }
        if(command.equals("toggle")){
            if(NativeBridge.ready||local)NativeBridge.command("toggle");
            else if(holdForResume())resumeRestoredPlayback();
            else notice("Escolha uma música na busca ou na biblioteca.");
            return;
        }
        NativeBridge.command(command.equals("previous")?"prev":command);
    }

    private void resumeRestoredPlayback(){
        PlaybackMemory.TonalifySnapshot snap=restoredMemory;
        if(snap==null)return;
        if("local".equals(snap.mode)){
            File file=new File(snap.localFile);
            restoredPending=false;restoredMemory=null;
            if(!file.isFile()){
                PlaybackMemory.clearTonalify(this);
                notice("O arquivo salvo anteriormente não foi encontrado.");
                return;
            }
            playLocal(file,snap.currentTrack.optString("title",file.getName()));
            return;
        }
        if(!api.loggedIn()){login();return;}
        rebuildRestoredCommand();
        String cmd=snap.restoreCommand;
        if(cmd==null||cmd.isEmpty()){
            restoredPending=false;restoredMemory=null;
            return;
        }
        // A fila e a posição continuam guardadas até o motor receber a retomada: cancelar,
        // pausar, sair da tela ou falhar a conexão não pode deixar só uma música.
        AudioFiles.cancel();
        playbackRevision++;
        expectedUri=currentUri;
        expectedUntil=SystemClock.elapsedRealtime()+15000;
        local=false;
        pendingPlayback=()->{
            restoredPending=false;restoredMemory=null;
            resuming=snap;resumingAt=SystemClock.elapsedRealtime();
            Diagnostics.write("Retomada enviada: posição "+snap.positionMs+" ms, item "+(snap.queueIndex+1)+" de "+snap.queue.size());
            NativeBridge.command(snap.restoreCommand);
            // O carregamento zera as opções do motor: o aleatório vai depois dele.
            NativeBridge.command(queueShuffled&&!snap.queueOrdered?"shuffle:on":"shuffle:off");
            lastPoll=0;
        };
        if(NativeBridge.ready){
            Runnable run=pendingPlayback;
            pendingPlayback=null;
            run.run();
        }else if(!connecting){
            connectSpotify();
        }
    }

    /** Fila, faixa e posição que a tela conhece agora, prontas para voltar ao motor. */
    private boolean holdForResume(){
        if(restoredPending&&restoredMemory!=null)return true;
        if(local||currentTrack==null||currentUri.isEmpty())return false;
        LiveQueue live=liveQueue();
        String json=PlaybackMemory.buildTonalifyJson(currentTrack,live.rows,live.index,live.ordered,live.context,contextTitle,
                audiblePosition(),queueShuffled,NativeBridge.repeatMode,live.mixRandom,live.mixDiscovery);
        // Fila desconhecida na tela (só a música atual): completa com a fila salva no aparelho.
        PlaybackMemory.TonalifySnapshot snap=PlaybackMemory.parseTonalify(live.known?json:PlaybackMemory.merge(PlaybackMemory.savedTonalify(this),json,PlaybackMemory.QUEUE_UNKNOWN));
        if(snap==null||!"spotify".equals(snap.mode))return false;
        applyRestoredToUi(snap);
        return true;
    }

    private void confirmResume(String uri){
        if(resuming!=null&&NativeBridge.playing&&uri.equals(resuming.currentTrack.optString("uri"))){
            Diagnostics.write("Retomada confirmada pelo motor em "+(SystemClock.elapsedRealtime()-resumingAt)+" ms");
            resuming=null;
        }
    }

    /** O motor aceitou o comando, mas não carregou nada (contexto recusado): tenta uma vez pela fila explícita. */
    private void retryUnconfirmedResume(long now){
        if(resuming==null||now-resumingAt<20000)return;
        PlaybackMemory.TonalifySnapshot snap=resuming;resuming=null;
        if(local||!NativeBridge.ready||NativeBridge.playing||!NativeBridge.intent.desired||!NativeBridge.engineUri.isEmpty()||snap.queueOrdered||snap.queue.size()<2)return;
        Diagnostics.write("Retomada sem resposta do motor; tentando pela fila salva");
        snap.queueOrdered=true;restoredMemory=snap;restoredPending=true;
        resumeRestoredPlayback();
    }

    /**
     * Tela reaberta com o motor vivo (tocando ou pausado): a fila vem da memória e a faixa e a
     * posição vêm do motor. Antes a tela ficava só com a música atual e gravava isso por cima da fila.
     */
    private boolean adoptRunningPlayback(){
        String uri=NativeBridge.engineUri;int position;
        synchronized(NativeBridge.intent){if(NativeBridge.intent.local)return false;position=NativeBridge.intent.position;}
        if(!NativeBridge.ready||uri.isEmpty())return false;
        JSONObject stored=MusicStore.get(this).storedTrack("Spotify|||"+uri),engine=NativeBridge.engineTrack(uri);
        JSONObject row=engineRow(List.of(),0,uri,0,stored,engine);
        PlaybackMemory.TonalifySnapshot snap=PlaybackMemory.parseTonalify(PlaybackMemory.advance(PlaybackMemory.savedTonalify(this),uri,position,PlaybackMemory.spotifyItemToMemoryTrack(row)));
        if(snap==null)return false;
        boolean desired=NativeBridge.intent.desired;
        applyRestoredToUi(snap);
        restoredPending=false;restoredMemory=null;
        synchronized(NativeBridge.intent){NativeBridge.intent.desired=desired;}
        clockPlaying=NativeBridge.playing;positionAt=SystemClock.elapsedRealtime();
        status.setText(NativeBridge.status);
        updateTransport();
        Diagnostics.write("Tela reaberta com o motor ativo: item "+(snap.queueIndex+1)+" de "+snap.queue.size());
        return true;
    }

    private record LiveQueue(ArrayList<JSONObject> rows,int index,boolean ordered,boolean known,String context,boolean mixRandom,boolean mixDiscovery){}
    private LiveQueue liveQueue(){
        ArrayList<JSONObject> queue;
        int index=0;
        boolean ordered,known=true;
        String ctx=!queueContext.isEmpty()?queueContext:sourceContextUri;
        int found=contextTracks.isEmpty()?-1:nearestRow(contextTracks,contextCursor,currentTrack);
        if(!orderedQueue.isEmpty()&&orderedCursor>=0&&orderedCursor<orderedQueue.size()&&ContextQueue.sameTrack(orderedQueue.get(orderedCursor),currentTrack)){
            queue=new ArrayList<>(orderedQueue);
            index=orderedCursor;
            ordered=true;
        }else if(found>=0){
            queue=new ArrayList<>(contextTracks);
            index=found;
            ordered=ctx.isEmpty();
        }else{
            queue=new ArrayList<>(List.of(currentTrack));
            ordered=ctx.isEmpty();
            known=false;
        }
        boolean mixDiscovery=currentTrack.optBoolean("_mixDiscoveryEnabled");
        if(!mixDiscovery)for(JSONObject row:queue)if(row.optBoolean("_mixExternal")){mixDiscovery=true;break;}
        return new LiveQueue(queue,index,ordered,known,ctx,currentTrack.optBoolean("_mixRandomEnabled"),mixDiscovery);
    }

    private void savePlaybackMemory(boolean immediate){
        if(anyFixtureIntent())return;
        if(restoredPending&&restoredMemory!=null){
            if("local".equals(restoredMemory.mode)){
                File file=new File(restoredMemory.localFile);
                if(file.isFile())PlaybackMemory.saveTonalifyLocal(this,file,restoredMemory.currentTrack.optString("title",file.getName()),durationMs,positionMs,immediate);
                return;
            }
            PlaybackMemory.saveTonalify(this,restoredMemory.currentTrack,restoredMemory.queue,
                    restoredMemory.queueIndex,restoredMemory.queueOrdered,restoredMemory.contextUri,
                    restoredMemory.contextTitle,positionMs,restoredMemory.shuffle,
                    NativeBridge.repeatMode,restoredMemory.mixRandom,restoredMemory.mixDiscovery,PlaybackMemory.QUEUE_KNOWN,immediate);
            return;
        }
        if(local){
            if(currentLocalFile!=null&&currentLocalFile.isFile()){
                int pos=(int)(NativeBridge.audio.frames.get()*1000L/Math.max(1,NativeBridge.audio.sampleRate()));
                PlaybackMemory.saveTonalifyLocal(this,currentLocalFile,currentLocalTitle,durationMs,pos,immediate);
            }
            return;
        }
        if(currentTrack==null||currentUri.isEmpty())return;
        LiveQueue live=liveQueue();
        PlaybackMemory.saveTonalify(this,currentTrack,live.rows,live.index,live.ordered,live.context,contextTitle,
                audiblePosition(),queueShuffled,NativeBridge.repeatMode,live.mixRandom,live.mixDiscovery,
                live.known?PlaybackMemory.QUEUE_KNOWN:PlaybackMemory.QUEUE_UNKNOWN,immediate);
    }

    @Override protected void onStop(){
        foreground=false;playlistLoadRevision++;if(jamClient!=null)jamClient.foreground(false);cancelMix();
        handler.removeCallbacks(ticker);
        savePlaybackMemory(true);
        // Do not start a pending selection after the user locks or leaves.
        if(pendingPlayback!=null){pendingPlayback=null;expectedUri="";NativeBridge.command("pause");}
        super.onStop();
    }
    @Override protected void onDestroy(){savePlaybackMemory(true);destroyed=true;if(jamClient!=null)jamClient.close();cancelMix();MusicStore journal=MusicStore.get(this);if(journal.metadata!=null&&journal.metadata.uses(api)){journal.metadata.close();journal.metadata=null;}musicMetadata=null;NativeBridge.listeners.remove(statusListener);NativeBridge.commandListeners.remove(commandObserver);if(NativeBridge.progressObserver==progressObserver)NativeBridge.progressObserver=null;if(NativeBridge.trackInfoObserver==trackInfoObserver)NativeBridge.trackInfoObserver=null;if(NativeBridge.queueEditObserver==queueEditObserver)NativeBridge.queueEditObserver=null;handler.removeCallbacks(ticker);catalog.close();artwork.close();api.close();engineApi.close();super.onDestroy();}
}
