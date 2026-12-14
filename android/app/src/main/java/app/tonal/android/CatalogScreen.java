package app.tonal.android;

import android.graphics.Typeface;
import java.text.Collator;
import android.view.*;
import android.view.inputmethod.*;
import android.content.Context;
import android.text.TextUtils;
import android.widget.*;
import java.util.*;
import java.util.function.Consumer;
import org.json.*;

/** Spotify catalog routes, kept separate from the native playback/service lifecycle. */
final class CatalogScreen {
    private final MainActivity host;
    private final SpotifyClient api;
    private final Ui ui;
    private final Artwork artwork;
    private final LinearLayout container;
    private LinearLayout content;
    private ScrollView scroll;
    private volatile int generation;
    private TextView albumSummary;private volatile boolean closed;private boolean showStats;private final ArrayList<View> statViews=new ArrayList<>();
    private final android.os.Handler quotaHandler=new android.os.Handler(android.os.Looper.getMainLooper());
    private Runnable homeLocalRefresh;
    private Route route=new Route("home","","","","");
    private final ArrayDeque<Route> history=new ArrayDeque<>();
    private static final String[] TYPES={"all","track","artist","album","playlist"};
    private static final String[] FILTERS={"Tudo","Músicas","Artistas","Álbuns","Playlists"};
    private static final class Route {
        final String page,id,name,image,query;String filter="all",artistGroup="album";int y;boolean shaken,random,discovery,touched,statsRequested;int shakeSeed=new Random().nextInt();JSONObject stats;String sort="original";boolean sortDescending;
        Route(String p,String i,String n,String a,String q){page=p;id=i;name=n;image=a;query=q;}
    }
    /** Track badges refreshed in place when public play counts arrive (no page re-render). */
    private final IdentityHashMap<TextView,JSONObject[]> badges=new IdentityHashMap<>();
    private final Runnable playsChanged=()->{if(closed)return;for(Map.Entry<TextView,JSONObject[]> e:badges.entrySet()){String text=catalogStats(e.getValue()[0],e.getValue()[1]);if(!text.contentEquals(e.getKey().getText())){e.getKey().setText(text);if(!text.isEmpty())e.getKey().setVisibility(View.VISIBLE);}}};
    CatalogScreen(MainActivity h,SpotifyClient a,Artwork images,LinearLayout body){host=h;api=a;artwork=images;container=body;ui=new Ui(h);showStats=MusicStore.get(h).data.optBoolean("inlineStats");PlayCounts.get().listen(playsChanged);}
    void home(){tab("home");}void search(){tab("search");}void library(){tab("library");}
    void refreshHome(){if(!closed&&route.page.equals("home")){route.y=scroll==null?0:scroll.getScrollY();render();}}
    void refreshLocalHome(){if(!closed&&route.page.equals("home")&&homeLocalRefresh!=null)homeLocalRefresh.run();}
    void search(String literal){history.clear();route=new Route("search","","","",literal.substring(0,Math.min(200,literal.length())));render();}
    String page(){return route.page;}
    private void tab(String page){history.clear();route=new Route(page,"","","",page.equals("search")?route.query:"");if(page.equals("library"))route.filter="playlist";render();}
    private void open(Route next){route.y=scroll==null?0:scroll.getScrollY();history.push(route);route=next;render();}
    void openCatalogPage(String page,String id){if((page.equals("artist")||page.equals("album"))&&id.matches("[A-Za-z0-9]{22}"))open(new Route(page,id,"","",""));}
    boolean back(){if(history.isEmpty()){if(!route.page.equals("home")){home();return true;}return false;}route=history.pop();render();return true;}
    void close(){closed=true;generation++;quotaHandler.removeCallbacksAndMessages(null);PlayCounts.get().forget(playsChanged);}
    private void render(){
        host.cancelMix();generation++;quotaHandler.removeCallbacksAndMessages(null);homeLocalRefresh=null;statViews.clear();badges.clear();container.removeAllViews();host.selectTab(route.page);scroll=new ScrollView(host);scroll.setFillViewport(true);scroll.setClipToPadding(false);
        content=ui.column();ui.pad(content,16,8);scroll.addView(content);container.addView(scroll,new LinearLayout.LayoutParams(-1,-1));
        if(!history.isEmpty()){LinearLayout row=ui.row();row.addView(ui.icon("back","Voltar",this::back),new LinearLayout.LayoutParams(ui.dp(44),ui.dp(44)));row.addView(ui.line("Sua música",13,Ui.MUTED));content.addView(row);}
        if(api.loggedIn())quotaBanner();
        if(route.page.equals("search")){renderSearch();}
        else if(route.page.equals("home")){renderHome();}
        else if(!api.loggedIn()){signedOut();}
        else switch(route.page){case "library":renderLibrary();break;case "artist":renderArtist();break;case "album":case "playlist":case "liked":renderCollection();break;}
        ui.space(content,16);int y=route.y;scroll.post(()->scroll.scrollTo(0,y));
    }
    private void quotaBanner(){
        SpotifyRequestCoordinator.Block block=api.activeBlock();
        if(block==null)return;
        LinearLayout card=ui.column();ui.pad(card,14,12);ui.rounded(card,Ui.CARD,12);
        String headline=block.reason==SpotifyRequestCoordinator.Reason.QUOTA_EXCEEDED
            ?"Quota da API Spotify atingida":"Limite temporário da API Spotify";
        TextView title=ui.text(headline,14,Ui.TEXT);title.setTypeface(null,Typeface.BOLD);card.addView(title);
        ui.space(card,4);
        TextView detail=ui.text("",13,Ui.MUTED);card.addView(detail);
        ui.space(card,4);
        card.addView(ui.text("Reprodução pelo motor nativo e itens já carregados neste aparelho continuam ativos.",12,Ui.ACCENT_SOFT));
        ui.space(card,10);
        LinearLayout actions=ui.row();
        TextView switchId=ui.action("Trocar Client ID",host::login);ui.weight(actions,switchId);
        ui.space(actions,8);
        TextView indie=ui.action("IndieTonal",()->HubActivity.open(host,IndieActivity.class,""));ui.weight(actions,indie);
        card.addView(actions);
        if(api.canProbe(block)){
            ui.space(card,6);
            card.addView(ui.action("Testar liberação agora",()->api.getManual("me/playlists?limit=20",j->render(),e->render(),()->!closed)));
        }
        content.addView(card);ui.space(content,12);
        int ticket=generation;
        Runnable tick=new Runnable(){public void run(){
            if(closed||ticket!=generation)return;
            SpotifyRequestCoordinator.Block cur=api.activeBlock();
            if(cur==null){render();return;}
            long rem=cur.retryAfter<0?-1:api.remaining(cur);
            if(cur.retryAfter>=0&&rem<=0){render();return;}
            String text=SpotifyRequestCoordinator.message(cur.reason,rem,false);
            if(rem>0){String until=api.unlockClock(rem);if(!until.isEmpty())text+=" (previsto às "+until+")";}
            detail.setText(text);
            quotaHandler.postDelayed(this,1000);
        }};
        tick.run();
    }
    private void title(String text){content.addView(ui.title(text,27));ui.space(content,16);}
    private void heading(LinearLayout parent,String text){ui.space(parent,18);parent.addView(ui.title(text,21));ui.space(parent,10);}
    private TextView message(LinearLayout parent,String text){TextView v=ui.text(text,14,Ui.MUTED);ui.pad(v,0,12);parent.addView(v);return v;}
    private void signedOut(){title("Sua música no Tonal");message(content,"Entre para buscar músicas, explorar artistas e ouvir sua biblioteca Spotify.");content.addView(ui.action("Entrar com Spotify",host::login));}
    private void request(String path,Consumer<JSONObject> success,Consumer<String> failure){int ticket=generation;api.get(path,json->{if(!closed&&ticket==generation)success.accept(json);},error->{if(!closed&&ticket==generation)failure.accept(error);},()->!closed&&ticket==generation);}
    private void requestManual(String path,Consumer<JSONObject> success,Consumer<String> failure){int ticket=generation;api.getManual(path,json->{if(!closed&&ticket==generation)success.accept(json);},error->{if(!closed&&ticket==generation)failure.accept(error);},()->!closed&&ticket==generation);}
    private void problem(LinearLayout target,String error,Runnable retry){
        target.removeAllViews();message(target,error.contains("403")?"O Spotify não permitiu este acesso. Atualize a autorização da biblioteca em Conta.":error);
        target.addView(ui.action(error.contains("403")?"Atualizar autorização":"Tentar novamente",error.contains("403")?host::login:retry));
    }
    private LinearLayout section(String name){heading(content,name);LinearLayout group=ui.column();content.addView(group);return group;}
    private ImageView image(String url,int size,boolean circle){ImageView image=new ImageView(host);image.setScaleType(ImageView.ScaleType.CENTER_CROP);ui.rounded(image,Ui.CARD,circle?size/2:6);image.setLayoutParams(new LinearLayout.LayoutParams(ui.dp(size),ui.dp(size)));artwork.load(image,url);return image;}
    private LinearLayout item(String name,String detail,String img,String type,Runnable click){
        LinearLayout row=ui.row();ui.pad(row,0,7);row.setMinimumHeight(ui.dp(70));ImageView cover=image(img,54,type.equals("artist"));row.addView(cover);
        LinearLayout labels=ui.column();ui.pad(labels,12,0);labels.addView(ui.line(name,15,Ui.TEXT));TextView sub=ui.line(detail,12,Ui.MUTED);sub.setPadding(0,ui.dp(5),0,0);labels.addView(sub);ui.weight(row,labels);ui.clickable(row,click);return row;
    }
    private static String id(JSONObject item){return item.optString("id");}
    static String artists(JSONObject track){JSONArray list=track.optJSONArray("artists");StringJoiner names=new StringJoiner(", ");if(list!=null)for(int i=0;i<list.length();i++){JSONObject a=list.optJSONObject(i);if(a!=null)names.add(a.optString("name"));}return names.toString();}
    private static String genres(JSONObject artist){StringJoiner names=new StringJoiner(", ");for(Object value:MusicStore.values(MusicStore.array(artist,"genres")))names.add(String.valueOf(value));return names.toString();}
    private static String safe(JSONObject json,String key){String value=json.optString(key,"");return value.equals("null")?"":value;}
    private static String duration(int ms){return String.format(Locale.ROOT,"%d:%02d",ms/60000,(ms/1000)%60);}
    private void openEntity(JSONObject obj,String type){if(id(obj).isEmpty())return;open(new Route(type,id(obj),obj.optString("name"),Artwork.url(obj),""));}
    private void entityRow(LinearLayout parent,JSONObject obj,String type){
        String detail=type.equals("artist")?"Artista":type.equals("playlist")?"Playlist":"Álbum";
        String by=artists(obj);JSONObject owner=obj.optJSONObject("owner");if(type.equals("playlist")&&owner!=null)by=owner.optString("display_name");if(!by.isEmpty())detail+=" • "+by;
        LinearLayout row=item(obj.optString("name"),detail,Artwork.url(obj),type,()->openEntity(obj,type));
        // 0.20.0: album or playlist straight into the queue, up to the queue ceiling.
        if(type.equals("album")||type.equals("playlist"))row.addView(ui.icon("queue",(type.equals("album")?"Adicionar álbum à fila: ":"Adicionar playlist à fila: ")+obj.optString("name"),()->enqueueCollection(id(obj),type,obj.optString("name"))),new LinearLayout.LayoutParams(ui.dp(44),ui.dp(48)));
        parent.addView(row);
    }
    private String meId="";
    /** 0.20.0: loads a whole album or playlist and adds it to the queue; stops at PlaylistNative.queueMax() and tells how many entered. */
    @SuppressWarnings("unchecked")
    void enqueueCollection(String id,String type,String name){
        if(id.isEmpty())return;
        boolean album=type.equals("album");int max=PlaylistNative.queueMax();
        ArrayList<JSONObject> rows=new ArrayList<>();int[] total={-1};JSONObject[] context={null};
        host.notice("Carregando "+(album?"o álbum ":"a playlist ")+name+"…");
        Consumer<String> fail=e->{if(!closed)host.notice("Não foi possível adicionar à fila: "+e);};
        Consumer<JSONObject>[] page=new Consumer[1];
        page[0]=json->{
            if(closed)return;
            JSONObject group=json;
            if(album&&json.optJSONObject("tracks")!=null){context[0]=albumMetadata(json);group=json.optJSONObject("tracks");}
            if(total[0]<0)total[0]=group.optInt("total",-1);
            JSONArray items=group.optJSONArray("items");boolean cut=false;
            if(items!=null)for(int i=0;i<items.length();i++){
                JSONObject t=items.optJSONObject(i);if(t==null)continue;
                if(!album){JSONObject nested=t.optJSONObject("item");if(nested==null)nested=t.optJSONObject("track");t=nested;}
                if(t==null||t.optBoolean("is_local")||!t.optString("uri").startsWith("spotify:track:"))continue;
                if(rows.size()>=max){cut=true;break;}
                if(context[0]!=null&&!t.has("album"))MusicStore.put(t,"album",context[0]);
                rows.add(t);
            }
            String next=safe(group,"next");
            if(!next.isEmpty()&&rows.size()>=max)cut=true;
            if(!cut&&!next.isEmpty()){api.get(next,page[0],fail,()->!closed);return;}
            if(rows.isEmpty()){host.notice((album?"Este álbum":"Esta playlist")+" não tem músicas disponíveis.");return;}
            host.insertTracksInQueue(rows,MainActivity.QueuePlacement.ADDED,cut?Math.max(total[0],rows.size()+1):rows.size());
        };
        api.get(album?"albums/"+id:"playlists/"+id+"/items?limit=50",page[0],fail,()->!closed);
    }
    /** 0.20.0: share, export and owner actions (rename, visibility, delete) for the open album/playlist. */
    private void collectionMenu(JSONObject json){
        boolean album=route.page.equals("album");String id=route.id,page=route.page,name=json.optString("name",route.name);
        String image=Artwork.large(json).isEmpty()?route.image:Artwork.large(json);
        JSONObject owner=json.optJSONObject("owner");String ownerId=owner==null?"":owner.optString("id");
        boolean mine=!album&&!meId.isEmpty()&&meId.equals(ownerId),collaborative=json.optBoolean("collaborative");
        ArrayList<String> options=new ArrayList<>();ArrayList<Runnable> actions=new ArrayList<>();
        options.add(album?"Adicionar álbum à fila":"Adicionar playlist à fila");actions.add(()->enqueueCollection(id,page,name));
        String subtitle=album?"Álbum · "+artists(json):"Playlist"+(owner==null?"":" · de "+owner.optString("display_name"));
        options.add("Compartilhar link e cartão…");actions.add(()->SongShare.showCollection(host,album?"álbum":"playlist",name,subtitle,image,"https://open.spotify.com/"+page+"/"+id));
        if(mine||(!album&&collaborative)){options.add("Exportar TXT ou CSV…");actions.add(()->PlaylistExportDialog.show(host,api,"spotify:"+id));}
        if(mine){
            options.add("Editar nome e descrição…");actions.add(()->editPlaylist(id,json));
            // "public" na Web API = aparece no perfil e na busca; a playlist privada do app Spotify é outra
            // configuração, que a API não lê nem altera.
            boolean onProfile=json.optBoolean("public");
            options.add(onProfile?"Ocultar do perfil no Spotify":"Mostrar no perfil no Spotify");actions.add(()->setPublic(id,!onProfile));
            if(id.matches("[A-Za-z0-9]{22}")){options.add("Privacidade no app do Spotify…");actions.add(()->openInSpotify(id));}
            options.add("Excluir playlist…");actions.add(()->deletePlaylist(id,name));
        }
        new android.app.AlertDialog.Builder(host).setTitle(name).setItems(options.toArray(new String[0]),(d,i)->actions.get(i).run()).show();
    }
    private void editPlaylist(String id,JSONObject json){
        LinearLayout form=ui.column();ui.pad(form,20,8);
        EditText name=new EditText(host);name.setSingleLine();name.setHint("Nome");name.setText(json.optString("name",route.name));name.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(100)});name.setTag("playlist-edit-name");form.addView(name);
        String shownDescription=PlaylistNative.cleanDetails("",json.optString("description"))[2];
        EditText description=new EditText(host);description.setHint("Descrição (opcional)");description.setText(shownDescription);description.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(300)});description.setTag("playlist-edit-description");form.addView(description);
        new android.app.AlertDialog.Builder(host).setTitle("Editar playlist").setView(form).setNegativeButton("Cancelar",null).setPositiveButton("Salvar",(d,w)->{
            String[] clean=PlaylistNative.cleanDetails(name.getText().toString(),description.getText().toString());
            String n=clean[0],text=clean[1],before=PlaylistNative.cleanDetails(json.optString("name",route.name),shownDescription)[0];
            if(n.isEmpty()){host.notice("O nome da playlist não pode ficar vazio.");return;}
            JSONObject body=new JSONObject();
            if(!n.equals(before))MusicStore.put(body,"name",n);
            if(!text.equals(PlaylistNative.cleanDetails("",shownDescription)[1]))MusicStore.put(body,"description",text);
            if(body.length()==0){host.notice("Nada mudou na playlist.");return;}
            saveDetails(id,n,body);
        }).show();
    }
    /** Só os campos alterados. Se o Spotify recusar (HTTP 400) um pedido com a descrição, tenta salvar só o nome. */
    private void saveDetails(String id,String n,JSONObject body){
        Runnable renamed=()->{if(body.has("name")&&route.page.equals("playlist")&&route.id.equals(id)){route=new Route("playlist",id,n,route.image,"");render();}};
        api.mutate("PUT","playlists/"+id,body,r->{if(closed)return;host.notice("Playlist atualizada no Spotify.");renamed.run();},error->{
            if(closed)return;
            boolean rejected=error!=null&&error.startsWith("Spotify HTTP 400");
            if(rejected&&body.has("description")&&body.has("name")){
                JSONObject nameOnly=new JSONObject();MusicStore.put(nameOnly,"name",n);
                api.mutate("PUT","playlists/"+id,nameOnly,r->{if(closed)return;host.notice("Nome salvo. O Spotify recusou a nova descrição (HTTP 400).");renamed.run();},
                    retry->{if(!closed)host.notice("Não foi possível editar a playlist: "+retry);});
                return;
            }
            host.notice(rejected&&body.has("description")?"O Spotify recusou a nova descrição (HTTP 400).":"Não foi possível editar a playlist: "+error);
        });
    }
    /** "public" = aparece no perfil e na busca. O Spotify pode responder 200 e manter o valor antigo: relê antes de avisar. */
    private void setPublic(String id,boolean makePublic){
        JSONObject body=new JSONObject();MusicStore.put(body,"public",makePublic);
        host.notice(makePublic?"Mostrando a playlist no seu perfil…":"Ocultando a playlist do seu perfil…");
        api.mutate("PUT","playlists/"+id,body,r->api.getManual("playlists/"+id+"?fields=public",json->{
            if(closed)return;boolean now=json.optBoolean("public");
            host.notice(now==makePublic?(now?"A playlist agora aparece no seu perfil do Spotify.":"A playlist saiu do seu perfil do Spotify. Para torná-la privada, use o app do Spotify."):"O Spotify recebeu o pedido, mas a playlist continua "+(now?"no perfil":"fora do perfil")+". Tente pelo app do Spotify.");
            if(route.page.equals("playlist")&&route.id.equals(id))render();
        },error->{if(!closed)host.notice("Pedido enviado; não foi possível conferir o perfil: "+error);},()->!closed),error->{if(!closed)host.notice("Não foi possível mudar a exibição no perfil: "+error);});
    }
    // Playlist privada do app Spotify não existe na Web API: abre a playlist no app (ou no navegador).
    private void openInSpotify(String id){
        android.content.Intent app=new android.content.Intent(android.content.Intent.ACTION_VIEW,android.net.Uri.parse("spotify:playlist:"+id));
        try{host.startActivity(app);}
        catch(android.content.ActivityNotFoundException missing){
            try{host.startActivity(new android.content.Intent(android.content.Intent.ACTION_VIEW,android.net.Uri.parse("https://open.spotify.com/playlist/"+id)));}
            catch(android.content.ActivityNotFoundException none){host.notice("Nenhum app abre links do Spotify neste aparelho.");return;}
        }
        host.notice("No Spotify, abra o menu ⋯ da playlist para torná-la privada ou pública.");
    }
    private void deletePlaylist(String id,String name){
        new android.app.AlertDialog.Builder(host).setTitle("Excluir playlist?").setMessage("“"+name+"” sai da sua biblioteca Spotify. O Spotify permite recuperar playlists excluídas na página da conta.")
            .setNegativeButton("Cancelar",null).setPositiveButton("Excluir",(d,w)->api.mutate("DELETE","me/library?uris="+SpotifyClient.encode("spotify:playlist:"+id),null,r->{if(closed)return;host.notice("Playlist excluída da sua biblioteca.");if(route.page.equals("playlist")&&route.id.equals(id))back();},error->{if(!closed)host.notice("Não foi possível excluir a playlist: "+error);})).show();
    }
    private void song(LinearLayout parent,JSONObject track,ArrayList<JSONObject> queue,String context,int index,String fallbackImage){
        song(parent,track,queue,context,index,fallbackImage,false);
    }
    private void song(LinearLayout parent,JSONObject track,ArrayList<JSONObject> queue,String context,int index,String fallbackImage,boolean completeCatalog){
        if(track.optString("uri").isEmpty())return;
        String art=Artwork.url(track);if(art.isEmpty())art=fallbackImage;
        boolean available=!track.optBoolean("is_local")&&(!track.has("is_playable")||track.optBoolean("is_playable"));
        LinearLayout row=item(track.optString("name"),artists(track)+"  •  "+(available?duration(track.optInt("duration_ms")):"Indisponível"),art,"track",()->{if(collectionPager!=null&&collectionPager.items==queue&&collectionPager.incomplete()){collectionPager.playWhenComplete(track);return;}String ctxTitle=route!=null?route.name:"";if(!queue.isEmpty()&&(route.shaken||route.random||route.discovery||route.touched))host.playMix(queue,index,route.random,route.discovery,route.page.equals("album"),ctxTitle);else host.playTracks(queue,index,context,track,completeCatalog,ctxTitle);});
        if(!available)row.setAlpha(.45f);
        JSONObject stat=MusicStore.get(host).summary("track",MusicStore.key(MusicStore.spotifyTrack(track)));LinearLayout labels=(LinearLayout)row.getChildAt(1);TextView badge=ui.text(catalogStats(track,stat),12,Ui.ACCENT_SOFT);badge.setPadding(0,ui.dp(6),0,0);badge.setVisibility(badge.getText().length()>0?View.VISIBLE:View.GONE);statViews.add(badge);badges.put(badge,new JSONObject[]{track,stat});labels.addView(badge);ui.clickable(badge,()->MusicPanel.showStatistics(host,api,"track",MusicStore.key(MusicStore.spotifyTrack(track))));
        JSONObject saved=MusicStore.spotifyTrack(track);boolean liked=MusicStore.get(host).liked(saved);ImageButton heart=ui.favorite(liked,()->{});heart.setContentDescription((liked?"Remover das favoritas: ":"Favoritar: ")+track.optString("name"));heart.setOnClickListener(v->toggleFavorite(saved,heart));row.addView(heart,new LinearLayout.LayoutParams(ui.dp(44),ui.dp(48)));
        row.addView(ui.icon("more","Opções de "+track.optString("name"),()->trackMenu(track)),new LinearLayout.LayoutParams(ui.dp(44),ui.dp(48)));parent.addView(row);
    }
    private void toggleFavorite(JSONObject track,ImageButton heart){
        MusicStore store=MusicStore.get(host);boolean on=!store.liked(track);heart.setEnabled(false);
        api.mutate(on?"PUT":"DELETE","me/library?uris="+SpotifyClient.encode(track.optString("uri")),null,r->{if(closed)return;store.favorite(track,on);heart.setEnabled(true);heart.setContentDescription((on?"Remover das favoritas: ":"Favoritar: ")+track.optString("title"));heart.setImageDrawable(new Ui.Symbol(on?"heart_filled":"heart",on?Ui.BLUE:Ui.TEXT));},error->{if(closed)return;heart.setEnabled(true);host.notice(error+". Se faltar permissão, atualize a autorização da biblioteca.");});
    }
    private void followArtist(TextView button,String uri,String artist){
        final int ticket=generation;button.setEnabled(false);
        String containsPath="me/library/contains?uris="+SpotifyClient.encode(uri);
        if(api.isBlocked("GET",containsPath)&&!api.hasCached(containsPath)){
            followStyle(button,false,false);button.setEnabled(true);button.setOnClickListener(v->host.notice("Consulta de seguidores aguardando liberação da API Spotify."));return;
        }
        request(containsPath,json->{JSONArray values=json.optJSONArray("items");boolean on=values!=null&&values.optBoolean(0);followStyle(button,on,false);button.setEnabled(true);bindFollow(button,uri,artist,on,ticket);},error->{followStyle(button,false,false);button.setEnabled(true);button.setOnClickListener(v->host.notice("Não foi possível sincronizar os artistas seguidos. "+error));});
    }
    /** Toggle without re-querying: the confirmed state drives the next click. */
    private void bindFollow(TextView button,String uri,String artist,boolean on,int ticket){
        button.setOnClickListener(v->{button.setEnabled(false);button.setAlpha(.6f);api.mutate(on?"DELETE":"PUT","me/library?uris="+SpotifyClient.encode(uri),null,r->{if(closed||ticket!=generation)return;button.setEnabled(true);button.setAlpha(1f);followStyle(button,!on,true);bindFollow(button,uri,artist,!on,ticket);host.notice(on?"Você deixou de seguir "+artist+" no Spotify":"Você agora segue "+artist+" no Spotify");},error->{if(closed||ticket!=generation)return;button.setEnabled(true);button.setAlpha(1f);host.notice(error+". Se faltar permissão, atualize a autorização em Conta.");});});
    }
    /** Not following: filled accent pill "+ Seguir". Following: outlined pill "✓ Seguindo" in the accent color. */
    private void followStyle(TextView button,boolean on,boolean animate){
        android.graphics.drawable.GradientDrawable shape=new android.graphics.drawable.GradientDrawable();shape.setCornerRadius(ui.dp(22));
        if(on){shape.setColor(0x00000000);shape.setStroke(ui.dp(2),Ui.BLUE);button.setTextColor(Ui.BLUE);button.setText("✓  Seguindo");button.setContentDescription("Seguindo. Toque para deixar de seguir");}
        else{shape.setColor(Ui.BLUE);button.setTextColor(Ui.ON_ACCENT);button.setText("+  Seguir");button.setContentDescription("Seguir artista no Spotify");}
        button.setBackground(new android.graphics.drawable.RippleDrawable(android.content.res.ColorStateList.valueOf(0x335fffff),shape,null));button.setFocusable(true);
        if(animate&&android.animation.ValueAnimator.areAnimatorsEnabled()){button.setScaleX(.9f);button.setScaleY(.9f);button.animate().scaleX(1f).scaleY(1f).setDuration(180).start();}
    }
    private void collectionHeart(ImageButton heart,String uri,String title){
        final int ticket=generation;heart.setEnabled(false);
        String containsPath="me/library/contains?uris="+SpotifyClient.encode(uri);
        if(api.isBlocked("GET",containsPath)&&!api.hasCached(containsPath)){
            heart.setEnabled(true);heart.setOnClickListener(v->host.notice("Aguardando liberação da API Spotify para sincronizar Sua Biblioteca."));return;
        }
        request(containsPath,json->{JSONArray values=json.optJSONArray("items");boolean on=values!=null&&values.optBoolean(0);heart.setImageDrawable(new Ui.Symbol(on?"heart_filled":"heart",on?Ui.BLUE:Ui.TEXT));heart.setEnabled(true);heart.setOnClickListener(v->{heart.setEnabled(false);api.mutate(on?"DELETE":"PUT","me/library?uris="+SpotifyClient.encode(uri),null,r->{if(closed||ticket!=generation)return;heart.setEnabled(true);heart.setImageDrawable(new Ui.Symbol(on?"heart":"heart_filled",on?Ui.TEXT:Ui.BLUE));host.notice(on?"Removido de Sua Biblioteca":"Salvo em Sua Biblioteca");},error->{if(closed||ticket!=generation)return;heart.setEnabled(true);host.notice(error+". Se faltar permissão, atualize a autorização da biblioteca.");});});},error->{heart.setEnabled(true);heart.setOnClickListener(v->host.notice("Não foi possível sincronizar Sua Biblioteca. "+error));});
    }
    private void trackMenu(JSONObject track){
        ArrayList<String> options=new ArrayList<>();ArrayList<Runnable> actions=new ArrayList<>();
        options.add("Adicionar à fila");actions.add(()->host.insertInQueue(track,MainActivity.QueuePlacement.ADDED));
        options.add("Colocar como próxima da fila");actions.add(()->host.insertInQueue(track,MainActivity.QueuePlacement.NEXT));
        options.add("Colocar como última da fila");actions.add(()->host.insertInQueue(track,MainActivity.QueuePlacement.LAST));
        options.add("Favoritos, playlists e letras");actions.add(()->host.trackPersonalMenu(track));
        JSONObject album=track.optJSONObject("album");if(album!=null&&!id(album).isEmpty()){options.add("Abrir álbum");actions.add(()->openEntity(album,"album"));}
        JSONArray artists=track.optJSONArray("artists");if(artists!=null)for(int i=0;i<artists.length();i++){JSONObject a=artists.optJSONObject(i);if(a==null)continue;options.add("Artista: "+a.optString("name"));actions.add(()->openEntity(a,"artist"));}
        if(!options.isEmpty())new android.app.AlertDialog.Builder(host).setTitle(track.optString("name")).setItems(options.toArray(new String[0]),(d,i)->actions.get(i).run()).show();
    }
    private void chips(String[] labels,String[] values,String selected,Consumer<String> change){
        HorizontalScrollView h=new HorizontalScrollView(host);h.setHorizontalScrollBarEnabled(false);LinearLayout row=ui.row();
        for(int i=0;i<labels.length;i++){final String v=values[i];TextView chip=ui.pill(labels[i],selected.equals(v),()->change.accept(v));LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(-2,-2);p.rightMargin=ui.dp(8);row.addView(chip,p);}h.addView(row);content.addView(h);ui.space(content,12);
    }
    private void renderHome(){
        int hour=Calendar.getInstance().get(Calendar.HOUR_OF_DAY);title(hour<12?"Bom dia":hour<18?"Boa tarde":"Boa noite");
        if(!api.loggedIn()){signedOut();return;}
        LinearLayout shortcuts=ui.column();content.addView(shortcuts);ArrayList<JSONObject> quick=new ArrayList<>();quick.add(new JSONObject());quickTiles(shortcuts,quick);
        request("me/playlists?limit=20",j->{JSONArray list=j.optJSONArray("items");if(list!=null)for(int i=0;i<Math.min(5,list.length());i++){JSONObject p=list.optJSONObject(i);if(p!=null)quick.add(p);}quickTiles(shortcuts,quick);},e->{});
        LinearLayout recent=section("Álbuns tocados recentemente"),topAlbums=section("Seus álbuns mais ouvidos"),discovery=section("Novos álbuns para explorar"),saved=section("Seus álbuns");
        int ticket=generation;ArrayList<JSONObject> local=new ArrayList<>(),remote=new ArrayList<>(),serviceRecent=new ArrayList<>();
        Runnable drawRecent=()->{if(closed||ticket!=generation)return;ArrayList<JSONObject> combined=new ArrayList<>(local);Set<String> ids=new HashSet<>();for(JSONObject a:combined)ids.add(id(a));for(JSONObject a:serviceRecent)if(ids.add(id(a)))combined.add(a);albumStrip(recent,combined,12);};
        Runnable draw=()->{if(closed||ticket!=generation)return;ArrayList<JSONObject> combined=new ArrayList<>(local);Set<String> ids=new HashSet<>();for(JSONObject a:combined)ids.add(id(a));for(JSONObject a:remote)if(ids.add(id(a)))combined.add(a);saved.removeAllViews();for(JSONObject a:combined)entityRow(saved,a,"album");if(combined.isEmpty())message(saved,"Os álbuns ouvidos neste aparelho e os salvos na sua conta aparecem aqui.");};
        homeLocalRefresh=()->MusicStore.get(host).requestHomeAlbums(albums->{if(closed||ticket!=generation)return;local.clear();for(Object v:MusicStore.values(albums))local.add((JSONObject)v);drawRecent.run();ArrayList<JSONObject> ranked=new ArrayList<>(local);ranked.sort(Comparator.comparingLong((JSONObject a)->a.optLong("listenedMs")).reversed());albumStrip(topAlbums,ranked,8);if(MusicStore.get(host).homeHistoryError)message(topAlbums,"Histórico completo indisponível: mostrando apenas escutas recentes deste aparelho.");draw.run();});
        homeLocalRefresh.run();
        request("me/albums?limit=20",j->{for(Object v:MusicStore.values(MusicStore.array(j,"items"))){JSONObject album=((JSONObject)v).optJSONObject("album");if(album!=null)remote.add(album);}draw.run();},e->draw.run());
        request("me/player/recently-played?limit=50",j->{Set<String> ids=new HashSet<>();for(Object v:MusicStore.values(MusicStore.array(j,"items"))){JSONObject t=((JSONObject)v).optJSONObject("track");if(t==null)t=((JSONObject)v).optJSONObject("item");JSONObject a=t==null?null:t.optJSONObject("album");if(a!=null&&!id(a).isEmpty()&&ids.add(id(a)))serviceRecent.add(a);}drawRecent.run();},e->{});
        LinearLayout top=section("Seus artistas");
        Pager topPager=new Pager(top,"me/top/artists?limit=10&time_range=short_term","artist","",false,"");
        message(discovery,"Álbuns dos seus artistas que você ainda não ouviu neste aparelho.");
        request("me/top/artists?limit=10&time_range=short_term",j->{
            topPager.consume(j);
            Set<String> seen=new HashSet<>();ArrayList<JSONObject> suggestions=new ArrayList<>();
            JSONArray items=MusicStore.array(j,"items");
            for(int i=0;i<Math.min(2,items.length());i++){
                JSONObject artist=items.optJSONObject(i);if(artist==null)continue;
                String albumsPath="artists/"+id(artist)+"/albums?include_groups=album,single&limit=5";
                if(api.isBlocked("GET",albumsPath)&&!api.hasCached(albumsPath))continue;
                request(albumsPath,r->{for(Object value:MusicStore.values(MusicStore.array(r,"items"))){JSONObject album=(JSONObject)value;boolean heard=false;for(JSONObject a:local)if(id(a).equals(id(album))){heard=true;break;}if(!heard&&seen.add(id(album)))suggestions.add(album);}albumStrip(discovery,suggestions,12);},e->{});
            }
        },e->{
            topPager.showError(e);
            message(discovery,"As sugestões precisam de acesso ao catálogo Spotify.");
        });
    }
    private void albumStrip(LinearLayout target,List<JSONObject> albums,int limit){
        target.removeAllViews();HorizontalScrollView strip=new HorizontalScrollView(host);strip.setHorizontalScrollBarEnabled(false);LinearLayout cards=ui.row();strip.addView(cards);target.addView(strip);
        for(int i=0;i<Math.min(limit,albums.size());i++){JSONObject album=albums.get(i);LinearLayout card=ui.column();card.addView(image(Artwork.url(album),148,false));ui.space(card,8);TextView name=ui.text(album.optString("name"),14,Ui.TEXT);name.setMaxLines(2);name.setEllipsize(TextUtils.TruncateAt.END);card.addView(name);card.addView(ui.line(artists(album),12,Ui.MUTED));ui.clickable(card,()->openEntity(album,"album"));LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(ui.dp(148),-2);p.rightMargin=ui.dp(16);cards.addView(card,p);}
        if(albums.isEmpty())message(target,"Ainda sem álbuns disponíveis nesta seção.");
    }

    private void quickTiles(LinearLayout target,ArrayList<JSONObject> items){target.removeAllViews();LinearLayout row=null;for(int i=0;i<items.size();i++){if(i%2==0){row=ui.row();target.addView(row);}JSONObject obj=items.get(i);boolean liked=i==0;LinearLayout tile=ui.row();ui.rounded(tile,Ui.CARD,5);ImageView art=image(Artwork.url(obj),48,false);if(liked){ui.rounded(art,Ui.BLUE,0);art.setImageDrawable(new Ui.Symbol("heart",Ui.TEXT));art.setPadding(ui.dp(12),ui.dp(12),ui.dp(12),ui.dp(12));}tile.addView(art);TextView name=ui.text(liked?"Músicas Curtidas":obj.optString("name"),12,Ui.TEXT);name.setTypeface(null,Typeface.BOLD);name.setMaxLines(2);name.setEllipsize(TextUtils.TruncateAt.END);ui.pad(name,8,2);ui.weight(tile,name);ui.clickable(tile,()->{if(liked)open(new Route("liked","","Músicas Curtidas","",""));else openEntity(obj,"playlist");});LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(0,ui.dp(56),1);p.setMargins(0,0,ui.dp(i%2==0?8:0),ui.dp(8));row.addView(tile,p);}if(items.size()%2==1)row.addView(new View(host),new LinearLayout.LayoutParams(0,1,1));}
    private void renderSearch(){
        title("Buscar");LinearLayout input=ui.row();ui.rounded(input,Ui.CARD,24);ImageButton submit=ui.icon("search","Pesquisar",()->{});
        EditText query=new EditText(host);query.setTextColor(Ui.TEXT);query.setHintTextColor(Ui.MUTED);query.setTextSize(15);query.setHint("O que você quer ouvir?");query.setSingleLine(true);query.setBackgroundColor(0x00000000);query.setPadding(ui.dp(16),ui.dp(10),0,ui.dp(10));query.setImeOptions(EditorInfo.IME_ACTION_SEARCH);query.setText(route.query);
        Runnable execute=()->{String q=query.getText().toString().trim();if(q.isEmpty())return;MusicStore.get(host).rememberSearch(q);((InputMethodManager)host.getSystemService(Context.INPUT_METHOD_SERVICE)).hideSoftInputFromWindow(query.getWindowToken(),0);route=new Route("search","","","",q);render();};
        submit.setOnClickListener(v->execute.run());query.setOnEditorActionListener((v,action,event)->{if(action==EditorInfo.IME_ACTION_SEARCH||(event!=null&&event.getKeyCode()==KeyEvent.KEYCODE_ENTER)){execute.run();return true;}return false;});ui.weight(input,query);input.addView(submit,new LinearLayout.LayoutParams(ui.dp(48),ui.dp(48)));content.addView(input);ui.space(content,16);
        chips(FILTERS,TYPES,route.filter,v->{route.filter=v;route.y=0;render();});
        if(!route.query.isEmpty()){String literal=route.query;content.addView(ui.action("Explorar “"+literal+"” no IndieTonal",()->HubActivity.open(host,IndieActivity.class,literal)));message(content,"Outras fontes e shows ao vivo • a consulta digitada será aberta no outro player.");}
        if(route.query.isEmpty()){MusicStore journal=MusicStore.get(host);JSONArray recent=journal.searches();if(recent.length()>0){LinearLayout head=ui.row();ui.weight(head,ui.title("Buscas recentes",20));head.addView(ui.icon("trash","Limpar histórico de buscas",()->{journal.forgetSearch("");render();}));content.addView(head);for(Object value:MusicStore.values(recent)){String text=String.valueOf(value);LinearLayout row=ui.row();row.addView(ui.icon("history","Repetir busca: "+text,()->{query.setText(text);execute.run();}));TextView label=ui.line(text,16,Ui.TEXT);ui.clickable(label,()->{query.setText(text);execute.run();});ui.weight(row,label);row.addView(ui.icon("close","Remover busca: "+text,()->{journal.forgetSearch(text);render();}));content.addView(row);}}}
        if(!api.loggedIn()){signedOut();return;}if(route.query.isEmpty()){message(content,"Encontre músicas, artistas, álbuns e playlists no Spotify.");return;}
        String type=route.filter.equals("all")?"track,artist,album,playlist":route.filter;
        String path="search?type="+type+"&limit=10&q="+SpotifyClient.encode(route.query);
        if(!route.filter.equals("all")){LinearLayout group=ui.column();content.addView(group);new Pager(group,path,route.filter,"",true,"").load();return;}
        LinearLayout all=ui.column();content.addView(all);message(all,"Buscando…");request(path,json->{all.removeAllViews();int count=0;for(int k=1;k<TYPES.length;k++){String kind=TYPES[k];JSONObject group=json.optJSONObject(kind+"s");JSONArray list=group==null?null:group.optJSONArray("items");if(list==null||list.length()==0)continue;heading(all,FILTERS[k]);ArrayList<JSONObject> tracks=new ArrayList<>();for(int i=0;i<list.length();i++){JSONObject item=list.optJSONObject(i);if(item!=null)tracks.add(item);}for(int i=0;i<Math.min(4,tracks.size());i++){JSONObject item=tracks.get(i);if(kind.equals("track"))song(all,item,tracks,"",i,"");else entityRow(all,item,kind);count++;}all.addView(ui.action("Ver "+FILTERS[k].toLowerCase(new Locale("pt","BR")),()->{route.filter=kind;route.y=0;render();}));}if(count==0)message(all,"Nenhum resultado para “"+route.query+"”. Tente outro nome.");},e->problem(all,e,this::render));
    }
    private void renderLibrary(){
        content.addView(ui.action("Criar playlist…",host::createPlaylist));
        title("Sua Biblioteca");chips(new String[]{"Playlists","Álbuns","Artistas"},new String[]{"playlist","album","artist"},route.filter,v->{route.filter=v;route.y=0;render();});
        content.addView(item("Músicas Curtidas","Playlist • Sua coleção","","album",()->open(new Route("liked","","Músicas Curtidas","",""))));
        LinearLayout list=ui.column();content.addView(list);
        String endpoint=route.filter.equals("album")?"me/albums?limit=20":route.filter.equals("artist")?"me/following?type=artist&limit=20":"me/playlists?limit=20";
        new Pager(list,endpoint,route.filter,route.filter.equals("album")?"album":"",false,"").load();
    }
    private static String statsText(JSONObject s){return String.format(new Locale("pt","BR"),"%d escutas · %.1f min · %d músicas",s.optInt("plays"),s.optLong("ms")/60000.,s.optInt("tracks"));}
    private void statsToggle(String kind,String value){LinearLayout row=ui.row();TextView label=ui.text("Suas escutas neste aparelho",13,Ui.MUTED);ui.weight(row,label);ImageButton toggle=ui.icon("chart","Mostrar ou ocultar estatísticas",()->{showStats=!showStats;MusicStore.put(MusicStore.get(host).data,"inlineStats",showStats);MusicStore.get(host).save();for(View v:statViews)v.setVisibility(showStats?View.VISIBLE:View.GONE);});row.addView(toggle);content.addView(row);JSONObject stats=MusicStore.get(host).summary(kind,value);TextView summary=ui.text(statsText(stats),15,Ui.ACCENT_SOFT);ui.pad(summary,12,12);ui.rounded(summary,0xff1d303c,12);summary.setVisibility(showStats?View.VISIBLE:View.GONE);summary.setTag(value);ui.clickable(summary,()->MusicPanel.showStatistics(host,api,kind,String.valueOf(summary.getTag())));statViews.add(summary);if(kind.equals("album"))albumSummary=summary;content.addView(summary);}
    private void requestArtistStats(){
        if(route.statsRequested)return;route.statsRequested=true;Route target=route;
        PlayCounts.get().artist(route.id,result->{if(closed||route!=target||!route.page.equals("artist"))return;route.stats=result==null?new JSONObject():result;route.y=scroll==null?route.y:scroll.getScrollY();render();});
    }
    private static String count(long value){return String.format(new Locale("pt","BR"),"%,d",value);}
    private String catalogStats(JSONObject track,JSONObject local){
        long plays=TrackSort.plays(track,MusicStore.get(host));if(plays<0&&route.stats!=null)plays=MusicStore.object(route.stats,"playCounts").optLong(track.optString("uri"),-1);
        ArrayList<String> parts=new ArrayList<>();if(plays>=0)parts.add(PlayCounts.compact(plays)+(track.optString("source").equals("Audius")?" plays no Audius":" plays"));else if(track.has("popularity")&&track.optInt("popularity",-1)>=0)parts.add("Popularidade "+track.optInt("popularity")+"/100");if(showStats)parts.add(statsText(local));return String.join(" • ",parts);
    }
    private void renderArtist(){
        ImageView photo=image(route.image,208,true);LinearLayout hero=ui.column();hero.setGravity(Gravity.CENTER_HORIZONTAL);hero.addView(photo);ui.space(hero,20);TextView name=ui.title(route.name,30);name.setGravity(Gravity.CENTER);hero.addView(name,new LinearLayout.LayoutParams(-1,-2));TextView description=ui.text("ARTISTA · SPOTIFY",12,Ui.MUTED);description.setGravity(Gravity.CENTER);hero.addView(description);ui.space(hero,10);TextView genres=ui.text("",14,Ui.ACCENT_SOFT);genres.setGravity(Gravity.CENTER);hero.addView(genres);ui.space(hero,6);TextView follow=ui.text("Seguir",15,Ui.TEXT);follow.setGravity(Gravity.CENTER);follow.setTypeface(null,Typeface.BOLD);followStyle(follow,false,false);hero.addView(follow,new LinearLayout.LayoutParams(ui.dp(148),ui.dp(44)));content.addView(hero);followArtist(follow,"spotify:artist:"+route.id,route.name);requestArtistStats();
        request("artists/"+route.id,json->{String url=Artwork.large(json);if(!url.isEmpty())artwork.load(photo,url);JSONObject followers=json.optJSONObject("followers");String popularity=json.has("popularity")?" · Popularidade "+json.optInt("popularity")+"/100":"";long followed=followers!=null?followers.optLong("total"):route.stats==null?-1:route.stats.optLong("followers",-1);String monthly=route.stats!=null&&route.stats.optLong("monthlyListeners",-1)>=0?" · "+count(route.stats.optLong("monthlyListeners"))+" ouvintes mensais":"";String rank=route.stats!=null&&route.stats.optLong("worldRank",0)>0?" · #"+route.stats.optLong("worldRank")+" no mundo em ouvintes mensais":"";description.setText(followed>=0?"ARTISTA · "+count(followed)+" seguidores"+monthly+rank+popularity:"ARTISTA · SPOTIFY"+monthly+rank+popularity);StringJoiner tags=new StringJoiner("  ·  ");JSONArray list=MusicStore.array(json,"genres");for(int i=0;i<Math.min(4,list.length());i++)tags.add(list.optString(i));genres.setText(tags.toString());},e->{});
        statsToggle("artist",route.name);
        LinearLayout tracks=section("Músicas");String q="artist:\""+route.name.replace("\"","")+"\"";
        Pager songs=new Pager(tracks,"search?type=track&limit=10&q="+SpotifyClient.encode(q),"track","",true,"");songs.artistId=route.id;songs.load();
        // Load only the selected discography tab on demand instead of bursting all 3 categories at once.
        LinearLayout discography=section("Discografia");
        String[] groupLabels={"Álbuns","Singles e EPs","Coletâneas"};
        String[] groupValues={"album","single","compilation"};
        LinearLayout chipHolder=ui.column();discography.addView(chipHolder);
        LinearLayout releaseList=ui.column();discography.addView(releaseList);
        Runnable[] showGroup=new Runnable[1];
        showGroup[0]=()->{
            chipHolder.removeAllViews();
            HorizontalScrollView h=new HorizontalScrollView(host);h.setHorizontalScrollBarEnabled(false);LinearLayout row=ui.row();
            for(int i=0;i<groupLabels.length;i++){
                final String v=groupValues[i];
                TextView chip=ui.pill(groupLabels[i],route.artistGroup.equals(v),()->{route.artistGroup=v;showGroup[0].run();});
                LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(-2,-2);p.rightMargin=ui.dp(8);row.addView(chip,p);
            }
            h.addView(row);chipHolder.addView(h);ui.space(chipHolder,10);
            releaseList.removeAllViews();
            new Pager(releaseList,"artists/"+route.id+"/albums?include_groups="+route.artistGroup+"&limit=10","album","",false,"").load();
        };
        showGroup[0].run();
    }
    private void chooseSort(Pager pager,String mode){
        if(route.sort.equals(mode)&&!mode.equals("original"))route.sortDescending=!route.sortDescending;else{route.sort=mode;route.sortDescending=TrackSort.defaultDescending(mode);}
        route.shaken=false;route.touched=!mode.equals("original")||route.random||route.discovery;host.cancelMix();
        String chosen=route.sort;boolean descending=route.sortDescending;Route target=route;int ticket=generation;
        if(pager.sortButton!=null){pager.sortButton.setText("↕  Ordenar: "+TrackSort.label(chosen,descending));ui.rounded(pager.sortButton,chosen.equals("original")?Ui.CARD:Ui.TEXT,24);pager.sortButton.setTextColor(chosen.equals("original")?Ui.TEXT:Ui.BG);}
        if(mode.equals("albumFavorites"))host.notice("O Spotify não informa o total de favoritos dos álbuns; itens sem dado ficam no fim.");
        // Sorting a collection that is playing now also reorders the upcoming queue.
        // 0.22.0: a ordenação usa a coleção inteira (até Pager.FULL_MAX), não só as páginas exibidas.
        Runnable apply=()->{
            boolean playing=false;for(JSONObject track:pager.original)if(host.isCurrentTrack(track.optString("uri"))){playing=true;break;}
            boolean applyQueue=playing;
            TrackSort.whenReady(api,pager.original,mode,()->!closed&&ticket==generation&&route==target,()->{pager.refreshRows();if(applyQueue&&!chosen.equals("original"))host.sortQueue(chosen,descending);},host::notice);
        };
        if(chosen.equals("original"))apply.run();else pager.loadAll(apply);
    }
    static JSONObject albumMetadata(JSONObject full){JSONObject small=new JSONObject();for(String key:new String[]{"id","name","images","artists","release_date","total_tracks"})if(full.has(key))MusicStore.put(small,key,full.opt(key));return small;}
    private void renderCollection(){
        LinearLayout hero=ui.column();hero.setGravity(Gravity.CENTER_HORIZONTAL);ImageView cover=image(route.image,216,false);hero.addView(cover);ui.space(hero,20);TextView kind=ui.text(route.page.equals("liked")?"SUA COLEÇÃO":route.page.equals("album")?"ÁLBUM":"PLAYLIST",11,Ui.ACCENT_SOFT);kind.setGravity(Gravity.CENTER);hero.addView(kind);ui.space(hero,6);TextView albumTitle=ui.title(route.name,26);albumTitle.setGravity(Gravity.CENTER);albumTitle.setMaxLines(4);hero.addView(albumTitle,new LinearLayout.LayoutParams(-1,-2));LinearLayout meta=ui.column();ui.space(meta,8);TextView info=ui.text("Carregando detalhes…",14,Ui.MUTED);info.setGravity(Gravity.CENTER);meta.addView(info);
        String context=route.page.equals("liked")?"":"spotify:"+route.page+":"+route.id;
        ImageButton play=ui.icon("play","Reproduzir álbum",()->{});play.setImageDrawable(new Ui.Symbol("play",Ui.ON_ACCENT));ui.rounded(play,Ui.BLUE,28);LinearLayout actions=ui.row();actions.setGravity(Gravity.CENTER);actions.addView(play,new LinearLayout.LayoutParams(ui.dp(56),ui.dp(56)));
        if(!route.page.equals("liked")){ImageButton saved=ui.favorite(false,()->{});saved.setContentDescription("Favoritar "+route.name+" em Sua Biblioteca Spotify");actions.addView(saved,new LinearLayout.LayoutParams(ui.dp(52),ui.dp(52)));collectionHeart(saved,"spotify:"+route.page+":"+route.id,route.name);}
        ImageButton enqueue=ui.icon("queue",route.page.equals("album")?"Adicionar álbum à fila":"Adicionar playlist à fila",()->{});actions.addView(enqueue,new LinearLayout.LayoutParams(ui.dp(52),ui.dp(52)));
        JSONObject[] collectionInfo={new JSONObject()};
        if(!route.page.equals("liked")){ImageButton more=ui.icon("more","Mais opções de "+route.name,()->collectionMenu(collectionInfo[0]));more.setTag("collection-more");actions.addView(more,new LinearLayout.LayoutParams(ui.dp(52),ui.dp(52)));}
        if(route.page.equals("playlist")&&meId.isEmpty())api.get("me",j->meId=j.optString("id"),e->{},()->!closed);meta.addView(actions);hero.addView(meta,new LinearLayout.LayoutParams(-1,-2));content.addView(hero);
        if(route.page.equals("album"))statsToggle("album",route.name+"|");
        LinearLayout list=ui.column();
        boolean albumRoute=route.page.equals("album");
        String endpoint=route.page.equals("liked")?"me/tracks?limit=50":albumRoute?"":"playlists/"+route.id+"/items?limit=50";
        Pager pager=new Pager(list,endpoint,"track",route.page.equals("liked")?"track":route.page.equals("playlist")?"item":"",false,context);collectionPager=pager;pager.fallbackImage=route.image;enqueue.setOnClickListener(v->pager.enqueueAll());if(albumRoute){pager.albumContext=new JSONObject();MusicStore.put(pager.albumContext,"id",route.id);MusicStore.put(pager.albumContext,"name",route.name);MusicStore.put(pager.albumContext,"images",new JSONArray().put(new JSONObject()));MusicStore.put(MusicStore.array(pager.albumContext,"images").optJSONObject(0),"url",route.image);}play.setOnClickListener(v->pager.play());
        ImageButton shake=ui.icon("shake","Shake: sortear ordem; segure para restaurar",()->{route.touched=true;host.cancelMix();route.sort="original";route.sortDescending=false;route.shaken=true;route.shakeSeed=new java.security.SecureRandom().nextInt();pager.applyModes();});ImageButton random=ui.icon("random","Reprodução aleatória",()->{route.touched=true;host.cancelMix();route.random=!route.random;pager.applyModes();});ImageButton discover=ui.icon("discover","Descoberta 2+1: uma música externa a cada duas",()->{route.touched=true;host.cancelMix();route.discovery=!route.discovery;pager.applyModes();});
        shake.setOnLongClickListener(v->{route.shaken=false;route.touched=true;host.cancelMix();pager.applyModes();return true;});
        pager.modeButtons=new ImageButton[]{shake,random,discover};for(ImageButton button:pager.modeButtons)actions.addView(button,new LinearLayout.LayoutParams(ui.dp(52),ui.dp(52)));LinearLayout sortRow=ui.row();sortRow.setGravity(Gravity.CENTER_VERTICAL);TextView sort=ui.pill("↕  Ordenar: "+TrackSort.label(route.sort,route.sortDescending),!route.sort.equals("original"),()->{});sort.setContentDescription("Ordenar músicas");sort.setOnClickListener(v->TrackSort.choose(host,"Ordenar músicas",route.sort,route.sortDescending,TrackSort.MODES,mode->chooseSort(pager,mode)));sortRow.addView(sort);pager.sortButton=sort;ui.space(content,8);content.addView(sortRow);heading(content,"Músicas");content.addView(list);
        if(!albumRoute)pager.load();
        if(!route.page.equals("liked")){
            if(albumRoute)pager.beginExternalLoad();
            String metaPath=albumRoute?"albums/"+route.id:"playlists/"+route.id+"?fields=id,name,description,images,owner(display_name,id),followers(total),public,collaborative";
            Consumer<String> metaError=e->{
                if(albumRoute){pager.failExternal(e,()->render());info.setText(route.name);}
            };
            request(metaPath,json->{
                collectionInfo[0]=json;
                String img=Artwork.large(json);
                if(!img.isEmpty()){artwork.load(cover,img);pager.fallbackImage=img;}
                if(albumRoute){
                    pager.albumContext=albumMetadata(json);
                    JSONObject embeddedTracks=json.optJSONObject("tracks");
                    if(embeddedTracks!=null)pager.consume(embeddedTracks);
                    else{pager.next="albums/"+route.id+"/tracks?limit=50";pager.busy=false;pager.load();}
                    for(JSONObject track:pager.items){MusicStore.put(track,"album",pager.albumContext);MusicStore.get(host).remember(MusicStore.spotifyTrack(track));}
                }
                String description=artists(json);
                if(route.page.equals("playlist")){JSONObject owner=json.optJSONObject("owner");description=owner==null?"Playlist":owner.optString("display_name");}
                else{String date=json.optString("release_date","");if(date.matches("[0-9]{4}-[0-9]{2}-[0-9]{2}"))try{date=new java.text.SimpleDateFormat("d 'de' MMMM 'de' yyyy",new Locale("pt","BR")).format(new java.text.SimpleDateFormat("yyyy-MM-dd",Locale.ROOT).parse(date));}catch(Exception ignored){}description+="\n"+date+" · "+json.optInt("total_tracks",pager.items.size())+" músicas";}
                if(route.page.equals("playlist")){JSONObject followers=json.optJSONObject("followers");if(followers!=null)description+=String.format(new Locale("pt","BR"),"\n%,d seguidores",followers.optLong("total"));}
                if(json.has("popularity"))description+="\nPopularidade "+json.optInt("popularity")+"/100";
                info.setText(description);
                if(albumRoute&&albumSummary!=null){albumSummary.setTag(artists(json)+"|"+route.name);albumSummary.setText(statsText(MusicStore.get(host).summary("album",artists(json)+"|"+route.name)));}
                JSONArray artists=json.optJSONArray("artists");if(artists!=null&&artists.length()>0){JSONObject a=artists.optJSONObject(0);if(a!=null){info.setTextColor(Ui.BLUE);info.setOnClickListener(v->openEntity(a,"artist"));}}
            },metaError);
        }
    }
    /** One pager owns one section and one monotonically growing playback queue. */
    // 0.22.1: a coleção desta tela; Shake, Aleatório, Descoberta e o toque numa música esperam a seleção inteira.
    private Pager collectionPager;
    private final class Pager {
        final LinearLayout target;final String kind,wrapper,context;final boolean search;
        final ArrayList<JSONObject> items=new ArrayList<>();final Set<String> seen=new HashSet<>();
        String next,artistId="",fallbackImage="";JSONObject albumContext;TextView sortButton;boolean busy,queueLoading;int sourceOffset;TextView control;ImageButton[] modeButtons;int visibleLimit=100,total=-1;final ArrayList<JSONObject> original=new ArrayList<>();boolean capped;
        // Coleções (playlist, álbum, curtidas) guardam até FULL_MAX faixas para ordenar/filtrar por inteiro.
        // Tocar e enfileirar continuam no teto da fila (500, PlaylistNative.queueMax()).
        static final int FULL_MAX=10000;Runnable fullLoad;
        void loadAll(Runnable then){if(next.isEmpty()||capped){then.run();return;}Runnable before=fullLoad;fullLoad=before==null?then:()->{before.run();then.run();};if(!busy)load();else progress();}
        /** Modes on and pages still missing: Shake/Random/Discovery would only see part of the collection. */
        boolean incomplete(){return modeButtons!=null&&!next.isEmpty()&&!capped&&(route.shaken||route.random||route.discovery||route.touched);}
        void applyModes(){if(!incomplete()){refreshRows();return;}icons();loadAll(()->{});}
        void playWhenComplete(JSONObject track){String uri=track==null?"":track.optString("uri");host.notice("Carregando a seleção inteira para aplicar os modos; a música começa em seguida.");
            loadAll(()->{if(items.isEmpty())return;int at=0;if(!uri.isEmpty()){for(int i=0;i<items.size();i++)if(uri.equals(items.get(i).optString("uri"))){at=i;break;}}else if(route.random)at=new java.security.SecureRandom().nextInt(items.size());host.playMix(items,at,route.random,route.discovery,route.page.equals("album"),route.name);});}
        private void icons(){if(modeButtons==null)return;boolean[] active={route.shaken,route.random,route.discovery};String[] names={"shake","random","discover"};for(int i=0;i<3;i++){modeButtons[i].setImageDrawable(new Ui.Symbol(names[i],active[i]?Ui.BLUE:Ui.TEXT));modeButtons[i].setSelected(active[i]);}}
        void progress(){if(control!=null)target.removeView(control);int whole=total>0?Math.min(total,FULL_MAX):0;control=message(target,"Carregando a seleção inteira: "+original.size()+(whole>0?" de "+whole+" músicas ("+Math.min(100,original.size()*100/whole)+"%)":" músicas")+"…");}
        private boolean wantsAll(){return fullLoad!=null||queueLoading||route.shaken||route.random||route.discovery||route.touched;}
        void play(){if(incomplete()){playWhenComplete(null);return;}if(busy){host.notice("Carregando a seleção…");return;}if(!items.isEmpty()){if(route.shaken||route.random||route.discovery||route.touched)host.playMix(items,route.random?new java.security.SecureRandom().nextInt(items.size()):0,route.random,route.discovery,route.page.equals("album"),route.name);else host.playTracks(items,0,context,items.get(0),!capped&&next.isEmpty(),route.name);}else host.notice("Aguarde as músicas carregarem.");}
        void enqueueAll(){
            if(queueLoading)return;
            queueLoading=true;
            if(!next.isEmpty()&&!capped&&original.size()<PlaylistNative.queueMax()){host.notice(route.page.equals("album")?"Carregando as músicas do álbum…":"Carregando as músicas da playlist…");if(!busy)load();return;}
            queueLoading=false;
            if(original.isEmpty())host.notice(route.page.equals("album")?"Este álbum não tem músicas disponíveis.":"Esta playlist não tem músicas disponíveis.");
            else host.insertTracksInQueue(queueWindow(),MainActivity.QueuePlacement.ADDED,sourceTotal());
        }
        int sourceTotal(){return capped||!next.isEmpty()?Math.max(total,original.size()+1):original.size();}
        private void sortItems(){items.addAll(TrackSort.sorted(original,t->t,route.sort,route.sortDescending,MusicStore.get(host)));}
        // Só o que cabe na fila vai para ela; a coleção inteira fica para ordenar e mostrar.
        ArrayList<JSONObject> queueWindow(){return new ArrayList<>(original.subList(0,Math.min(original.size(),PlaylistNative.queueMax())));}
        void refreshRows(){if(modeButtons==null)return;items.clear();if(route.shaken){for(int i:ListeningMixNative.order(original.size(),route.shakeSeed))items.add(original.get(i));}else sortItems();target.removeAllViews();icons();
            if(route.shaken||route.random||route.discovery||route.touched){message(target,"Ordem temporária • Reproduzir aplica os modos selecionados. A playlist salva permanece na ordem original."+(capped?" Ordenação limitada às primeiras "+FULL_MAX+" músicas.":"")+(items.size()>PlaylistNative.queueMax()?" A fila recebe até "+PlaylistNative.queueMax()+" músicas a partir da escolhida.":""));}
            for(int i=0;i<Math.min(visibleLimit,items.size());i++)song(target,items.get(i),items,context,i,fallbackImage,!capped&&next.isEmpty());if(items.size()>visibleLimit)target.addView(ui.action("Mostrar mais músicas",()->{visibleLimit+=100;refreshRows();}));
            if(!next.isEmpty()&&!capped){control=ui.action("Carregar mais",this::load);target.addView(control);if(wantsAll())load();}}

        Pager(LinearLayout target,String url,String kind,String wrapper,boolean search,String context){this.target=target;next=url;this.kind=kind;this.wrapper=wrapper;this.search=search;this.context=context;}
        Runnable settled;
        void settle(){Runnable done=settled;settled=null;if(done!=null)done.run();}
        void beginExternalLoad(){busy=true;if(modeButtons!=null&&fullLoad!=null){progress();return;}if(control!=null)target.removeView(control);control=message(target,"Carregando…");}
        void failExternal(String error,Runnable retry){
            busy=false;queueLoading=false;if(fullLoad!=null){fullLoad=null;host.notice("A ordenação precisa da seleção inteira; o carregamento parou. Tente de novo.");}if(control!=null)target.removeView(control);
            control=ui.action(error.contains("403")?"Atualizar autorização da biblioteca":error+" • Tentar novamente",error.contains("403")?host::login:retry);
            target.addView(control);settle();
        }
        void consume(JSONObject json){
            busy=false;if(control!=null)target.removeView(control);
            JSONObject group=search?json.optJSONObject(kind+"s"):kind.equals("artist")&&json.optJSONObject("artists")!=null?json.optJSONObject("artists"):json;
            JSONArray array=group==null?null:group.optJSONArray("items");
            if(group!=null&&total<0)total=group.optInt("total",-1);
            if(array!=null)for(int i=0;i<array.length();i++){int sourceIndex=sourceOffset++;JSONObject item=array.optJSONObject(i);if(item==null)continue;if(modeButtons!=null&&original.size()>=FULL_MAX){capped=true;break;}if(!wrapper.isEmpty()){JSONObject nested=item.optJSONObject(wrapper);if(nested==null&&kind.equals("track"))nested=item.optJSONObject("track");if(nested==null)nested=item.optJSONObject("item");if(nested==null)continue;item=nested;}if(!artistId.isEmpty()&&!hasArtist(item,artistId))continue;if(albumContext!=null&&!item.has("album"))MusicStore.put(item,"album",albumContext);String key=item.optString("uri",item.optString("id"));if((context.isEmpty()||!kind.equals("track"))&&!seen.add(key))continue;if(!context.isEmpty())try{item.put("_contextIndex",sourceIndex);}catch(JSONException ignored){}if(modeButtons!=null)slim(item);int index=items.size();items.add(item);if(modeButtons!=null)original.add(item);if(kind.equals("track"))song(target,item,items,context,index,fallbackImage);else entityRow(target,item,kind);}
            next=group==null?"":safe(group,"next");
            if(kind.equals("track")){if(route.page.equals("album"))PlayCounts.get().requestAlbums(Collections.singleton(route.id));else PlayCounts.get().requestAlbums(PlayCounts.albumIds(items));}
            if(modeButtons!=null){capped=capped||(original.size()>=FULL_MAX&&!next.isEmpty());boolean queueFull=queueLoading&&fullLoad==null&&original.size()>=PlaylistNative.queueMax()&&!(route.shaken||route.random||route.discovery||route.touched);if(!capped&&!next.isEmpty()&&!queueFull&&wantsAll()){if(fullLoad!=null)progress();load();return;}refreshRows();if(queueLoading){queueLoading=false;host.insertTracksInQueue(queueWindow(),MainActivity.QueuePlacement.ADDED,sourceTotal());}if(fullLoad!=null){Runnable then=fullLoad;fullLoad=null;then.run();}return;}
            if(items.isEmpty())message(target,"Nenhum item disponível.");
            if(!next.isEmpty()){control=ui.action("Carregar mais",this::load);target.addView(control);}
            settle();
        }
        void showError(String error){failExternal(error,this::loadManual);}
        void load(){load(false);}
        void loadManual(){load(true);}
        private void load(boolean manual){
            if(busy||next.isEmpty())return;
            beginExternalLoad();String path=next;
            if(manual)requestManual(path,this::consume,this::showError);
            else request(path,this::consume,this::showError);
        }
    }
    // Campos grandes que a tela não usa (países de venda, links) saem da cópia guardada: 10.000 faixas
    // precisam caber na memória sem pesar no player.
    private static void slim(JSONObject track){
        for(String key:new String[]{"available_markets","external_urls","href","preview_url"})track.remove(key);
        JSONObject album=track.optJSONObject("album");
        if(album!=null)for(String key:new String[]{"available_markets","external_urls","href"})album.remove(key);
        JSONArray artists=track.optJSONArray("artists");
        if(artists!=null)for(int i=0;i<artists.length();i++){JSONObject a=artists.optJSONObject(i);if(a!=null){a.remove("external_urls");a.remove("href");}}
    }
    private static boolean hasArtist(JSONObject track,String id){JSONArray list=track.optJSONArray("artists");if(list!=null)for(int i=0;i<list.length();i++){JSONObject a=list.optJSONObject(i);if(a!=null&&id.equals(a.optString("id")))return true;}return false;}
}
