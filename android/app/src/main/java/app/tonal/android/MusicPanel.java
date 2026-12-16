package app.tonal.android;

import android.app.*;
import android.content.*;
import android.graphics.*;
import android.net.Uri;
import android.os.*;
import android.view.*;
import android.widget.*;
import org.json.*;
import java.util.*;
import java.util.function.*;

/** Native personal library and lyric stage, shared by the two player processes. */
final class MusicPanel {
    private SongPager songPager;private int songPage,landscapeReturnPage;private boolean landscapeLayout;private ArtistNotes artistNotes;private LinearLayout artistContent;private String notesArtist="";
    private static java.lang.ref.WeakReference<MusicPanel> pendingBackup=new java.lang.ref.WeakReference<>(null);
    private static java.lang.ref.WeakReference<MusicPanel> visiblePanel=new java.lang.ref.WeakReference<>(null);
    private final Activity activity;private final Ui ui;private final MusicStore store;private final MusicLyrics lyrics;private final Artwork artwork;
    private final Consumer<JSONArray> play;private final Consumer<String> discover;private final SpotifyClient spotify;
    private final Handler main=new Handler(Looper.getMainLooper());private Dialog dialog;private LinearLayout body;private int tab,days=7;private String dimension="artists",playlist="",mode="Aurora",trackKey="";private JSONArray shown=new JSONArray();private TextView lyricStatus;private LinearLayout lyricRows;private ScrollView lyricScroll;private Scene scene;private LivingSceneView heroLiving,lyricLiving;private boolean follow=true,closed,autoTranslate=true;private String requestedLyrics="",requestedTranslation="";private ImageView songCover;private String songImage="";private boolean mixShaken,mixRandom,mixDiscovery;private int mixSeed=new java.security.SecureRandom().nextInt();private int metadataRevision=-1;private ImageButton songToggle;private TextView songTime;private LyricFullscreen fullscreen;private final ArrayList<ImageButton> currentHearts=new ArrayList<>();private SeekBar songSeek;private boolean seeking;private final Map<Integer,ImageButton> tabButtons=new HashMap<>();private int checkedLyricsVersion=-1;private long lastHousekeeping;private int activeLine=-1;private int lineVersion=-1;private String lastPhoto="";
    MusicPanel(Activity a,SpotifyClient api,Consumer<JSONArray> playback,Consumer<String> search){activity=a;LivingConfig.load(a);if(BuildConfig.DEBUG&&a.getIntent().getBooleanExtra("mixUiFixture",false))autoTranslate=false;spotify=api;play=playback;discover=search;ui=new Ui(a);store=MusicStore.get(a);lyrics=store.lyrics();artwork=new Artwork(a);mode=store.data.optString("background","Aurora");}
    static void show(IndieActivity a){new MusicPanel(a,null,tracks->{ArrayList<IndieCatalog.Item> queue=new ArrayList<>();for(Object v:MusicStore.values(tracks))queue.add(IndieCatalog.Item.restore((JSONObject)v));if(!queue.isEmpty())IndiePlaybackService.play(a,queue,0);},query->a.searchArtist(query)).show();}
    static void showPlaylist(MainActivity a,SpotifyClient api,String id){MusicPanel p=new MusicPanel(a,api,a::playPersonal,a::searchArtist);p.playlist=id;p.show();}
    private void createTextPlaylist(){if(spotify==null)return;if(dialog!=null)dialog.dismiss();TextPlaylistWizard.show((MainActivity)activity,spotify);}
    static void show(MainActivity a,SpotifyClient api){new MusicPanel(a,api,a::playPersonal,a::searchArtist).show();}
    static void showSong(IndieActivity a){MusicPanel p=new MusicPanel(a,null,tracks->{ArrayList<IndieCatalog.Item> q=new ArrayList<>();for(Object v:MusicStore.values(tracks))q.add(IndieCatalog.Item.restore((JSONObject)v));if(!q.isEmpty())IndiePlaybackService.play(a,q,0);},a::searchArtist);p.tab=3;p.show();}
    static void showStats(MainActivity a,SpotifyClient api){MusicPanel p=new MusicPanel(a,api,a::playPersonal,a::searchArtist);p.tab=1;p.show();}
    static void showBackup(MainActivity a,SpotifyClient api){new MusicPanel(a,api,a::playPersonal,a::searchArtist).backupMenu();}
    static void showStats(IndieActivity a){MusicPanel p=indiePanel(a);p.tab=1;p.show();}
    static void showBackup(IndieActivity a){indiePanel(a).backupMenu();}
    private static MusicPanel indiePanel(IndieActivity a){return new MusicPanel(a,null,tracks->{ArrayList<IndieCatalog.Item> q=new ArrayList<>();for(Object v:MusicStore.values(tracks))q.add(IndieCatalog.Item.restore((JSONObject)v));if(!q.isEmpty())IndiePlaybackService.play(a,q,0);},a::searchArtist);}
    static void showSong(MainActivity a,SpotifyClient api){MusicPanel p=new MusicPanel(a,api,a::playPersonal,a::searchArtist);p.tab=3;p.show();}
    static void toggleFavorite(Activity activity,SpotifyClient api){MusicStore store=MusicStore.get(activity);JSONObject track=store.current;if(track.length()==0)return;boolean on=!store.liked(track);if(api!=null&&track.optString("provider").equals("Spotify"))api.mutate(on?"PUT":"DELETE","me/library?uris="+SpotifyClient.encode(track.optString("uri")),null,r->store.favorite(track,on),e->Toast.makeText(activity,e,Toast.LENGTH_LONG).show());else store.favorite(track,on);}
    static void showStatistics(MainActivity a,SpotifyClient api,String kind,String value){MusicPanel p=new MusicPanel(a,api,a::playPersonal,a::searchArtist);String dimension=kind.equals("track")?"tracks":kind.equals("artist")?"artists":"albums";JSONObject selected=null;for(Object v:MusicStore.values(MusicStore.array(MusicInsights.report(p.store,180,dimension,3000),"rows"))){JSONObject row=(JSONObject)v;if(value.equals(row.optString("id"))||value.equals(row.optString("label"))){selected=row;break;}}if(selected==null){selected=p.store.summary(kind,value);MusicStore.put(selected,"label","Suas escutas neste aparelho");}p.statisticsDetails(selected);}
    static void trackMenu(MainActivity a,SpotifyClient api,JSONObject track){MusicPanel panel=new MusicPanel(a,api,a::playPersonal,a::searchArtist);JSONObject saved=MusicStore.spotifyTrack(track);new AlertDialog.Builder(a).setTitle(track.optString("name")).setItems(new String[]{"Favoritar / desfavoritar","Adicionar a playlist","Estatísticas e letras da música atual"},(d,n)->{if(n==0)panel.favorite(saved);else if(n==1)panel.addTo(saved);else panel.show();}).show();}
    private void show(){visiblePanel=new java.lang.ref.WeakReference<>(this);dialog=new Dialog(activity,android.R.style.Theme_Material_NoActionBar);LinearLayout root=ui.column();root.setBackgroundColor(Ui.BG);ui.pad(root,16,10);Ui.insets(root);if(activity instanceof MainActivity){MainActivity host=(MainActivity)activity;LinearLayout header=(LinearLayout)host.toolbar(()->dialog.dismiss(),()->{tab=0;render();},()->{tab=1;render();},this::backupMenu);header.addView(ui.icon("home","Ir para o início",()->{dialog.dismiss();host.showHome();}),new LinearLayout.LayoutParams(ui.dp(44),ui.dp(44)));root.addView(header);}
        else {LinearLayout brand=ui.row();ImageView logo=new ImageView(activity);logo.setImageDrawable(new Ui.Symbol("logo",Ui.BLUE));brand.addView(logo,new LinearLayout.LayoutParams(ui.dp(30),ui.dp(30)));ui.weight(brand,ui.title(activity.getResources().getDisplayMetrics().widthPixels/activity.getResources().getDisplayMetrics().density<430?"":"  IndieTonal",20));brand.addView(ui.icon("search","Buscar músicas",()->{dialog.dismiss();discover.accept("");}));brand.addView(ui.icon("heart","Favoritas",()->{tab=0;render();}));brand.addView(ui.icon("chart","Estatísticas",()->{tab=1;render();}));brand.addView(ui.icon("save","Backup e restauração",this::backupMenu));brand.addView(ui.icon("audio","Áudio",()->AudioPanel.show((IndieActivity)activity)));brand.addView(ui.icon("account","Conexões",()->{dialog.dismiss();((IndieActivity)activity).openConnections();}));root.addView(brand);}
        // Android Back dismisses only this presentation, exposing the untouched catalog route.
        ui.space(root,8);body=ui.column();root.addView(body,new LinearLayout.LayoutParams(-1,0,1));if (Ui.VIRADA || Ui.CHRISTMAS) {
            FrameLayout stage = new FrameLayout(activity);
            stage.addView(root,new FrameLayout.LayoutParams(-1,-1));
            stage.addView(new ViradaView(activity,()->tab==3 && !closed,this::isPlaying,Ui.CHRISTMAS,null),new FrameLayout.LayoutParams(-1,-1));
            dialog.setContentView(stage);
        } else dialog.setContentView(root);
        dialog.setOnDismissListener(d->{closed=true;LivingConfig.unlisten(configChanged);++libraryRequest;if(artistNotes!=null)artistNotes.close();if(fullscreen!=null)fullscreen.dismiss();main.removeCallbacksAndMessages(null);NativeBridge.audio.visualizerActive=false;lyrics.cancel();artwork.close();store.checkpoint();store.flush();if(activity instanceof MainActivity)((MainActivity)activity).songPageClosed();});dialog.show();dialog.getWindow().setLayout(-1,-1);dialog.getWindow().setStatusBarColor(Ui.BG);dialog.getWindow().setNavigationBarColor(Ui.BG);LivingConfig.listen(configChanged);render();main.post(tick);if(spotify!=null&&spotify.loggedIn()&&store.current.optString("provider").equals("Spotify")){JSONObject track=store.current;spotify.get("me/library/contains?uris="+SpotifyClient.encode(track.optString("uri")),r->{JSONArray items=r.optJSONArray("items");if(items!=null&&items.length()>0){store.favorite(track,items.optBoolean(0));if(!closed)render();}},e->{});}}
    private void notify(String text){Toast.makeText(activity,text,Toast.LENGTH_LONG).show();}
    private boolean landscape(){return activity.getResources().getConfiguration().orientation==android.content.res.Configuration.ORIENTATION_LANDSCAPE;}
    /** Letra ou tradução vinda de arquivo (diálogo de fontes). Devolve a mensagem para a pessoa. */
    static String importFromFile(Activity activity,String text,boolean translation){MusicPanel panel=visiblePanel.get();if(panel==null||panel.closed||panel.activity!=activity)return "Abra a página da música para importar a letra dela.";if(translation){if(!panel.lyrics.importTranslation(text))return "Carregue a letra antes de importar a tradução.";if(!LyricView.wantsTranslation(LyricView.mode(activity,panel.store)))LyricSettings.setViewMode(activity,LyricSettings.BILINGUAL);panel.updateLyrics();return panel.store.translationInfo.optBoolean("unaligned")?"A tradução tem outro número de linhas: ficou como texto corrido.":"Tradução importada.";}panel.lyrics.importLyrics(text);panel.updateLyrics();return "Letra importada.";}
    static void configurationChanged(Activity activity){MusicPanel panel=visiblePanel.get();if(panel!=null&&!panel.closed&&panel.activity==activity&&panel.dialog!=null&&panel.dialog.isShowing())panel.main.post(panel::render);}
    private ScrollView scroll(LinearLayout col){ScrollView s=new ScrollView(activity);s.setFillViewport(false);s.addView(col);return s;}
    private void render(){if(body==null)return;++libraryRequest;songPager=null;artistContent=null;heroLiving=null;lyricLiving=null;currentHearts.clear();songToggle=null;songSeek=null;songTime=null;songRepeat=null;shownRepeat=-1;for(Map.Entry<Integer,ImageButton> e:tabButtons.entrySet())ui.rounded(e.getValue(),e.getKey()==tab?Ui.BLUE:Ui.CARD,22);body.removeAllViews();songCover=null;scene=null;lyricStatus=null;lyricRows=null;NativeBridge.audio.visualizerActive=lyricOnScreen()&&(mode.equals("Ondas")||mode.equals("Espectro"));trackKey=MusicStore.key(store.current);
        TextView title=ui.title(store.current.optString("title","Escolha uma música no player"),18);title.setMaxLines(2);if(tab==0||tab==2){body.addView(title);body.addView(ui.text(store.current.optString("artist"),13,Ui.MUTED));}
        LinearLayout actions=ui.row();actions.addView(favoriteControl());ui.weight(actions,ui.action("+ Playlist",()->addTo(store.current)));if(tab==0||tab==2)body.addView(actions);
        if(tab==0)library();else if(tab==1)statistics();else {stage();ensureLyrics();}
    }
    private ImageButton favoriteControl(){ImageButton b=ui.favorite(store.liked(store.current),()->favorite(store.current));currentHearts.add(b);return b;}
    private void refreshHearts(){boolean liked=store.liked(store.current);String label=liked?"Remover das favoritas":"Favoritar música";for(ImageButton b:currentHearts)if(!label.contentEquals(b.getContentDescription())){b.setContentDescription(label);b.setImageDrawable(new Ui.Symbol(liked?"heart_filled":"heart",liked?Ui.BLUE:Ui.TEXT));}}
    private void favorite(JSONObject track){if(track.length()==0)return;boolean on=!store.liked(track);if(spotify!=null&&track.optString("provider").equals("Spotify")){spotify.mutate(on?"PUT":"DELETE","me/library?uris="+SpotifyClient.encode(track.optString("uri")),null,r->{store.favorite(track,on);notify(on?"Adicionada às Músicas Curtidas":"Removida das Músicas Curtidas");render();},e->notify(e+". Se faltar permissão, entre novamente na conta Spotify."));}else{store.favorite(track,on);render();}}
    private void input(String title,String initial,Consumer<String> action){EditText field=new EditText(activity);field.setText(initial);field.setTextColor(Ui.TEXT);field.setSingleLine();new AlertDialog.Builder(activity).setTitle(title).setView(field).setNegativeButton("Cancelar",null).setPositiveButton("Salvar",(d,w)->action.accept(field.getText().toString().trim())).show();}
    private void addTo(JSONObject track){ArrayList<String> names=new ArrayList<>(),ids=new ArrayList<>();for(Object v:MusicStore.values(MusicStore.array(store.data,"playlists"))){JSONObject p=(JSONObject)v;names.add(p.optString("name"));ids.add(p.optString("id"));}names.add("Criar playlist pessoal…");if(spotify!=null){names.add("Criar playlist privada na conta Spotify…");names.add("Criar com Text to Tonalify…");}new AlertDialog.Builder(activity).setTitle("Adicionar a playlist").setItems(names.toArray(new String[0]),(d,n)->{if(n<ids.size()){store.add(ids.get(n),track);notify("Música adicionada");render();}else if(spotify!=null&&n==names.size()-1)createTextPlaylist();else if(n==ids.size())input("Nome da playlist pessoal","",name->{String id=store.createPlaylist(name);if(!id.isEmpty()&&track.length()>0)store.add(id,track);render();});else input("Nome da playlist Spotify","",name->{if(name.isEmpty())return;JSONObject value=new JSONObject();MusicStore.put(value,"name",name);MusicStore.put(value,"public",false);spotify.mutate("POST","me/playlists",value,r->{String id=r.optString("id");if(track.optString("uri").startsWith("spotify:track:")&&!id.isEmpty()){JSONObject b=new JSONObject();MusicStore.put(b,"uris",new JSONArray().put(track.optString("uri")));spotify.mutate("POST","playlists/"+id+"/items",b,ok->notify("Playlist criada no Spotify e faixa adicionada"),this::notify);}else notify("Playlist criada no Spotify");},this::notify);});}).show();}
    private boolean allLibrary;
    private String librarySearch="",libraryAfter="";
    private final ArrayDeque<String> libraryPrevious=new ArrayDeque<>();
    private volatile int libraryRequest;
    private int libraryPlayRequest;
    private void selectLibrary(String id,boolean all){
        playlist=id;allLibrary=all;
        libraryAfter="";libraryPrevious.clear();libraryPlayRequest++;
        render();
    }
    private void library(){
        LinearLayout list=ui.column();
        LinearLayout controls=ui.row();
        ui.weight(controls,ui.action("♥ Favoritas",()->selectLibrary("",false)));
        ui.weight(controls,ui.action("Todas as músicas",()->selectLibrary("",true)));
        ui.weight(controls,ui.action("Playlists",()->{
            ArrayList<String> names=new ArrayList<>(),ids=new ArrayList<>();
            for(Object value:MusicStore.values(MusicStore.array(store.data,"playlists"))){
                JSONObject row=(JSONObject)value;
                names.add(row.optString("name"));ids.add(row.optString("id"));
            }
            new AlertDialog.Builder(activity).setTitle("Suas playlists pessoais")
                    .setItems(names.toArray(new String[0]),(dialog,index)->selectLibrary(ids.get(index),false))
                    .setPositiveButton("Criar",(dialog,which)->input("Nome da playlist","",name->{store.createPlaylist(name);render();})).show();
        }));
        list.addView(controls);
        if(spotify!=null&&!allLibrary){
            list.addView(ui.action("Criar com Text to Tonalify…",this::createTextPlaylist));
            list.addView(ui.action("Criar com setlist.fm…",()->{dialog.dismiss();SetlistWizard.show((MainActivity)activity,spotify);}));
        }
        if(allLibrary){
            LinearLayout search=ui.row();
            ui.weight(search,ui.action(librarySearch.isEmpty()?"Buscar no título ou artista":librarySearch,
                    ()->input("Buscar no título ou artista",librarySearch,q->{librarySearch=q.substring(0,Math.min(q.length(),200));selectLibrary("",true);})));
            if(!librarySearch.isEmpty())search.addView(ui.action("Limpar",()->{librarySearch="";selectLibrary("",true);}));
            list.addView(search);
        }else if(!playlist.isEmpty()){
            JSONObject selected=store.playlist(playlist);
            list.addView(ui.title(selected.optString("name"),20));
            list.addView(ui.text(selected.optString("description"),14,Ui.MUTED));
            if(!selected.optString("cover").isEmpty()){
                ImageView cover=new ImageView(activity);
                cover.setScaleType(ImageView.ScaleType.FIT_CENTER);
                list.addView(cover,new LinearLayout.LayoutParams(-1,ui.dp(150)));
                artwork.load(cover,selected.optString("cover"));
            }
            if(spotify!=null)list.addView(ui.action("Enviar / concluir no Spotify…",()->{
                dialog.dismiss();TextPlaylistWizard.resume((MainActivity)activity,spotify,playlist);
            }));
            list.addView(ui.action("Renomear playlist",()->input("Novo nome",selected.optString("name"),name->{
                store.renamePlaylist(playlist,name);render();
            })));
            list.addView(ui.action("Excluir playlist",()->new AlertDialog.Builder(activity).setTitle("Excluir esta playlist pessoal?")
                    .setNegativeButton("Cancelar",null).setPositiveButton("Excluir",(dialog,which)->{
                        store.delete(playlist);selectLibrary("",false);
                    }).show()));
            if(activity instanceof MainActivity)list.addView(ui.action("Adicionar esta playlist à fila",()->{
                int serial=++libraryPlayRequest;
                // 0.20.0: the whole playlist is read; MainActivity fits it to the queue ceiling and says how many entered.
                store.requestLibraryQueue(playlist,0,false,0,20000,rows->{
                    if(!closed&&tab==0&&serial==libraryPlayRequest)((MainActivity)activity).insertPersonalInQueue(rows);
                });
            }));
            // 0.20.0: customizable card; the link exists only when the playlist already has a Spotify copy.
            list.addView(ui.action("Compartilhar cartão…",()->{
                String cloud=selected.optString("spotifyId");
                store.requestLibraryQueue(playlist,0,false,0,20000,rows->{
                    if(closed)return;int n=rows.length();
                    SongShare.showCollection(activity,"playlist",selected.optString("name"),"Playlist pessoal · "+(n==1?"1 música":n+" músicas"),selected.optString("cover"),
                            cloud.matches("[A-Za-z0-9]{22}")?"https://open.spotify.com/playlist/"+cloud:"");
                });
            }));
            if(activity instanceof MainActivity)list.addView(ui.action("Exportar TXT ou CSV…",()->PlaylistExportDialog.show((MainActivity)activity,spotify,"personal:"+playlist)));
        }
        if(!allLibrary){
            LinearLayout mix=ui.row();
            String[] icons={"shake","random","discover"};
            String[] labels={"Shake: sortear ordem; segure para restaurar","Reprodução aleatória","Descoberta 2+1"};
            boolean[] active={mixShaken,mixRandom,mixDiscovery};
            for(int i=0;i<3;i++){
                final int mode=i;
                ImageButton button=ui.icon(icons[i],labels[i],()->{
                    if(mode==0){mixShaken=true;mixSeed=new Random().nextInt();selectLibrary(playlist,false);}
                    else{if(mode==1)mixRandom=!mixRandom;else mixDiscovery=!mixDiscovery;render();}
                });
                if(i==0)button.setOnLongClickListener(v->{mixShaken=false;selectLibrary(playlist,false);return true;});
                if(i==2&&spotify==null)button.setVisibility(View.GONE);
                button.setImageDrawable(new Ui.Symbol(icons[i],active[i]?Ui.BLUE:Ui.TEXT));
                mix.addView(button,new LinearLayout.LayoutParams(ui.dp(52),ui.dp(48)));
            }
            list.addView(mix);
            if(mixShaken||mixRandom||mixDiscovery)list.addView(ui.text("Ordem temporária • use Reproduzir para aplicar. Descoberta usa faixas Spotify e histórico deste aparelho.",12,Ui.MUTED));
        }
        LinearLayout tracks=ui.column();
        TextView loading=ui.text("Carregando músicas…",14,Ui.MUTED);
        tracks.addView(loading);list.addView(tracks);
        body.addView(scroll(list),new LinearLayout.LayoutParams(-1,0,1));
        int serial=++libraryRequest;
        store.requestLibraryPage(playlist,!allLibrary&&playlist.isEmpty(),librarySearch,libraryAfter,mixShaken,mixSeed,()->serial==libraryRequest,page->{
            if(closed||tab!=0||serial!=libraryRequest)return;
            tracks.removeAllViews();
            if(allLibrary&&page.count>=0)tracks.addView(ui.text(page.count+" músicas únicas",14,Ui.MUTED));
            if(page.rows.length()==0&& !libraryAfter.isEmpty() && !libraryPrevious.isEmpty()){
                libraryAfter=libraryPrevious.removeLast();render();return;
            }
            trackList(tracks,page.rows,!playlist.isEmpty());
            LinearLayout pages=ui.row();
            if(!libraryPrevious.isEmpty())ui.weight(pages,ui.action("Página anterior",()->{
                libraryAfter=libraryPrevious.removeLast();render();
            }));
            if(!page.next.isEmpty())ui.weight(pages,ui.action("Próxima página",()->{
                libraryPrevious.addLast(libraryAfter);libraryAfter=page.next;render();
            }));
            if(pages.getChildCount()>0)tracks.addView(pages);
        });
    }
    private void trackList(LinearLayout list,JSONArray tracks,boolean removable){
        if(tracks.length()==0)list.addView(ui.text(allLibrary?"Nenhuma música encontrada.":"Nenhuma faixa ainda. Marque ♥ ou adicione uma música à playlist.",15,Ui.MUTED));
        for(int index=0;index<tracks.length();index++){
            JSONObject track=tracks.optJSONObject(index);
            if(track==null)continue;
            LinearLayout row=ui.row(),labels=ui.column();
            ui.pad(row,4,10);
            labels.addView(ui.title(track.optString("title"),15));
            labels.addView(ui.text(track.optString("artist")+" • "+track.optString("provider"),12,Ui.MUTED));
            ui.weight(row,labels);
            row.addView(ui.icon("play","Reproduzir "+track.optString("title"),()->{
                int serial=++libraryPlayRequest;
                if(allLibrary){playLibraryQueue(new JSONArray().put(track));return;}
                store.requestLibraryQueue(playlist,track.optInt("libraryPosition"),mixShaken,mixSeed,500,queue->{
                    if(!closed&&tab==0&&serial==libraryPlayRequest)playLibraryQueue(queue);
                });
            }));
            row.addView(ui.icon("more","Opções da música",()->new AlertDialog.Builder(activity).setItems(
                    removable?new String[]{"Favoritar / desfavoritar","Adicionar a playlist","Remover desta playlist"}
                            :new String[]{"Favoritar / desfavoritar","Adicionar a playlist"},
                    (dialog,which)->{
                        if(which==0)favorite(track);
                        else if(which==1)addTo(track);
                        else{store.remove(playlist,track.optInt("sourcePosition",-1));render();}
                    }).show()));
            list.addView(row);
        }
    }
    private void playLibraryQueue(JSONArray queue){
        if(queue.length()==0)return;
        if(activity instanceof MainActivity)((MainActivity)activity).playPersonalMix(queue,!allLibrary&&mixRandom,!allLibrary&&mixDiscovery);
        else{
            if(!allLibrary&&mixRandom){
                JSONArray shuffled=new JSONArray().put(queue.opt(0));
                for(int index:ListeningMixNative.order(queue.length()-1,new Random().nextInt()))shuffled.put(queue.opt(index+1));
                queue=shuffled;
            }
            play.accept(queue);
        }
        dialog.dismiss();
    }
    private Spinner selector(String[] labels,int index,IntConsumer change){Spinner s=new Spinner(activity);s.setAdapter(new ArrayAdapter<>(activity,android.R.layout.simple_spinner_dropdown_item,labels));s.setSelection(index);s.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){boolean initial=true;public void onItemSelected(AdapterView<?> p,View v,int n,long id){if(initial){initial=false;return;}change.accept(n);}public void onNothingSelected(AdapterView<?> p){}});return s;}
    private static String ptMinutes(long ms){
        double m=ms/60000.;
        if(m>=60.){long total=Math.round(m);return (total/60)+" h "+(total%60)+" min";}
        return String.format(new Locale("pt","BR"),"%.1f min",m);
    }
    private void statistics(){if(store.metadata==null)store.metadata=new MusicMetadata(store,spotify);store.metadata.recent();
        LinearLayout content=ui.column();content.addView(ui.title("Seu ritmo",28));content.addView(ui.text("Histórico local neste aparelho • "+(days==0?"desde o começo":"últimos "+days+" dias"),14,Ui.MUTED));ui.space(content,14);
        int[] spans={7,30,90,180,365,0};String[] dims={"artists","tracks","albums","genres","days"};LinearLayout filters=ui.row();ui.weight(filters,selector(new String[]{"7 dias","30 dias","90 dias","180 dias","1 ano","Desde o começo"},days==7?0:days==30?1:days==90?2:days==180?3:days==365?4:5,n->{days=spans[n];render();}));ui.weight(filters,selector(new String[]{"Artistas","Músicas","Álbuns","Estilos","Por dia"},Arrays.asList(dims).indexOf(dimension),n->{dimension=dims[n];render();}));content.addView(filters);
        store.requestStatistics(days,dimension,()->{if(!closed&&tab==1)render();});JSONObject report=store.statisticsReport;if(report.optBoolean("historyError"))content.addView(ui.text("Não foi possível consultar todo o histórico. Os dados exibidos podem estar incompletos.",14,Ui.MUTED));
        LinearLayout summary=card(Ui.CARD);
        summary.addView(ui.title(store.statisticsBusy()&&report.length()==0?"Consultando histórico…":ptMinutes(report.optLong("ms")),30));
        summary.addView(ui.text(report.optInt("plays")+" escutas • "+report.optInt("coverage")+" músicas • "+report.optInt("artistCount")+" artistas • "+report.optInt("albumCount")+" álbuns",14,Ui.MUTED));
        summary.addView(ui.text("Letras analisadas: "+report.optInt("lyricCoverage")+"/"+report.optInt("coverage")+" faixas",12,Ui.ACCENT_SOFT));
        addCard(content,summary);
        LinearLayout ranking=card(Ui.CARD);ranking.addView(ui.title("Seus mais ouvidos",21));ranking.addView(ui.text("Barras em escala real (rótulo fora do preenchimento). Toque para detalhar.",12,Ui.MUTED));JSONArray rows=MusicStore.array(report,"rows"),top=new JSONArray();for(int n=0;n<Math.min(rows.length(),20);n++)top.put(rows.opt(n));if(top.length()==0){ranking.addView(ui.title("Seu histórico começa aqui",18));ranking.addView(ui.text("Ouça algumas músicas. Pausas e carregamentos não contam como tempo ouvido.",14,Ui.MUTED));}else ranking.addView(new Chart(top),new LinearLayout.LayoutParams(-1,ui.dp(top.length()*54)));addCard(content,ranking);
        LinearLayout mood=card(Ui.CARD);
        mood.addView(ui.text("TERMÔMETRO DO REPERTÓRIO",11,Ui.ACCENT_SOFT));
        mood.addView(ui.title(report.optInt("coverage")<5?"Ainda aprendendo seu repertório":report.optString("vibe"),21));
        mood.addView(ui.text("Energia e dinâmica sonora: indisponível para streaming sem análise PCM autorizada (somente arquivos locais).",12,Ui.MUTED));
        mood.addView(ui.text("Temas das letras (índice de evidência local): "+report.optString("explanation"),13,Ui.TEXT));
        ui.clickable(mood,this::climateDetails);mood.setContentDescription("Termômetro do repertório: ver análise integral e metodologia");addCard(content,mood);
        LinearLayout suggestions=card(Ui.CARD);suggestions.addView(ui.title("Explore mais",21));
        JSONArray cards=MusicStore.array(report,"recommendationCards");
        if(cards.length()==0)suggestions.addView(ui.text("Ouça mais músicas com estilos identificados para receber sugestões editoriais.",12,Ui.MUTED));
        else{
            suggestions.addView(ui.text("Sugestões editoriais por afinidade de estilos (não é lista oficial do Spotify)",12,Ui.MUTED));
            for(Object o:MusicStore.values(cards)){JSONObject c=(JSONObject)o;String artistName=c.optString("artist"),reason=c.optString("reason");
                LinearLayout tile=card(Ui.TINT);ui.pad(tile,14,10);tile.addView(ui.title(artistName,16));tile.addView(ui.text(reason+" • Editorial Tonal",12,Ui.MUTED));
                ui.clickable(tile,()->{discover.accept(artistName);dialog.dismiss();});addCard(suggestions,tile);
            }
        }
        addCard(content,suggestions);
        CheckBox history=new CheckBox(activity);history.setText("Registrar escutas neste aparelho");history.setTextColor(Ui.TEXT);history.setChecked(store.data.optBoolean("history",true));history.setOnCheckedChangeListener((v,on)->{store.checkpoint();MusicStore.put(store.data,"history",on);store.save();});content.addView(history);content.addView(ui.action("Gerenciar histórico",()->new AlertDialog.Builder(activity).setTitle("Apagar histórico deste player?").setNegativeButton("Cancelar",null).setPositiveButton("Apagar",(d,w)->{store.clearHistory();render();}).show()));TextView footprint=ui.text("Biblioteca no aparelho: "+size(store.databaseBytes())+(store.data.optLong("lastBackupBytes")>0?" • Último backup exportado: "+size(store.data.optLong("lastBackupBytes")):" • Nenhum backup exportado neste aparelho"),11,Ui.MUTED);content.addView(footprint);body.addView(scroll(content),new LinearLayout.LayoutParams(-1,0,1));
    }
    static String size(long bytes){return bytes>=1048576?String.format(Locale.ROOT,"%.2f MiB",bytes/1048576.):String.format(Locale.ROOT,"%.1f KiB",bytes/1024.);}
    private final class Chart extends View {final JSONArray rows;final Paint paint=new Paint(3);float max=1;Chart(JSONArray rows){super(activity);this.rows=rows;setContentDescription("Gráfico interativo de escutas em minutos");for(Object o:MusicStore.values(rows))max=Math.max(max,((JSONObject)o).optLong("ms"));}
        protected void onDraw(Canvas c){
            int rowH=ui.dp(54),padX=ui.dp(4),barH=ui.dp(10),rad=ui.dp(5);float w=getWidth();
            for(int i=0;i<rows.length();i++){
                JSONObject r=rows.optJSONObject(i);float y=i*rowH;
                String val=r.has("share")?String.format(new Locale("pt","BR"),"%.0f%% · %s",r.optDouble("share"),ptMinutes(r.optLong("ms"))):ptMinutes(r.optLong("ms"));
                paint.setTextSize(ui.dp(13));paint.setColor(Ui.MUTED);float valW=paint.measureText(val);
                c.drawText(val,w-padX-valW,y+ui.dp(20),paint);
                paint.setColor(Ui.TEXT);String label=r.optString("label");float maxLabelW=Math.max(ui.dp(40),w-padX*2-valW-ui.dp(10));
                while(paint.measureText(label)>maxLabelW&&label.length()>2)label=label.substring(0,label.length()-2)+"…";
                c.drawText(label,padX,y+ui.dp(20),paint);
                float barY=y+ui.dp(29),trackW=Math.max(1f,w-padX*2);
                paint.setColor(0x33ffffff);c.drawRoundRect(padX,barY,padX+trackW,barY+barH,rad,rad,paint);
                paint.setColor(Ui.BLUE);float fillW=Math.max(barH,trackW*r.optLong("ms")/max);
                c.drawRoundRect(padX,barY,Math.min(padX+trackW,padX+fillW),barY+barH,rad,rad,paint);
            }
        }
        public boolean onTouchEvent(android.view.MotionEvent e){if(e.getAction()==android.view.MotionEvent.ACTION_UP){int n=(int)(e.getY()/ui.dp(54));if(n>=0&&n<rows.length()){performClick();statisticsDetails(rows.optJSONObject(n));}return true;}return true;}public boolean performClick(){super.performClick();return true;}}
    private LinearLayout card(int color){LinearLayout card=ui.column();ui.pad(card,18,16);ui.rounded(card,color,18);return card;}
    private void addCard(LinearLayout parent,View child){LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(-1,-2);p.bottomMargin=ui.dp(16);parent.addView(child,p);}
    private boolean lyricVisible(){return tab==2||tab==3;}
    private boolean lyricOnScreen(){return tab==2||(tab==3&&songPage==1);}
    private void ensureLyrics(){
        String key=MusicStore.key(store.current);if(store.current.length()==0)return;
        if(!key.equals(requestedLyrics)){requestedLyrics=key;requestedTranslation="";if(store.lines.length()==0&&!store.busy)lyrics.fetch();}
        if(autoTranslate&&LyricView.wantsTranslation(LyricView.mode(activity,store))&&!store.busy&&store.lines.length()>0&&checkedLyricsVersion!=store.lyricVersion){checkedLyricsVersion=store.lyricVersion;StringBuilder signature=new StringBuilder(key);for(Object o:MusicStore.values(store.lines)){JSONObject line=(JSONObject)o;signature.append('|').append(line.optInt("time",-1)).append(':').append(line.optString("text"));}String token=signature.toString();if(!token.equals(requestedTranslation)){requestedTranslation=token;lyrics.translate("auto");}}
    }
    private ImageButton songRepeat;
    /** Repeat icon: accent when active, "1" badge for the current track. */
    private int shownRepeat=-1;
    private void refreshRepeat(){if(songRepeat==null)return;int mode=NativeBridge.repeatMode;shownRepeat=mode;songRepeat.setImageDrawable(new Ui.Symbol(RepeatMode.icon(mode),mode==RepeatMode.OFF?Ui.TEXT:Ui.BLUE));songRepeat.setContentDescription(RepeatMode.description(mode));songRepeat.setTooltipText(RepeatMode.description(mode));}
    private int position(){return spotify==null?(int)IndiePlaybackService.position:activity instanceof MainActivity?((MainActivity)activity).audiblePosition():NativeBridge.intent.position;}
    private void transport(String command){if(spotify==null)IndiePlaybackService.start(activity,command);else if(activity instanceof MainActivity)((MainActivity)activity).handleTransport(command.equals("previous")?"prev":command);else NativeBridge.command(command.equals("previous")?"prev":command);}
    private void songHero(LinearLayout content){
        LivingSceneView living=new LivingSceneView(activity);heroLiving=living;living.configure(AppTheme.chosen(activity),"",isPlaying());
        FrameLayout wrapper=new FrameLayout(activity){
            @Override public boolean dispatchTouchEvent(MotionEvent ev){living.observeTouch(ev);return super.dispatchTouchEvent(ev);}
        };
        ui.rounded(wrapper,Ui.CARD,18);
        wrapper.addView(living,new FrameLayout.LayoutParams(-1,-1));
        LinearLayout hero=ui.column();ui.pad(hero,18,16);boolean wide=landscape();if(wide)ui.pad(hero,10,8);ImageView cover=new ImageView(activity);songCover=cover;songImage=store.current.optString("image");cover.setScaleType(ImageView.ScaleType.FIT_CENTER);int maxH=Math.round(activity.getResources().getDisplayMetrics().heightPixels*.42f);int side=wide?ui.dp(48):Math.round(Math.min(Math.min(ui.dp(380),maxH),activity.getResources().getDisplayMetrics().widthPixels-ui.dp(76))*LivingConfig.current.coverScale);shownCoverScale=LivingConfig.current.coverScale;
        LinearLayout heading=ui.row();LinearLayout labels=ui.column();TextView songTitle=ui.title(store.current.optString("title","Escolha sua música"),wide?18:23);songTitle.setMaxLines(2);songTitle.setEllipsize(android.text.TextUtils.TruncateAt.END);labels.addView(songTitle);TextView artist=ui.text(store.current.optString("artist"),wide?14:16,Ui.ACCENT_SOFT);artist.setTag("song-artist-link");String artistId=store.current.optString("artistId");artist.setTextColor(spotify!=null&&artistId.matches("[A-Za-z0-9]{22}")?Ui.ACCENT_SOFT:Ui.MUTED);if(spotify!=null&&artistId.matches("[A-Za-z0-9]{22}")){artist.setContentDescription("Abrir artista: "+store.current.optString("artist"));ui.clickable(artist,()->{MainActivity host=activity instanceof MainActivity?(MainActivity)activity:null;if(host!=null){dialog.dismiss();host.openArtist(artistId);}});}labels.addView(artist);ui.weight(heading,labels);heading.addView(favoriteControl());if(spotify!=null)heading.addView(ui.icon("share","Compartilhar música",()->SongShare.show(activity,store.current)));TextView album=ui.text(store.current.optString("album"),13,Ui.ACCENT_SOFT);album.setTag("song-album-link");String albumId=store.current.optString("albumId");album.setTextColor(spotify!=null&&albumId.matches("[A-Za-z0-9]{22}")?Ui.ACCENT_SOFT:Ui.MUTED);if(spotify!=null&&albumId.matches("[A-Za-z0-9]{22}")){album.setContentDescription("Abrir álbum: "+store.current.optString("album"));ui.clickable(album,()->{MainActivity host=activity instanceof MainActivity?(MainActivity)activity:null;if(host!=null){dialog.dismiss();host.openAlbum(albumId);}});}
        if(wide){LinearLayout top=ui.row();top.setGravity(Gravity.TOP);top.addView(cover,new LinearLayout.LayoutParams(side,side));LinearLayout metadata=ui.column();ui.pad(metadata,10,0);metadata.addView(heading);metadata.addView(album);top.addView(metadata,new LinearLayout.LayoutParams(0,-2,1));hero.addView(top);}else{LinearLayout.LayoutParams coverParams=tab==3?new LinearLayout.LayoutParams(-1,0,1):new LinearLayout.LayoutParams(-1,side);if(Ui.CHRISTMAS){int overhang=ui.dp(14);ChristmasStage stage=new ChristmasStage(activity,cover,this::isPlaying,overhang);stage.living=living;ChristmasStage.mount(hero,stage,coverParams,overhang);}else hero.addView(cover,coverParams);ui.space(hero,16);hero.addView(heading);hero.addView(album);}artwork.load(cover,store.current.optString("image"));
        SeekBar seek=new SeekBar(activity);songSeek=seek;ui.seek(seek,this::isPlaying);int duration=store.current.optInt("durationMs");seek.setMax(Math.max(1,duration));seek.setProgress(spotify==null?(int)IndiePlaybackService.position:position());seek.setEnabled(spotify!=null&&duration>0);seek.setContentDescription("Posição da música");seek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener(){public void onProgressChanged(SeekBar v,int p,boolean user){if(user&&songTime!=null)songTime.setText(String.format(Locale.ROOT,"%d:%02d / %d:%02d",p/60000,p/1000%60,duration/60000,duration/1000%60));}public void onStartTrackingTouch(SeekBar v){seeking=true;}public void onStopTrackingTouch(SeekBar v){seeking=false;if(spotify==null)IndiePlaybackService.start(activity,"seek|"+v.getProgress());else if(activity instanceof MainActivity)((MainActivity)activity).handleTransport("seek|"+v.getProgress());else NativeBridge.command("seek|"+v.getProgress());}});hero.addView(seek);songTime=ui.text("",12,Ui.MUTED);hero.addView(songTime);
        // All transport controls by the seek bar: Aleatório, previous, play, next and
        // Repetir in one row; Shake, Descoberta 2+1 and Fila below (preview, then Apply).
        LinearLayout controls=ui.row();controls.setGravity(Gravity.CENTER);MainActivity host=activity instanceof MainActivity?(MainActivity)activity:null;
        ImageButton random=host==null?null:ui.icon("random","Reprodução aleatória da fila",()->new MixQueueDialog(host,spotify,store).show(1));
        ImageButton previous=ui.icon("prev","Anterior",()->transport("prev"));songToggle=ui.icon(isPlaying()?"pause":"play",isPlaying()?"Pausar":"Reproduzir",()->transport("toggle"));ImageButton next=ui.icon("next","Próxima",()->transport("next"));ui.rounded(songToggle,Ui.HALLOWEEN?0xff1b101d:Ui.BLUE,32);if(ui.seasonal())ui.halloweenTransport(songToggle);
        songRepeat=host==null||spotify==null?null:ui.icon(RepeatMode.icon(NativeBridge.repeatMode),RepeatMode.description(NativeBridge.repeatMode),()->{host.cycleRepeat();refreshRepeat();});refreshRepeat();
        for(ImageButton button:new ImageButton[]{random,previous,songToggle,next,songRepeat}){if(button==null||wide&&(button==random||button==songRepeat))continue;int size=wide?48:button==songToggle?64:button==previous||button==next?54:48;LinearLayout.LayoutParams params=new LinearLayout.LayoutParams(ui.dp(size),ui.dp(size));params.setMargins(ui.dp(4),wide?0:ui.dp(10),ui.dp(4),wide?0:ui.dp(10));params.gravity=Gravity.CENTER_VERTICAL;controls.addView(button,params);}hero.addView(controls);
        if(host!=null){LinearLayout modes=ui.row();modes.setGravity(Gravity.CENTER);if(wide){modes.addView(random,new LinearLayout.LayoutParams(ui.dp(48),ui.dp(48)));if(songRepeat!=null)modes.addView(songRepeat,new LinearLayout.LayoutParams(ui.dp(48),ui.dp(48)));}String[] icons={"shake","discover","queue"},hints={"Shake: embaralhar a fila","Descoberta 2+1 da fila","Ver fila de reprodução"};int[] modeIds={0,2,3};for(int i=0;i<3;i++){final int mode=modeIds[i];ImageButton button=ui.icon(icons[i],hints[i],()->new MixQueueDialog(host,spotify,store).show(mode));modes.addView(button,new LinearLayout.LayoutParams(ui.dp(56),ui.dp(48)));}ImageButton[] transitionHolder=new ImageButton[1];ImageButton transitions=ui.icon("transition","Transições entre músicas: efeitos de DJ",()->Transitions.show(activity,()->transitionHolder[0].setImageDrawable(new Ui.Symbol("transition",Transitions.active()?Ui.BLUE:Ui.TEXT))));transitionHolder[0]=transitions;transitions.setTag("song-transitions");transitions.setImageDrawable(new Ui.Symbol("transition",Transitions.active()?Ui.BLUE:Ui.TEXT));modes.addView(transitions,new LinearLayout.LayoutParams(ui.dp(56),ui.dp(48)));modes.addView(ui.icon("jam","Jam com amigos",host::showJam),new LinearLayout.LayoutParams(ui.dp(56),ui.dp(48)));if(wide){HorizontalScrollView strip=new HorizontalScrollView(activity);strip.setHorizontalScrollBarEnabled(false);strip.addView(modes);hero.addView(strip);}else hero.addView(modes);}hero.addView(ui.action("+ Adicionar à playlist",()->addTo(store.current)));
        wrapper.addView(hero,new FrameLayout.LayoutParams(-1,-1));
        // Plano da frente das partículas por cima da capa (não recebe toques).
        wrapper.addView(LivingSceneView.frontOf(activity,living),new FrameLayout.LayoutParams(-1,-1));
        content.addView(wrapper,new LinearLayout.LayoutParams(-1,-1));
    }
    private boolean isPlaying(){return spotify==null?IndiePlaybackService.playing:NativeBridge.playing;}
    private void stage(){
        LinearLayout content=ui.column();boolean wide=landscape();LinearLayout heroPage=ui.column();
        if(tab==3){
            if(wide){
                if(!landscapeLayout){landscapeReturnPage=songPage;landscapeLayout=true;}LinearLayout split=ui.row();split.setGravity(Gravity.TOP);body.addView(split,new LinearLayout.LayoutParams(-1,0,1));songHero(heroPage);ScrollView heroScroll=scroll(heroPage);heroScroll.setFillViewport(true);split.addView(heroScroll,new LinearLayout.LayoutParams(0,-1,1));split.addView(content,new LinearLayout.LayoutParams(0,-1,1));songPage=1;
            }else{
                if(landscapeLayout){songPage=landscapeReturnPage;landscapeLayout=false;}songPager=new SongPager(activity);songPager.setContentDescription("Página da música: deslize entre Música, Letra e Artista");body.addView(songPager,new LinearLayout.LayoutParams(-1,0,1));songHero(heroPage);songPager.addView(heroPage);songPager.addView(content);
            }
        }else body.addView(content,new LinearLayout.LayoutParams(-1,0,1));
        // Cabeçalho da letra só com ícones; tradução automática e sincronia ficam azuis quando ligadas.
        LinearLayout options=card(Ui.CARD);if(wide)ui.pad(options,10,6);LinearLayout row=ui.row();ui.weight(row,ui.title("Letra",wide?17:20));
        LinearLayout.LayoutParams iconSize=new LinearLayout.LayoutParams(ui.dp(44),ui.dp(48));
        ImageButton refresh=ui.icon("refresh","Atualizar letra",this::refreshLyrics);refresh.setTag("lyrics-refresh");row.addView(refresh,iconSize);
        ImageButton[] toggles=new ImageButton[2];
        Runnable paintToggles=()->{boolean synced=store.syncEnabled();toggles[1].setImageDrawable(new Ui.Symbol("sync",synced?Ui.TOGGLE_ON:Ui.TEXT));toggles[1].setContentDescription(synced?"Sincronia ligada: desligar":"Sincronia da letra: ligar");toggles[1].setSelected(synced);};
        row.addView(ui.icon("font","Fontes e cores",()->LyricAppearance.show(activity,store,()->{lineVersion=-1;updateLyrics();})),iconSize);
        row.addView(ui.icon("expand","Expandir letras em tela cheia",this::expandLyrics),iconSize);
        toggles[1]=ui.icon("sync","Sincronia",()->{store.setSync(!store.syncEnabled());updateLyrics();paintToggles.run();});toggles[1].setTag("lyrics-sync");row.addView(toggles[1],iconSize);
        ImageButton export=ui.icon("save","Baixar o ajuste de sincronia",()->{pendingBackup=new java.lang.ref.WeakReference<>(this);activity.startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/json").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,"Tonal-ajuste-letra.json"),408);});export.setTag("lyrics-export");row.addView(export,iconSize);
        paintToggles.run();options.addView(row);
        // 0.24.0: três modos (Original, Original + tradução, Só tradução) no próprio painel, salvos para os próximos usos.
        options.addView(LyricView.selector(activity,ui,store,lyrics,()->{lineVersion=-1;checkedLyricsVersion=-1;requestedTranslation="";ensureLyrics();updateLyrics();}));
        lyricSourceToggle=ui.text(lyricSourcesExpanded?"Ocultar fontes":"Fontes e privacidade",12,Ui.ACCENT_SOFT);lyricSourceToggle.setTag("lyrics-sources-toggle");ui.clickable(lyricSourceToggle,()->{lyricSourcesExpanded=!lyricSourcesExpanded;lyricSourceToggle.setText(lyricSourcesExpanded?"Ocultar fontes":"Fontes e privacidade");lyricPrivacy.setVisibility(lyricSourcesExpanded?View.VISIBLE:View.GONE);updateLyrics();});options.addView(lyricSourceToggle);
        lyricSource=ui.text(MusicLyrics.sourceText(store),12,Ui.MUTED);lyricSource.setTag("lyrics-source");lyricSource.setVisibility(View.GONE);options.addView(lyricSource);
        lyricPrivacy=ui.text("Buscar envia título e artista às fontes ativadas. Traduzir envia os versos, sem os tempos, ao MyMemory e, quando a cota gratuita do dia acaba, ao Google Tradutor.",12,Ui.MUTED);lyricPrivacy.setTag("lyrics-source-privacy");lyricPrivacy.setVisibility(lyricSourcesExpanded?View.VISIBLE:View.GONE);options.addView(lyricPrivacy);
        if(!wide)options.addView(ui.text("Toque na linha que está ouvindo para alinhar a letra.",12,Ui.MUTED));
        lyricStatus=ui.text(store.lyricStatus,12,Ui.MUTED);if(wide)lyricStatus.setMaxLines(1);options.addView(lyricStatus);
        LivingSceneView lLiving=new LivingSceneView(activity);lyricLiving=lLiving;lLiving.configure(AppTheme.chosen(activity),mode,isPlaying());
        FrameLayout stage=new FrameLayout(activity){
            @Override public boolean dispatchTouchEvent(MotionEvent ev){lLiving.observeTouch(ev);return super.dispatchTouchEvent(ev);}
        };
        ui.rounded(stage,0xff0b1826,14);ImageView background=new ImageView(activity);background.setScaleType(ImageView.ScaleType.CENTER_CROP);stage.addView(background,new FrameLayout.LayoutParams(-1,-1));if(mode.equals("Capa"))artwork.load(background,store.current.optString("image"));else if(mode.equals("Foto")){try{artwork.loadLocal(background,Uri.parse(store.data.optString("photo")));}catch(Exception ignored){}}
        scene=new Scene();stage.addView(scene,new FrameLayout.LayoutParams(-1,-1));stage.addView(lLiving,new FrameLayout.LayoutParams(-1,-1));View scrim=new View(activity);scrim.setBackgroundColor(0x52091522);stage.addView(scrim,new FrameLayout.LayoutParams(-1,-1));lyricRows=ui.column();ui.pad(lyricRows,16,20);lyricScroll=scroll(lyricRows);stage.addView(lyricScroll,new FrameLayout.LayoutParams(-1,-1));
        content.addView(options);content.addView(stage,new LinearLayout.LayoutParams(-1,0,1));
        LinearLayout info=card(Ui.CARD);info.addView(ui.title("Sobre esta gravação",18));info.addView(ui.title(store.current.optString("artist","Artista não informado"),19));info.addView(ui.text(store.current.optString("album")+" • "+store.current.optString("provider"),14,Ui.MUTED));info.addView(ui.action("Mais deste artista",()->{discover.accept(store.current.optString("artist"));dialog.dismiss();}));info.addView(ui.action("Cenário, foto e importar letra",()->{String[] modes=java.util.Arrays.copyOf(LyricAppearance.MODES,LyricAppearance.MODES.length+1);modes[modes.length-1]="Editar dados / importar letra";new AlertDialog.Builder(activity).setTitle("Personalizar letras").setItems(modes,(d,n)->{if(n==modes.length-1){edit();return;}mode=modes[n];MusicStore.put(store.data,"background",mode);store.save();if(mode.equals("Foto"))activity.startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("image/*").addCategory(Intent.CATEGORY_OPENABLE).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION),405);render();}).show();}));
        if(tab==3){
            artistContent=ui.column();artistContent.addView(info);
            if(wide){heroPage.addView(artistContent);loadArtistNotes();}
            else{
                SongPager pager=songPager;
                if(pager==null)return;
                pager.addView(scroll(artistContent));
                pager.changed=n->{if(closed||songPager!=pager)return;songPage=n;pager.setContentDescription(new String[]{"Música: página 1 de 3","Letra: página 2 de 3","Artista: página 3 de 3"}[n]);if(n==2)loadArtistNotes();NativeBridge.audio.visualizerActive=lyricOnScreen()&&active()&&(mode.equals("Ondas")||mode.equals("Espectro"));};
                pager.post(()->{if(!closed&&songPager==pager)pager.showPage(songPage,false);});
            }
        }
        lineVersion=-1;lastPhoto=store.data.optString("photo");updateLyrics();
    }
    private void loadArtistNotes(){
        if(artistContent==null||store.current.optString("artist").isEmpty())return;
        LinearLayout target=artistContent;if(target.getChildCount()>1)return;
        LinearLayout notes=card(Ui.CARD);notes.addView(ui.title("Bastidores do artista",23));LinearLayout body=ui.column();notes.addView(body);body.addView(ui.text("Consultando MusicBrainz…",14,Ui.MUTED));
        LinearLayout audience=ui.column();notes.addView(audience);addCard(target,notes);
        LinearLayout related=card(Ui.TINT);boolean[] relatedShown={false};
        if(artistNotes!=null)artistNotes.close();artistNotes=new ArtistNotes(activity);String identity=MusicStore.key(store.current);String spotifyArtist=store.current.optString("artistId");
        // Public Spotify audience: monthly listeners, global rank (top 500 only) and listener cities.
        if(spotify!=null&&spotifyArtist.matches("[A-Za-z0-9]{22}"))PlayCounts.get().artist(spotifyArtist,stats->{if(closed||artistContent!=target||stats==null||!identity.equals(MusicStore.key(store.current)))return;audience.removeAllViews();
            long monthly=stats.optLong("monthlyListeners",-1),rank=stats.optLong("worldRank",0),followers=stats.optLong("followers",-1);JSONArray cities=MusicStore.array(stats,"cities");if(monthly<0&&cities.length()==0)return;
            ui.space(audience,18);audience.addView(ui.title("Público no Spotify",18));StringJoiner head=new StringJoiner(" · ");if(monthly>=0)head.add(String.format(new Locale("pt","BR"),"%,d ouvintes mensais",monthly));if(followers>=0)head.add(String.format(new Locale("pt","BR"),"%,d seguidores",followers));if(rank>0)head.add("#"+rank+" no mundo em ouvintes mensais");audience.addView(ui.text(head.toString(),15,Ui.TEXT));
            if(cities.length()>0){ui.space(audience,10);audience.addView(ui.text("Top 5 cidades com mais ouvintes",13,Ui.MUTED));
                long maxCity=1;for(int i=0;i<Math.min(5,cities.length());i++)maxCity=Math.max(maxCity,cities.optJSONObject(i).optLong("listeners"));
                for(int i=0;i<Math.min(5,cities.length());i++){JSONObject c=cities.optJSONObject(i);long listeners=c.optLong("listeners");
                    audience.addView(ui.text(c.optString("city")+", "+c.optString("country")+" · "+String.format(new Locale("pt","BR"),"%,d",listeners)+" ouvintes",14,Ui.TEXT));
                    View barTrack=new View(activity);barTrack.setBackgroundColor(Ui.BLUE);int bw=Math.max(ui.dp(12),Math.round(ui.dp(220)*listeners/(float)maxCity));
                    LinearLayout.LayoutParams bp=new LinearLayout.LayoutParams(bw,ui.dp(5));bp.topMargin=ui.dp(2);bp.bottomMargin=ui.dp(6);audience.addView(barTrack,bp);
                }
            }
            TextView credit=ui.text("Fonte: Spotify · página pública do artista",12,Ui.MUTED);ui.space(audience,4);audience.addView(credit);});
        artistNotes.load(store.current,result->{if(closed||artistContent!=target||!identity.equals(MusicStore.key(store.current)))return;body.removeAllViews();
            String statusBadge=result.optString("status");if(!statusBadge.isEmpty())body.addView(ui.text(statusBadge,13,Ui.ACCENT_SOFT));
            String message=result.optString("message");TextView state=ui.text(message.isEmpty()?"Trajetória e formação · MusicBrainz":message,14,Ui.MUTED);body.addView(state);
            if(result.optBoolean("retry"))body.addView(ui.action("Tentar novamente",()->{if(closed||artistContent!=target)return;while(target.getChildCount()>1)target.removeViewAt(target.getChildCount()-1);loadArtistNotes();}));
            for(Object f:MusicStore.values(MusicStore.array(result,"facts"))){ui.space(body,10);body.addView(ui.text(f.toString(),16,Ui.TEXT));}
            JSONArray members=MusicStore.array(result,"members");
            if(members.length()>0){
                String[][] sections={{"active","Formação atual"},{"last_known","Última formação conhecida"},{"former","Ex-integrantes"},{"unknown_period","Período não informado"}};
                for(String[] sec:sections){
                    ArrayList<JSONObject> bucket=new ArrayList<>();
                    for(Object m:MusicStore.values(members)){JSONObject mo=(JSONObject)m;String st=mo.optString("memberStatus",mo.optBoolean("current")?"active":"former");if(sec[0].equals(st))bucket.add(mo);}
                    if(bucket.isEmpty())continue;
                    ui.space(body,14);body.addView(ui.title(result.optBoolean("group")?sec[1]:"Grupos",16));
                    for(JSONObject mo:bucket){ui.space(body,5);body.addView(ui.text(ArtistNotes.memberLine(mo),14,Ui.TEXT));}
                }
                int more=result.optInt("memberTotal")-members.length();if(more>0)body.addView(ui.text("+ "+more+" outros registros",13,Ui.MUTED));
            }
            String source=result.optString("url");if(!source.isEmpty()){ui.space(body,10);TextView credit=ui.text("Fonte: MusicBrainz · dados colaborativos; idades calculadas pelas datas registradas",12,Ui.ACCENT_SOFT);ui.clickable(credit,()->activity.startActivity(new Intent(Intent.ACTION_VIEW,Uri.parse(source))));body.addView(credit);}
            if(relatedShown[0])return;relatedShown[0]=true;
            related.addView(ui.title("Continue a descoberta",22));related.addView(ui.text("Sugestões editoriais por estilo; não são uma lista oficial de artistas relacionados.",13,Ui.MUTED));JSONArray names=MusicStore.array(result,"related");if(names.length()==0)related.addView(ui.text("Ainda não há estilos identificados para sugerir conexões com segurança.",15,Ui.MUTED));for(Object name:MusicStore.values(names))related.addView(ui.action(name.toString(),()->{discover.accept(name.toString());dialog.dismiss();}));addCard(target,related);
        });
    }
    private void edit(){LinearLayout form=ui.column();EditText title=field(form,"Título",store.current.optString("title")),artist=field(form,"Artista",store.current.optString("artist")),genre=field(form,"Estilo (grunge, punk, metal…)",store.current.optString("genre"));EditText text=field(form,"Letra TXT/LRC ou tradução com as mesmas linhas","");text.setSingleLine(false);text.setMinLines(5);text.setMaxLines(10);new AlertDialog.Builder(activity).setTitle("Dados e letras").setView(scroll(form)).setNegativeButton("Salvar dados",(d,w)->{MusicStore.put(store.current,"title",title.getText().toString());MusicStore.put(store.current,"artist",artist.getText().toString());MusicStore.put(store.current,"genre",genre.getText().toString());store.select(store.current);store.analyze();render();}).setNeutralButton("Importar tradução",(d,w)->{if(!lyrics.importTranslation(text.getText().toString())){notify("Carregue a letra antes de colar a tradução");return;}if(store.translationInfo.optBoolean("unaligned"))notify("A tradução tem outro número de linhas: ficou como texto corrido");if(!LyricView.wantsTranslation(LyricView.mode(activity,store)))LyricSettings.setViewMode(activity,LyricSettings.BILINGUAL);updateLyrics();}).setPositiveButton("Importar letra",(d,w)->{lyrics.importLyrics(text.getText().toString());updateLyrics();}).show();}
    private EditText field(LinearLayout form,String label,String value){form.addView(ui.text(label,13,Ui.MUTED));EditText e=new EditText(activity);e.setContentDescription(label);e.setTextColor(Ui.TEXT);e.setSingleLine();e.setText(value);form.addView(e);return e;}
    private void backupMenu(){new AlertDialog.Builder(activity).setTitle("Backup e restauração").setMessage("Salve em Documentos ou no seu Drive pelo seletor do Android. O arquivo inclui biblioteca, histórico e preferências visuais; contas e senhas ficam de fora.").setPositiveButton("Exportar",(d,w)->{pendingBackup=new java.lang.ref.WeakReference<>(this);activity.startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/octet-stream").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,(spotify==null?"IndieTonal":"Tonalify")+"-"+new java.text.SimpleDateFormat("yyyy-MM-dd",Locale.ROOT).format(new Date())+".tonal-backup"),406);}).setNeutralButton("Restaurar",(d,w)->new AlertDialog.Builder(activity).setTitle("Restaurar substitui a biblioteca e o histórico deste player. Faça um backup antes.").setNegativeButton("Cancelar",null).setPositiveButton("Escolher backup",(q,x)->{pendingBackup=new java.lang.ref.WeakReference<>(this);activity.startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").setFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION).addCategory(Intent.CATEGORY_OPENABLE),407);}).show()).setNegativeButton("Google Drive",(d,w)->DriveSync.showDialog(activity)).show();}
    static void backupResult(Activity activity,int request,int result,Intent intent){
        if((request!=406&&request!=407&&request!=408)||result!=Activity.RESULT_OK||intent==null||intent.getData()==null)return;
        MusicPanel panel=pendingBackup.get();pendingBackup.clear();MusicStore store=MusicStore.get(activity);
        if(request==408){String snapshot=store.syncFeedback();java.util.concurrent.CompletableFuture.runAsync(()->{try(java.io.OutputStream stream=activity.getContentResolver().openOutputStream(intent.getData(),"wt")){if(stream==null)throw new java.io.IOException();stream.write(snapshot.getBytes(java.nio.charset.StandardCharsets.UTF_8));activity.runOnUiThread(()->Toast.makeText(activity,"Ajuste de sincronia exportado",Toast.LENGTH_LONG).show());}catch(Exception error){activity.runOnUiThread(()->Toast.makeText(activity,"Não foi possível salvar o ajuste",Toast.LENGTH_LONG).show());}});return;}
        final AlertDialog progress=new AlertDialog.Builder(activity).setTitle(request==406?"Exportar backup":"Restaurar backup")
                .setMessage("Preparando…").setNegativeButton("Cancelar",null).setCancelable(false).create();
        Consumer<Boolean> done=ok->{
            if(progress.isShowing())progress.dismiss();
            if(request==407&&ok&&panel!=null&&!panel.closed)panel.render();
            Toast.makeText(activity,ok?(request==406?"Backup completo salvo fora do aplicativo":
                    "Backup restaurado. Reconecte contas e disponibilize arquivos locais se necessário."):
                    store.lastStorageError,Toast.LENGTH_LONG).show();
        };
        MusicStore.BackupOperation operation=request==406?store.exportFullBackup(intent.getData(),done):
                store.restoreFullBackup(intent.getData(),done);
        if(operation==null)return;
        progress.show();
        progress.getButton(AlertDialog.BUTTON_NEGATIVE).setOnClickListener(v->{
            operation.cancel();v.setEnabled(false);progress.setMessage("Cancelando…");
        });
        Handler timer=new Handler(Looper.getMainLooper());
        timer.post(new Runnable(){public void run(){
            if(!progress.isShowing())return;
            if(!operation.cancelled)progress.setMessage(size(operation.bytes)+" processados");
            progress.getButton(AlertDialog.BUTTON_NEGATIVE).setEnabled(!operation.cancelled&&!operation.committing);
            timer.postDelayed(this,250);
        }});

    }

    static void photoResult(Activity a,int request,int result,Intent data){if(request!=405||result!=Activity.RESULT_OK||data==null||data.getData()==null)return;try{Uri uri=data.getData();a.getContentResolver().takePersistableUriPermission(uri,Intent.FLAG_GRANT_READ_URI_PERMISSION);MusicStore s=MusicStore.get(a);MusicStore.put(s.data,"photo",uri.toString());s.save();}catch(Exception ignored){}}
    private float shownCoverScale=1f;
    /** Configurações gráficas mudadas com a página aberta: só a capa exige remontar. */
    private final Runnable configChanged=()->{if(!closed&&Math.abs(shownCoverScale-LivingConfig.current.coverScale)>.001f)render();};
    private final Runnable tick=new Runnable(){public void run(){if(closed||activity.isFinishing())return;boolean nowPlaying=isPlaying();if(heroLiving!=null)heroLiving.setPlaying(nowPlaying);if(lyricLiving!=null)lyricLiving.setPlaying(nowPlaying);if(!trackKey.equals(MusicStore.key(store.current)))render();refreshHearts();if(songRepeat!=null&&shownRepeat!=NativeBridge.repeatMode)refreshRepeat();if(songCover!=null&&!songImage.equals(store.current.optString("image"))){songImage=store.current.optString("image");artwork.load(songCover,songImage);}if(lyricVisible()){long now=SystemClock.elapsedRealtime();if(now-lastHousekeeping>=250){lastHousekeeping=now;ensureLyrics();updateLyrics();if(songToggle!=null){String text=isPlaying()?"Pausar":"Reproduzir";if(!text.contentEquals(songToggle.getContentDescription())){songToggle.setContentDescription(text);ui.setTransport(songToggle,isPlaying());}}}if(songSeek!=null&&!seeking){int p=spotify==null?(int)IndiePlaybackService.position:position();songSeek.setProgress(p);String time=String.format(Locale.ROOT,"%d:%02d / %d:%02d",p/60000,p/1000%60,store.current.optInt("durationMs")/60000,store.current.optInt("durationMs")/1000%60);if(songTime!=null&&!time.contentEquals(songTime.getText()))songTime.setText(time);}if(scene!=null&&lyricOnScreen()&&active()&&LyricBackdrop.animated(mode)&&!fullscreenVisible())scene.invalidate();}if(!fullscreenVisible())NativeBridge.audio.visualizerActive=lyricOnScreen()&&active()&&(mode.equals("Ondas")||mode.equals("Espectro"));if(lyricVisible()&&mode.equals("Foto")&&!lastPhoto.equals(store.data.optString("photo")))render();main.postDelayed(this,lyricVisible()&&active()?(songSeek!=null||lyricOnScreen()&&LyricBackdrop.animated(mode)?50:250):1000);}};
    private boolean active(){return (spotify==null?IndiePlaybackService.playing:NativeBridge.playing)&&dialog!=null&&dialog.getWindow().getDecorView().hasWindowFocus();}
    private TextView lyricSource,lyricSourceToggle,lyricPrivacy;private boolean lyricSourcesExpanded;private String shownLyricMode="";
    private void updateLyrics(){if(lyricRows==null)return;if(lyricStatus!=null&&!store.lyricStatus.contentEquals(lyricStatus.getText()))lyricStatus.setText(store.lyricStatus);String viewMode=LyricView.mode(activity,store);JSONObject info=store.translationInfo;if(lyricSource!=null){String src=MusicLyrics.sourceText(store);if(!src.contentEquals(lyricSource.getText()))lyricSource.setText(src);lyricSource.setVisibility(lyricSourcesExpanded&&!src.isEmpty()?View.VISIBLE:View.GONE);}boolean changed=lineVersion!=store.lyricVersion||!viewMode.equals(shownLyricMode);if(changed){lineVersion=store.lyricVersion;shownLyricMode=viewMode;boolean rebuild=lyricRows.getChildCount()!=store.lines.length();if(!rebuild)for(int i=0;i<store.lines.length();i++){JSONObject row=store.lines.optJSONObject(i);String identity=row.optInt("time",-1)+"|"+row.optString("text");if(!identity.equals(lyricRows.getChildAt(i).getTag())){rebuild=true;break;}}
        if(rebuild){lyricRows.removeAllViews();for(Object v:MusicStore.values(store.lines)){JSONObject line=(JSONObject)v;LinearLayout group=ui.column();group.setTag(line.optInt("time",-1)+"|"+line.optString("text"));ui.pad(group,0,12);group.addView(LyricAppearance.verse(activity,line.optString("text")));group.addView(LyricAppearance.verse(activity,""));int rowIndex=lyricRows.getChildCount();ui.clickable(group,()->{store.align(rowIndex,position());follow=true;notify("Sincronia ajustada a partir desta linha");});lyricRows.addView(group);}}
        for(int i=0;i<store.lines.length();i++){JSONObject line=store.lines.optJSONObject(i);LinearLayout group=(LinearLayout)lyricRows.getChildAt(i);TextView main=(TextView)group.getChildAt(0),translated=(TextView)group.getChildAt(1);String first=LyricView.mainText(line,viewMode,info),text=LyricView.secondText(line,viewMode,info);if(!first.contentEquals(main.getText()))main.setText(first);main.setTag(LyricView.originalFallback(line,viewMode,info)?"lyrics-original-fallback":"lyrics-main");if(!text.contentEquals(translated.getText()))translated.setText(text);translated.setVisibility(!text.isEmpty()?View.VISIBLE:View.GONE);group.setVisibility(LyricView.rowVisible(line,viewMode,info)?View.VISIBLE:View.GONE);LyricAppearance.apply(main,store.lyricStyle(),false);LyricAppearance.apply(translated,store.lyricStyle(),true);if(LyricView.originalFallback(line,viewMode,info))main.setAlpha(.6f);else main.setAlpha(1f);}}
        int pos=position(),selected=LyricView.activeIndex(store.lines,store.lineAt(pos),viewMode,info);JSONObject style=store.lyricStyle();for(int i=0;i<lyricRows.getChildCount();i++){LinearLayout group=(LinearLayout)lyricRows.getChildAt(i);LyricAppearance.animate((TextView)group.getChildAt(0),style,false,isPlaying(),SystemClock.elapsedRealtime());LyricAppearance.animate((TextView)group.getChildAt(1),style,true,isPlaying(),SystemClock.elapsedRealtime());}if(selected!=activeLine||changed){activeLine=selected;for(int i=0;i<lyricRows.getChildCount();i++){LinearLayout group=(LinearLayout)lyricRows.getChildAt(i);group.setAlpha(selected<0||i==selected?1f:.55f);}if(follow&&selected>=0&&selected<lyricRows.getChildCount()){View line=lyricRows.getChildAt(selected);lyricScroll.post(()->lyricScroll.smoothScrollTo(0,Math.max(0,line.getTop()-lyricScroll.getHeight()/3)));}}}
    private final class Scene extends LyricBackdrop {Scene(){super(activity,()->mode,MusicPanel.this::active);}}
    private void refreshLyrics(){if(store.busy)return;requestedTranslation="";checkedLyricsVersion=-1;lyrics.refresh();}
    private boolean fullscreenVisible(){return fullscreen!=null&&fullscreen.showing();}
    private void expandLyrics(){if(fullscreenVisible())return;fullscreen=new LyricFullscreen(activity,store,artwork,this::isPlaying,()->spotify==null?(int)IndiePlaybackService.position:position(),this::refreshLyrics,()->{mode=store.data.optString("background","Aurora");if(!closed)render();});fullscreen.show();}
    private static String minutes(long ms){return String.format(Locale.ROOT,"%.1f min",ms/60000.);}
    private void statisticsDetails(JSONObject report){LinearLayout content=ui.column();ui.pad(content,18,14);content.addView(ui.title(minutes(report.optLong("ms")),28));content.addView(ui.text(report.optInt("plays")+" escutas qualificadas • "+report.optInt("trackCount")+" músicas • "+report.optInt("albumCount")+" álbuns",14,Ui.MUTED));ui.space(content,12);content.addView(ui.title("Tempo por álbum",20));for(Object value:MusicStore.values(MusicStore.array(report,"albums"))){JSONObject a=(JSONObject)value;content.addView(ui.text(a.optString("album")+" • "+minutes(a.optLong("ms"))+" • "+a.optInt("plays")+" escutas • "+a.optInt("trackCount")+" músicas",15,Ui.TEXT));}ui.space(content,18);content.addView(ui.title("Músicas ouvidas",20));JSONArray tracks=MusicStore.array(report,"tracks");for(Object value:MusicStore.values(tracks)){JSONObject t=(JSONObject)value;LinearLayout row=ui.row(),labels=ui.column();labels.addView(ui.title(t.optString("title"),16));labels.addView(ui.text(t.optString("artist")+" • "+t.optString("album"),13,Ui.MUTED));labels.addView(ui.text(t.optInt("listenedPlays")+" escutas • "+minutes(t.optLong("listenedMs")),14,Ui.TEXT));ui.pad(labels,0,12);ui.weight(row,labels);row.addView(ui.icon("play","Reproduzir "+t.optString("title"),()->play.accept(new JSONArray().put(t))));content.addView(row);}content.addView(ui.text("Tempo realmente ouvido, sem pausas ou saltos. Uma escuta qualificada exige 30 s ou metade da faixa, o que for menor.",12,Ui.MUTED));new AlertDialog.Builder(activity).setTitle(report.optString("label")).setView(scroll(content)).setPositiveButton("Fechar",null).show();}
    private LinearLayout storyCard(int period){
        LocalStories engine=store.stories();JSONObject info=engine.state();LinearLayout card=card(Ui.TINT);
        card.addView(ui.title("Gêneros e clima do seu repertório",21));card.addView(ui.text(info.optString("summary").isEmpty()?"Um resumo dos gêneros e das pistas de clima já registrados nas músicas do período, calculado por regras no aparelho.":info.optString("summary"),17,Ui.TEXT));ui.space(card,10);card.addView(ui.text(info.optString("status"),14,Ui.MUTED));
        boolean busy=info.optBoolean("busy");
        TextView summarize=ui.action(busy?"Preparando resumo…":info.optString("summary").isEmpty()
                ?"Resumir repertório":"Atualizar resumo",()->store.analyzeStories(period));
        summarize.setEnabled(!busy);
        card.addView(summarize);
        JSONArray readings=MusicStore.array(info,"items");if(readings.length()>0)card.addView(ui.action("Ver detalhes por música ("+readings.length()+")",()->{
            LinearLayout content=ui.column();ui.pad(content,16,12);
            for(Object value:MusicStore.values(readings)){JSONObject item=(JSONObject)value;LinearLayout entry=card(Ui.CARD);entry.addView(ui.title(item.optString("title"),19));entry.addView(ui.text(item.optString("artist"),14,Ui.MUTED));ui.space(entry,10);entry.addView(ui.title(item.optString("theme"),17));entry.addView(ui.text(item.optString("meaning"),16,Ui.TEXT));addCard(content,entry);}
            new AlertDialog.Builder(activity).setTitle("Detalhes por música").setView(scroll(content)).setPositiveButton("Fechar",null).show();
        }));
        if(!info.optString("sources").isEmpty())card.addView(ui.text("Faixas consideradas: "+info.optString("sources"),13,Ui.MUTED));ui.space(card,10);
        card.addView(ui.text("Resumo determinístico de até 8 faixas: conta os gêneros e escolhe as pistas de clima mais frequentes já presentes na biblioteca. Não interpreta o sentido das letras, não usa modelo de IA nem faz download. Não é diagnóstico de humor ou saúde.",12,Ui.MUTED));return card;
    }
    private void climateDetails(){final int period=days;store.stories().selectPeriod(period);if(store.metadata==null)store.metadata=new MusicMetadata(store,spotify);store.metadata.recent();Dialog detail=new Dialog(activity,android.R.style.Theme_Material_NoActionBar);LinearLayout root=ui.column();root.setBackgroundColor(Ui.BG);ui.pad(root,18,12);Ui.insets(root);LinearLayout heading=ui.row();ui.weight(heading,ui.title("Seu repertório",26));heading.addView(ui.icon("close","Fechar análise",detail::dismiss));root.addView(heading);LinearLayout content=ui.column();ScrollView sc=scroll(content);root.addView(sc,new LinearLayout.LayoutParams(-1,0,1));
        LinearLayout summarySlot=ui.column();
        Runnable redrawSummary=()->{summarySlot.removeAllViews();addCard(summarySlot,storyCard(period));};
        Runnable draw=()->{content.removeAllViews();JSONObject report=store.insights(period);LinearLayout intro=card(Ui.TINT);intro.addView(ui.text(days==0?"DESDE O COMEÇO":"ÚLTIMOS "+days+" DIAS",12,Ui.ACCENT_SOFT));intro.addView(ui.title(report.optString("vibe"),28));intro.addView(ui.text(minutes(report.optLong("ms"))+" · "+report.optInt("plays")+" escutas",17,Ui.TEXT));intro.addView(ui.text(report.optInt("coverage")+" músicas · "+report.optInt("artistCount")+" artistas · "+report.optInt("albumCount")+" álbuns",14,Ui.MUTED));addCard(content,intro);
        content.addView(summarySlot);redrawSummary.run();LinearLayout themes=card(Ui.CARD);themes.addView(ui.title("Pistas do classificador leve",21));themes.addView(ui.text("Pistas nas letras, sem diagnosticar seu humor.",14,Ui.MUTED));JSONArray topics=MusicStore.array(report,"themes");if(topics.length()==0){ui.space(themes,12);themes.addView(ui.text("O classificador simples não destacou um tema. O resumo acima usa somente os gêneros e climas já registrados.",15,Ui.TEXT));}for(Object value:MusicStore.values(topics)){JSONObject t=(JSONObject)value;ui.space(themes,14);themes.addView(ui.title(t.optString("label")+String.format(Locale.ROOT," · %.0f%%",t.optDouble("percent")),17));ProgressBar bar=new ProgressBar(activity,null,android.R.attr.progressBarStyleHorizontal);bar.setMax(100);bar.setProgress((int)t.optDouble("percent"));bar.setProgressTintList(android.content.res.ColorStateList.valueOf(Ui.ACCENT_SOFT));themes.addView(bar,new LinearLayout.LayoutParams(-1,ui.dp(7)));}ui.space(themes,12);themes.addView(ui.text("Letras analisadas: "+report.optInt("lyricCoverage")+"/"+report.optInt("coverage")+" · cobertura de temas: "+report.optInt("modelCoverage")+"/"+report.optInt("coverage"),13,Ui.MUTED));if(topics.length()>0)addCard(content,themes);
        for(String key:new String[]{"artists","albums","genres"}){LinearLayout section=card(Ui.CARD);section.addView(ui.title(key.equals("artists")?"Sua companhia musical":key.equals("albums")?"Álbuns que marcaram":"Estilos do repertório",21));JSONArray rows=MusicStore.array(report,key);if(rows.length()==0)section.addView(ui.text(key.equals("genres")?"Consultando estilos nas fontes musicais. Identificações ambíguas permanecem pendentes.":"Os detalhes aparecem quando a fonte identifica a gravação.",15,Ui.MUTED));for(int i=0;i<Math.min(6,rows.length());i++){JSONObject item=rows.optJSONObject(i);LinearLayout row=ui.row();ui.pad(row,0,12);JSONArray tracks=MusicStore.array(item,"tracks");if(tracks.length()>0&&!key.equals("genres")){ImageView cover=new ImageView(activity);cover.setScaleType(ImageView.ScaleType.CENTER_CROP);ui.rounded(cover,Ui.TINT,8);row.addView(cover,new LinearLayout.LayoutParams(ui.dp(52),ui.dp(52)));artwork.load(cover,tracks.optJSONObject(0).optString("image"));}LinearLayout label=ui.column();ui.pad(label,10,0);TextView name=ui.title(item.optString("label"),17);name.setMaxLines(3);label.addView(name);label.addView(ui.text(minutes(item.optLong("ms"))+" · "+item.optInt("plays")+" escutas · "+item.optInt("trackCount")+" músicas",13,Ui.MUTED));ui.weight(row,label);row.addView(ui.icon("chevron","Detalhes de "+item.optString("label"),()->statisticsDetails(item)));ui.clickable(row,()->statisticsDetails(item));section.addView(row);}addCard(content,section);}
        content.addView(ui.text(report.optString("model")+". Temas podem se sobrepor; metáforas e ironia podem causar erros. Estilos vêm das fontes identificadas, sem inventar dados.",13,Ui.MUTED));};store.stories().observe(redrawSummary);draw.run();detail.setContentView(root);detail.show();detail.getWindow().setLayout(-1,-1);int[] revision={store.metadataRevision};Handler updates=new Handler(Looper.getMainLooper());Runnable refresh=new Runnable(){public void run(){if(!detail.isShowing())return;if(revision[0]!=store.metadataRevision){revision[0]=store.metadataRevision;int y=sc.getScrollY();draw.run();sc.post(()->sc.scrollTo(0,y));}updates.postDelayed(this,1000);}};updates.post(refresh);detail.setOnDismissListener(d->{updates.removeCallbacksAndMessages(null);store.cancelStories();});}
}
