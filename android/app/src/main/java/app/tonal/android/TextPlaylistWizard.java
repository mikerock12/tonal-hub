package app.tonal.android;

import android.app.*;
import android.content.*;
import android.graphics.*;
import android.net.Uri;
import android.os.*;
import android.text.InputFilter;
import android.util.Base64;
import android.view.View;
import android.view.ViewGroup;
import android.widget.*;
import org.json.*;
import java.io.*;
import java.lang.ref.WeakReference;
import java.util.*;

/** Native views and existing Spotify transport; business rules execute in C++. */
final class TextPlaylistWizard {
    static final int COVER_REQUEST=184,LOG_REQUEST=187;
    private static WeakReference<TextPlaylistWizard> pendingCover=new WeakReference<>(null);
    /** Bytes waiting for the folder picker: written even if the review was closed meanwhile. */
    private static byte[] pendingLog;private static WeakReference<TextPlaylistWizard> pendingLogOwner=new WeakReference<>(null);
    private final MainActivity activity;private final SpotifyClient api;private final MusicStore store;private final Ui ui;private final Artwork artwork;
    private final Handler main=new Handler(Looper.getMainLooper());private Dialog dialog;private LinearLayout body,footer;
    private TextView notice;private ProgressBar progress;private EditText sourceInput,artistInput,nameInput,descriptionInput;private Spinner formatInput,visibilityInput,destinationInput;private CheckBox deduplicateInput;
    private String raw="",defaultArtist="",name="Minha playlist de texto",description="",cover="",saved="",cloudId="",targetId="",message="Cole uma lista, setlist ou músicas de um show.";
    private int format,step,page,cursor,verifyPages;private volatile int generation,lookupId=-1;private volatile boolean closed;
    private boolean busy,syncing,deduplicate;private String filter="all";private long lookup;private int nextId,nextBatch,searchCursor;
    private final ArrayList<Integer> searchOrder=new ArrayList<>();
    private long albumTitles;
    // V3.1 drafts and batches: versioned JSON files in filesDir/text-drafts, atomic writes, autosave only for crash recovery.
    private String draftId="",draftName="",createdAt="";private boolean dirty;private JSONArray batches=new JSONArray();private JSONObject pins=new JSONObject();
    private static final int FAST=0, REFINE=1, DEEP=2;
    private static final int MAX_DRAFTS=20,STORED_CANDIDATES=8;
    private final LinkedHashMap<String,ResponsePage> responses=new LinkedHashMap<>(32,.75f,true);
    private final HashMap<String,ArtistPage> artistCache=new HashMap<>();
    private final HashMap<String,Integer> artistCalls=new HashMap<>(), metrics=new HashMap<>(), families=new HashMap<>();
    private final Runnable autosaveTask=this::autosave, quotaTick=this::updateQuota;
    private final ArrayList<TextView> lookupButtons=new ArrayList<>();
    private JSONArray pool=new JSONArray();
    private TextView metricView;
    private String stopReason="", spokenQuota="";
    private boolean autosaveScheduled,manualProbe,sawQuota,investigateMode;
    private int pass,cacheBytes,cacheEpoch,batchCalls;
    private long retryAfterSeconds=-1;
    private String last429Family="";
    private static final class ResponsePage {
        final JSONObject body; final long expires; final int size;
        ResponsePage(JSONObject body,long expires,int size){this.body=body;this.expires=expires;this.size=size;}
    }
    private static final class ArtistPage {
        final String[] artists; final long expires;
        ArtistPage(String[] artists,long expires){this.artists=artists;this.expires=expires;}
    }
    private LinearLayout reviewContent;private ScrollView reviewScroll;private TextView reviewContinue;
    private final ArrayList<Row> rows=new ArrayList<>();private JSONArray upload=new JSONArray();private final ArrayList<JSONObject> targets=new ArrayList<>();
    private boolean targetsRequested;
    private final boolean fixture;
    private int fixtureCreates,fixtureWrites,fixturePuts,fixtureVisibilityPuts;private boolean fixtureDropped,fixturePublic;private String fixtureMime="";private final ArrayList<String> fixtureRemote=new ArrayList<>();
    private static final class Row {int id,replacementOf,replacedBy,duplicateOf;String artist,title,original="",status="Aguardando",match="PENDING",reason="",section="waiting",lookup="waiting",manualUri="",batchId="b1";JSONArray candidates=new JSONArray(),trace=new JSONArray();JSONObject manualTrack;int choice=-1;boolean selected,manual,ignored,discography;}
    static void show(MainActivity a,SpotifyClient api){new TextPlaylistWizard(a,api).show();}
    static void fromSetlist(MainActivity a,SpotifyClient api,String text,String title,String source){TextPlaylistWizard w=new TextPlaylistWizard(a,api);w.raw=text;w.name=title;w.description=source.substring(0,Math.min(300,source.length()));w.message="Setlist importado do setlist.fm. Revise as gravações antes de salvar.";w.show();}
    static void resume(MainActivity a,SpotifyClient api,String id){TextPlaylistWizard w=new TextPlaylistWizard(a,api);JSONObject p=w.store.playlist(id);if(p.length()==0)return;w.saved=id;w.cover=p.optString("cover");w.name=p.optString("name");w.description=p.optString("description");w.step=3;w.message="Playlist salva neste aparelho. Você pode concluir a cópia para o Spotify.";w.show();}
    private TextPlaylistWizard(MainActivity a,SpotifyClient client){activity=a;api=client;store=MusicStore.get(a);ui=new Ui(a);artwork=new Artwork(a);fixture=BuildConfig.DEBUG&&a.getIntent().getBooleanExtra("textPlaylistFixture",false);if(fixture){raw="Veruca Salt - Seether\nL7 - Shove\nNirvana - About a Girl";if(a.getIntent().getBooleanExtra("textPlaylistMany",false)){StringBuilder many=new StringBuilder();for(int i=0;i<30;i++){if(i>0)many.append('\n');many.append(i==1?"L7":"Banda "+i).append(" - ").append(i==1?"Shove":"Música "+i);}raw=many.toString();}Bitmap b=Bitmap.createBitmap(48,48,Bitmap.Config.ARGB_8888);b.eraseColor(Ui.BLUE);ByteArrayOutputStream out=new ByteArrayOutputStream();b.compress(Bitmap.CompressFormat.JPEG,80,out);b.recycle();cover="data:image/jpeg;base64,"+Base64.encodeToString(out.toByteArray(),Base64.NO_WRAP);if(a.getIntent().getBooleanExtra("textPlaylistExisting",false))fixtureRemote.add("spotify:track:AAAAAAAAAAAAAAAAAAAAAA");}}
    private void show(){
        dialog=new Dialog(activity,android.R.style.Theme_Material_NoActionBar){public void onBackPressed(){requestExit(false);}};dialog.setCancelable(false);LinearLayout root=ui.column();root.setBackgroundColor(Ui.BG);ui.pad(root,16,10);Ui.insets(root);
        LinearLayout header=ui.row();ui.weight(header,ui.title("Text to Tonalify",24));header.addView(ui.icon("close","Fechar",()->requestExit(false)));root.addView(header);
        notice=ui.text(message,14,Ui.MUTED);ui.pad(notice,0,12);root.addView(notice);
        notice.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_NONE);
        notice.setAccessibilityDelegate(new View.AccessibilityDelegate(){
            @Override public void onInitializeAccessibilityNodeInfo(View host,android.view.accessibility.AccessibilityNodeInfo info){
                super.onInitializeAccessibilityNodeInfo(host,info);
                if(!spokenQuota.isEmpty())info.setText(spokenQuota);
            }
        });
        progress=new ProgressBar(activity,null,android.R.attr.progressBarStyleHorizontal);progress.setIndeterminate(true);root.addView(progress,new LinearLayout.LayoutParams(-1,ui.dp(4)));
        body=ui.column();root.addView(body,new LinearLayout.LayoutParams(-1,0,1));footer=ui.row();root.addView(footer);dialog.setContentView(root);
        var focus=(android.view.ViewTreeObserver.OnWindowFocusChangeListener) focused->{main.removeCallbacks(quotaTick);if(focused)updateQuota();};
        root.getViewTreeObserver().addOnWindowFocusChangeListener(focus);
        dialog.setOnDismissListener(d->{closed=true;++generation;freeLookup();clearLookupCache();if(dirty)autosave();main.removeCallbacksAndMessages(null);if(root.getViewTreeObserver().isAlive())root.getViewTreeObserver().removeOnWindowFocusChangeListener(focus);store.flush();artwork.close();});dialog.show();dialog.getWindow().setLayout(-1,-1);dialog.getWindow().setStatusBarColor(Ui.BG);dialog.getWindow().setNavigationBarColor(Ui.BG);render();
    }
    private void loadTargets(){
        if(targetsRequested||quotaBlock()!=null)return;
        targetsRequested=true;
        if(fixture){try{targets.add(new JSONObject().put("id","abcdefghijklmnopqrstuv").put("name","Playlist existente de teste"));}catch(JSONException ignored){}return;}
        if(api.loggedIn())loadTargetPage("me/playlists?limit=50",0);
    }
    private void loadTargetPage(String path,int pages){
        if(closed||pages>=10)return;
        api.get(path,result->{if(closed)return;for(Object value:MusicStore.values(MusicStore.array(result,"items"))){JSONObject item=(JSONObject)value;String id=item.optString("id");if(id.matches("[A-Za-z0-9]{22}")){boolean known=false;for(JSONObject target:targets)if(target.optString("id").equals(id)){known=true;break;}if(!known)targets.add(item);}}
            String next=result.optString("next");if(!next.isEmpty()&&!next.equals("null"))loadTargetPage(next,pages+1);else if(step==2)render();},error->{});
    }
    private void state(String text){message=text;updateQuota();if(progress!=null)progress.setVisibility(busy?android.view.View.VISIBLE:android.view.View.GONE);if(dialog!=null)dialog.setCancelable(!syncing);}
    private SpotifyRequestCoordinator.Block quotaBlock(){return fixture?null:api.importBlock();}
    private boolean quotaLocked(){var block=quotaBlock();return block!=null&&!api.canProbe(block);}
    private void updateQuota(){
        main.removeCallbacks(quotaTick);
        if(closed||notice==null)return;
        var block=step==1?quotaBlock():null;
        long remaining=block==null?0:block.retryAfter<0?-1:api.remaining(block);
        if(block!=null)sawQuota=true;
        String shown=block!=null?SpotifyRequestCoordinator.message(block.reason,remaining,false):
            step==1&&sawQuota&&!busy&&message.startsWith("Busca pausada")?"Você já pode tentar novamente.":message;
        spokenQuota=block==null?"":SpotifyRequestCoordinator.message(block.reason,remaining,true);
        if(!shown.contentEquals(notice.getText()))notice.setText(shown);
        boolean locked=block!=null&&!api.canProbe(block);
        for(TextView button:lookupButtons)button.setEnabled(!busy&&!locked);
        if(step==1&&locked&&dialog!=null&&dialog.isShowing()&&notice.hasWindowFocus())main.postDelayed(quotaTick,1000);
    }
    private TextView lookupAction(String label,Runnable action){
        TextView button=action(label,action);lookupButtons.add(button);button.setEnabled(!busy&&!quotaLocked());return button;
    }
    private Spinner spinner(String[] values,int selected){Spinner s=new Spinner(activity);s.setAdapter(new ArrayAdapter<>(activity,android.R.layout.simple_spinner_dropdown_item,values));s.setSelection(selected);return s;}
    private EditText field(String hint,String value,int max,boolean multiline){EditText f=new EditText(activity);f.setHint(hint);f.setHintTextColor(Ui.MUTED);f.setTextColor(Ui.TEXT);f.setText(value);f.setTextSize(16);f.setSingleLine(!multiline);f.setFilters(new InputFilter[]{new InputFilter.LengthFilter(max)});return f;}
    private ScrollView scroll(LinearLayout content){ScrollView s=new ScrollView(activity);s.addView(content);body.addView(s,new LinearLayout.LayoutParams(-1,-1));return s;}
    private TextView action(String label,Runnable run){TextView b=ui.action(label,run);b.setEnabled(!busy);return b;}
    private void render(){if(closed)return;body.removeAllViews();footer.removeAllViews();lookupButtons.clear();metricView=null;state(message);
        if(step==0)paste();else if(step==1)review();else if(step==2)details();else complete();
        if(step>0&&step<3)ui.weight(footer,action("Voltar",()->{collectDetails();--step;render();}));
        if(step==0)ui.weight(footer,action("Interpretar e buscar",()->{if(dirty&&!rows.isEmpty())requestExit(true);else parse();}));
        else if(step==1){reviewContinue=action("Personalizar · "+selectedCount(),()->{step=2;loadTargets();render();});reviewContinue.setEnabled(!busy&&selectedCount()>0);ui.weight(footer,reviewContinue);}
        else if(step==2)ui.weight(footer,action("Salvar no Tonalify",this::saveLocal));
        else ui.weight(footer,action("Concluir",()->dialog.dismiss()));
    }
    private void paste(){
        LinearLayout content=ui.column();draftsSection(content);content.addView(ui.title("Uma lista, muitas possibilidades",23));content.addView(ui.text("Cole músicas ou timestamps. O artista global pode ser detectado automaticamente.",14,Ui.MUTED));
        formatInput=spinner(new String[]{"Automático / Artista — Música","Artista — Música","Música — Artista"},format);content.addView(formatInput);artistInput=field("Artista padrão (opcional)",defaultArtist,300,false);content.addView(artistInput);
        sourceInput=field("Nirvana - MTV Unplugged (Full Concert)\n0:00 About a Girl\n3:39 Come as You Are\n\nVeruca Salt - Seether\nL7 - Shove",raw,128*1024,true);sourceInput.setMinLines(10);sourceInput.setGravity(android.view.Gravity.TOP);content.addView(sourceInput);
        content.addView(ui.text("Até 500 músicas. Nesta etapa nada é criado na conta Spotify.",12,Ui.MUTED));
        // 0.20.0: exportar playlists salvas (pessoais e da conta) em TXT ou CSV.
        TextView export=ui.action("Exportar playlists salvas…",()->PlaylistExportDialog.show(activity,api,""));export.setTag("export-saved-playlists");content.addView(export);scroll(content);
    }
    private void parse(){
        raw=sourceInput.getText().toString();defaultArtist=artistInput.getText().toString().trim();format=formatInput.getSelectedItemPosition();
        try{String[] parsed=TextPlaylistNative.parse(TextPlaylistNative.utf8(raw),format,TextPlaylistNative.utf8(defaultArtist));freeLookup();rows.clear();clearLookupCache();metrics.clear();families.clear();sawQuota=false;saved="";targetId="";page=0;filter="all";
            draftId=UUID.randomUUID().toString();draftName="";createdAt=now();batches=new JSONArray();pins=new JSONObject();nextBatch=1;JSONArray ids=new JSONArray();ArrayList<String> pairs=new ArrayList<>();
            for(int i=1;i+2<parsed.length;i+=3){Row r=new Row();r.id=++nextId;r.artist=parsed[i];r.title=parsed[i+1];r.original=parsed[i+2];rows.add(r);ids.put(r.id);pairs.add(r.artist);pairs.add(r.title);}
            if(!rows.isEmpty())batches.put(batch("b1","Lista inicial",TextPlaylistNative.fingerprint(pairs.toArray(new String[0])),"add",ids,new JSONArray()));dirty=false;touch();
            if(rows.isEmpty()){state("Nenhuma música reconhecida. Confira o texto.");return;}step=1;state(rows.size()+" músicas • "+(parsed[0].isEmpty()?"revise as gravações":"artista detectado: "+parsed[0]));render();startSearch(new HashSet<>(),FAST,false);
        }catch(Exception error){state(error.getMessage());}
    }
    private int selectedCount(){int n=0;for(Row r:rows)if(r.replacedBy==0&&r.selected&&r.choice>=0&&r.choice<r.candidates.length())n++;return n;}
    private static final String[] SECTIONS={"all","pending","selected","equivalent","alternate","ambiguous","wrongArtist","notFound","unavailable","deep","error","duplicate","ignored","replaced","batch","waiting"};
    private static final String[] SECTION_LABELS={"Todas","Pendências","Encontradas e selecionadas","Equivalentes para confirmar","Versões alternativas","Artista ambíguo (cadastros)","Só artista errado","Não encontradas","Indisponíveis na região","Aguardando investigação","Busca incompleta / erro","Já está na playlist","Ignoradas","Substituídas","Só adicionadas agora","Aguardando busca"};
    /** Same rules as TextPlaylistImport::sectionOf on Windows; counters derive from these fields only. */
    private static String section(Row r){
        if(r.replacedBy>0)return "replaced";if(r.ignored)return "ignored";if(r.selected&&r.choice>=0&&r.choice<r.candidates.length())return "selected";if(r.duplicateOf>0)return "duplicate";
        switch(r.match){case "EQUIVALENT_MATCH":case "AMBIGUOUS":case "EXACT_MATCH":return "equivalent";case "ARTIST_AMBIGUOUS":return "ambiguous";case "ALTERNATE_VERSION":return "alternate";case "UNAVAILABLE_IN_MARKET":return "unavailable";
            case "LOOKUP_ERROR":case "SEARCH_INCOMPLETE":return "error";
            case "PENDING_DEEP_SEARCH":return "deep";
            case "NOT_FOUND":case "WRONG_ARTIST":case "WRONG_SONG":case "COVER_OR_OTHER_ARTIST":for(Object v:MusicStore.values(r.candidates))if(!((JSONObject)v).optBoolean("requestedArtist"))return "wrongArtist";return "notFound";
            default:return "waiting";}
    }
    private void refresh(Row r){
        r.section=section(r);
        if(r.replacedBy>0)r.status="Substituída";else if(r.duplicateOf>0&&!r.selected)r.status="Já está na playlist";
        else if(r.manual)r.status=r.selected?"Escolha manual":"Ignorada";
        else if(r.match.equals("PENDING"))r.status=r.lookup.equals("searching")?"Buscando…":"Aguardando";
        else{r.status=TextPlaylistNative.label(TextPlaylistNative.utf8(r.match));if(r.match.equals("EQUIVALENT_MATCH"))r.status+=r.selected?" · selecionada":" · confirme";}
    }
    private String lastBatch(){JSONObject b=batches.optJSONObject(batches.length()-1);return b==null?"":b.optString("batchId");}
    private boolean inSection(Row r,String section){if(section.equals("batch"))return r.batchId.equals(lastBatch())&&r.replacedBy==0;if(r.replacedBy>0)return section.equals("replaced")||section.equals("all");
        return section.equals("all")||section.equals(r.section)||(section.equals("pending")&&!r.section.equals("selected")&&!r.section.equals("ignored"));}
    private int count(String section){int n=0;for(Row r:rows)if(inSection(r,section))n++;return n;}
    private ArrayList<Integer> reviewIndices(){ArrayList<Integer> indices=new ArrayList<>();for(int i=0;i<rows.size();i++)if(inSection(rows.get(i),filter))indices.add(i);return indices;}
    private int indexOf(int id){for(int i=0;i<rows.size();i++)if(rows.get(i).id==id)return i;return -1;}
    private int statusColor(Row r){return r.selected?Ui.BLUE:r.section.equals("error")?0xffffb36b:r.section.equals("wrongArtist")||r.section.equals("notFound")?0xfff3c98a:Ui.MUTED;}
    private void updateReviewCard(int index){
        if(reviewContent==null||index<0)return;Row row=rows.get(index);LinearLayout card=reviewContent.findViewWithTag("review-row-"+index);
        if(card!=null){CheckBox include=card.findViewWithTag("review-check-"+index);if(include!=null){include.setChecked(row.selected);include.setEnabled(!syncing&&row.choice>=0);}
            TextView status=card.findViewWithTag("review-status-"+index);if(status!=null){status.setText(row.artist+" • "+row.status);status.setTextColor(statusColor(row));}
            TextView reason=card.findViewWithTag("review-reason-"+index);if(reason!=null){reason.setText(reasonOf(row));reason.setVisibility(reasonOf(row).isEmpty()?View.GONE:View.VISIBLE);}
            TextView title=card.findViewWithTag("review-track-"+index),album=card.findViewWithTag("review-album-"+index);ImageView cover=card.findViewWithTag("review-cover-"+index);
            if(row.choice>=0&&row.choice<row.candidates.length()){JSONObject track=row.candidates.optJSONObject(row.choice);if(title!=null){title.setVisibility(View.VISIBLE);title.setText(track.optString("title")+" · "+track.optString("artist"));}if(album!=null){album.setVisibility(View.VISIBLE);album.setText(track.optString("album"));}if(cover!=null)artwork.load(cover,track.optString("image"));}
            else{if(title!=null)title.setVisibility(View.GONE);if(album!=null)album.setVisibility(View.GONE);}}
        if(reviewContinue!=null){reviewContinue.setText("Personalizar · "+selectedCount());reviewContinue.setEnabled(!busy&&selectedCount()>0);}
    }
    private String reasonOf(Row r){if(r.choice>=0&&r.choice<r.candidates.length()){String reason=r.candidates.optJSONObject(r.choice).optString("reason");if(!reason.isEmpty())return reason;}return r.reason;}
    private void review(){
        reviewContent=ui.column();reviewContent.addView(ui.title("Confira as gravações",22));LinearLayout controls=ui.row();ui.weight(controls,lookupAction("Buscar pendentes",()->startSearch(new HashSet<>(),investigateMode?REFINE:FAST,true)));TextView stop=ui.action("Interromper",()->{if(!syncing){cancelSearch();state("Busca interrompida. Resultados já obtidos foram mantidos.");render();}});stop.setEnabled(busy&&!syncing);controls.addView(stop);reviewContent.addView(controls);
        Spinner mode=spinner(new String[]{"Busca rápida","Investigar pendências"},investigateMode?1:0);
        mode.setEnabled(!busy);
        mode.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){
            @Override public void onNothingSelected(AdapterView<?> parent){}
            @Override public void onItemSelected(AdapterView<?> parent,View view,int position,long id){investigateMode=position==1;}
        });
        reviewContent.addView(mode);metricView=ui.text("",12,Ui.MUTED);reviewContent.addView(metricView);updateMetrics();
        int replaced=count("replaced");reviewContent.addView(ui.text((rows.size()-replaced)+" ativas"+(replaced>0?" ("+replaced+" substituídas)":"")+" · "+selectedCount()+" selecionadas · "+count("pending")+" pendentes · "+count("ignored")+" ignoradas · a salvar: "+selectedCount(),14,Ui.TEXT));
        LinearLayout more=ui.row();ui.weight(more,action("Adicionar mais músicas",this::addSongsDialog));if(batches.length()>1)ui.weight(more,action("Desfazer última importação",this::undoLastBatch));
        TextView saveDraft=action("Salvar rascunho",()->saveDraft(""));saveDraft.setEnabled(!busy&&dirty);ui.weight(more,saveDraft);reviewContent.addView(more);
        if(pins.length()>0){StringBuilder b=new StringBuilder("Cadastro fixado: ");for(Iterator<String> it=pins.keys();it.hasNext();){JSONObject p=pins.optJSONObject(it.next());b.append(p.optString("name")).append(" (").append(p.optString("album")).append(") ");}reviewContent.addView(ui.text(b.toString(),12,Ui.BLUE));}
        boolean pendingOnly=filter.equals("pending");TextView toggle=action(pendingOnly?"Mostrar todas as referências":"Só pendências ("+count("pending")+")",()->{filter=filter.equals("pending")?"all":"pending";page=0;render();});toggle.setEnabled(!busy);
        // Same row as the filter, so the first pending songs stay on screen.
        TextView log=action("Baixar log da busca",this::downloadLog);log.setTag("download-search-log");log.setContentDescription("Baixar log da busca: músicas não encontradas, motivos e consultas");
        LinearLayout filters=ui.row();ui.weight(filters,toggle);ui.weight(filters,log);reviewContent.addView(filters);
        ArrayList<String> labels=new ArrayList<>();int current=0;for(int i=0;i<SECTIONS.length;i++){labels.add(SECTION_LABELS[i]+" ("+count(SECTIONS[i])+")");if(SECTIONS[i].equals(filter))current=i;}
        Spinner sections=spinner(labels.toArray(new String[0]),current);sections.setTag("review-sections");sections.setEnabled(!busy);final int selectedSection=current;
        sections.setOnItemSelectedListener(new android.widget.AdapterView.OnItemSelectedListener(){public void onNothingSelected(android.widget.AdapterView<?> p){}public void onItemSelected(android.widget.AdapterView<?> p,View v,int n,long id){if(n!=selectedSection){filter=SECTIONS[n];page=0;render();}}});reviewContent.addView(sections);
        reviewContent.addView(ui.text("Encontradas e equivalentes comprovadas ficam marcadas. Versões alternativas, ambíguas e resultados de outros artistas ficam desmarcados; homônimos nunca contam como encontrados.",13,Ui.MUTED));
        ArrayList<Integer> indices=reviewIndices();int pagesCount=Math.max(1,(indices.size()+24)/25);page=Math.max(0,Math.min(page,pagesCount-1));int end=Math.min(indices.size(),page*25+25);
        if(indices.isEmpty())reviewContent.addView(ui.text(filter.equals("pending")?"Nenhuma pendência.":"Nenhuma referência nesta seção.",15,Ui.MUTED));
        for(int n=page*25;n<end;n++){final int index=indices.get(n);Row r=rows.get(index);LinearLayout card=ui.column();card.setTag("review-row-"+index);ui.pad(card,10,8);ui.rounded(card,Ui.CARD,12);LinearLayout heading=ui.row();
            CheckBox include=new CheckBox(activity);include.setTag("review-check-"+index);include.setChecked(r.selected);include.setEnabled(!syncing&&r.choice>=0);include.setContentDescription("Incluir "+r.title);include.setOnClickListener(v->choose(index,r.choice,include.isChecked()));heading.addView(include);
            ImageView cover=new ImageView(activity);cover.setTag("review-cover-"+index);cover.setScaleType(ImageView.ScaleType.CENTER_CROP);ui.rounded(cover,Ui.PANEL,6);heading.addView(cover,new LinearLayout.LayoutParams(ui.dp(48),ui.dp(48)));
            LinearLayout labelsColumn=ui.column();ui.pad(labelsColumn,10,0);TextView title=ui.title((index+1)+". "+r.title,16);title.setMaxLines(2);labelsColumn.addView(title);TextView status=ui.text(r.artist+" • "+r.status,13,statusColor(r));status.setTag("review-status-"+index);labelsColumn.addView(status);ui.weight(heading,labelsColumn);card.addView(heading);
            TextView track=ui.text("",13,Ui.TEXT);track.setTag("review-track-"+index);card.addView(track);TextView album=ui.text("",13,Ui.MUTED);album.setTag("review-album-"+index);card.addView(album);
            TextView reason=ui.text(reasonOf(r),12,Ui.MUTED);reason.setTag("review-reason-"+index);card.addView(reason);
            if(r.choice>=0&&r.choice<r.candidates.length()){JSONObject t=r.candidates.optJSONObject(r.choice);track.setText(t.optString("title")+" · "+t.optString("artist"));album.setText(t.optString("album"));artwork.load(cover,t.optString("image"));}else{track.setVisibility(View.GONE);album.setVisibility(View.GONE);}
            if(reasonOf(r).isEmpty())reason.setVisibility(View.GONE);
            LinearLayout buttons=ui.row();TextView versions=ui.action("Gravações",()->choose(index));versions.setEnabled(!syncing&&r.candidates.length()>0);ui.weight(buttons,versions);ui.weight(buttons,action("Editar busca",()->edit(index)));
            if(r.replacedBy>0){}
            else if(r.section.equals("error")||r.manual)ui.weight(buttons,lookupAction("Tentar de novo",()->retry(index)));
            else if(!r.ignored){TextView skip=ui.action("Ignorar",()->ignore(index));skip.setEnabled(!syncing);ui.weight(buttons,skip);}
            buttons.addView(ui.icon("up","Mover para cima",()->move(index,-1)));buttons.addView(ui.icon("down","Mover para baixo",()->move(index,1)));card.addView(buttons);
            if(r.replacedBy==0&&!r.selected&&!r.manual)card.addView(lookupAction("Buscar profundamente",()->deepOptions(index)));
            reviewContent.addView(card);ui.space(reviewContent,8);
        }
        LinearLayout pages=ui.row();TextView prev=action("←",()->{page--;render();});prev.setEnabled(!busy&&page>0);pages.addView(prev);ui.weight(pages,ui.text("Página "+(page+1)+" / "+pagesCount+" • "+indices.size()+" referências",13,Ui.MUTED));TextView next=action("→",()->{page++;render();});next.setEnabled(!busy&&end<indices.size());pages.addView(next);reviewContent.addView(pages);reviewScroll=scroll(reviewContent);reviewScroll.setTag("textReviewScroll");
    }
    /** "Escolher gravação": the requested artist first, other performers under a labelled header. */
    private void choose(int n){Row r=rows.get(n);if(r.candidates.length()==0){state("Nenhuma gravação para escolher. Edite a busca ou tente de novo.");return;}
        ArrayList<Object> items=new ArrayList<>();int requested=0;for(Object value:MusicStore.values(r.candidates))if(((JSONObject)value).optBoolean("requestedArtist"))requested++;
        // V3 section 7: requested artist, other versions/editions of that artist, homonymous profiles, then non-matching results.
        for(String g:new String[]{"requested","versions","homonyms","other"}){boolean header=false;for(int i=0;i<r.candidates.length();i++){JSONObject t=r.candidates.optJSONObject(i);if(!g.equals(groupOf(t)))continue;
            if(!header){items.add(g.equals("requested")?"Correspondências do artista solicitado":g.equals("versions")?"Outras versões e edições do mesmo artista":g.equals("homonyms")?"Cadastros homônimos a revisar":requested==0?"Nenhuma gravação do artista pedido · resultados não correspondentes":"Resultados não correspondentes (outros artistas ou músicas)");header=true;}items.add(i);}}
        ArrayAdapter<Object> adapter=new ArrayAdapter<Object>(activity,0,items){
            public int getViewTypeCount(){return 2;}
            public int getItemViewType(int position){return getItem(position) instanceof String?1:0;}
            public boolean isEnabled(int position){return !(getItem(position) instanceof String);}
            public boolean areAllItemsEnabled(){return false;}
            public View getView(int position,View convertView,ViewGroup parent){
                Object item=getItem(position);
                if(item instanceof String){TextView label=convertView instanceof TextView?(TextView)convertView:ui.text("",13,0xfff3c98a);ui.pad(label,12,10);label.setText((String)item);return label;}
                LinearLayout row=(LinearLayout)convertView;ImageView cover;TextView title,detail;if(row==null){row=ui.row();ui.pad(row,8,8);cover=new ImageView(activity);cover.setScaleType(ImageView.ScaleType.CENTER_CROP);ui.rounded(cover,Ui.PANEL,6);row.addView(cover,new LinearLayout.LayoutParams(ui.dp(56),ui.dp(56)));LinearLayout labels=ui.column();ui.pad(labels,12,0);title=ui.title("",15);title.setMaxLines(2);detail=ui.text("",12,Ui.MUTED);detail.setMaxLines(4);labels.addView(title);labels.addView(detail);ui.weight(row,labels);}else{cover=(ImageView)row.getChildAt(0);LinearLayout labels=(LinearLayout)row.getChildAt(1);title=(TextView)labels.getChildAt(0);detail=(TextView)labels.getChildAt(1);}
                int i=(Integer)item;JSONObject track=r.candidates.optJSONObject(i);title.setText((i==r.choice?"✓ ":"")+track.optString("title")+" · "+track.optString("artist"));
                detail.setText(track.optString("matchLabel")+" · "+track.optString("reason")+"\n"+track.optString("album"));detail.setTextColor(track.optBoolean("requestedArtist")?Ui.MUTED:0xfff3c98a);
                cover.setContentDescription("Capa de "+track.optString("album"));artwork.load(cover,track.optString("image"));return row;}
        };
        new AlertDialog.Builder(activity).setTitle("Escolher gravação").setAdapter(adapter,(d,position)->{Object item=items.get(position);if(!(item instanceof Integer))return;int i=(Integer)item;JSONObject t=r.candidates.optJSONObject(i);
            if(groupOf(t).equals("homonyms"))new AlertDialog.Builder(activity).setTitle("Cadastro homônimo no Spotify").setMessage(t.optString("title")+" · "+t.optString("artist")+" · "+t.optString("album")+"\n\n"+t.optString("reason")+"\n\nUsar este cadastro só para esta música ou para todas as músicas de "+r.artist+" nesta lista?")
                .setPositiveButton("Fixar para a lista",(x,y)->{choose(n,i,true);pinArtist(n,i);}).setNeutralButton("Só esta música",(x,y)->choose(n,i,true)).setNegativeButton("Cancelar",null).show();
            else if(!groupOf(t).equals("other"))choose(n,i,true);
            else new AlertDialog.Builder(activity).setTitle("Usar resultado de outro artista?").setMessage(t.optString("title")+" · "+t.optString("artist")+"\n\n"+t.optString("reason")+"\n\nIsso não é a gravação pedida ("+r.artist+"). Use só se for mesmo a substituição desejada.").setNegativeButton("Cancelar",null).setPositiveButton("Usar mesmo assim",(x,y)->choose(n,i,true)).show();
        }).setNegativeButton("Cancelar",null).show();}
    /** UserOverride: kept across "Buscar pendentes" and late results until retry or edit. Allowed during a search. */
    private static String groupOf(JSONObject t){String g=t.optString("group");return !g.isEmpty()?g:t.optBoolean("requestedArtist")?"requested":"other";}
    private void choose(int n,int candidate,boolean on){if(syncing||n<0||n>=rows.size())return;Row r=rows.get(n);if(candidate<0||candidate>=r.candidates.length()||r.replacedBy>0)return;touch();r.choice=candidate;r.selected=on;r.manual=true;r.ignored=!on;JSONObject t=r.candidates.optJSONObject(candidate);r.manualUri=t.optString("uri");r.manualTrack=t;refresh(r);updateReviewCard(n);}
    private void ignore(int n){if(syncing||n<0||n>=rows.size())return;Row r=rows.get(n);touch();r.selected=false;r.manual=true;r.ignored=true;refresh(r);if(busy)updateReviewCard(n);else render();}
    private void retry(int n){if(busy||syncing||quotaLocked()||n<0||n>=rows.size())return;Row r=rows.get(n);if(r.replacedBy>0)return;r.manual=false;r.ignored=false;r.selected=false;r.duplicateOf=0;r.manualUri="";r.manualTrack=null;refresh(r);touch();HashSet<Integer> one=new HashSet<>();one.add(r.id);startSearch(one,FAST,true);}
    private void deepOptions(int index){
        Row row=rows.get(index);
        var options=new AlertDialog.Builder(activity).setTitle("Buscar profundamente")
            .setMessage("Até 120 consultas novas por investigação. As páginas lidas podem atender outras referências do mesmo artista.")
            .setPositiveButton("Investigar esta faixa",(d,w)->investigate(row,false))
            .setNegativeButton("Cancelar",null);
        if(!row.artist.trim().isEmpty())options.setNeutralButton("Todos os pendentes do artista",(d,w)->investigate(row,true));
        options.show();
    }
    private void investigate(Row row,boolean artist){
        String key=artistKey(row);
        HashSet<Integer> ids=new HashSet<>();
        for(Row current:rows)if(current.replacedBy==0&&!current.manual&&!current.selected&&current.duplicateOf==0&&
            (current==row||artist&&artistKey(current).equals(key)))ids.add(current.id);
        if(!ids.isEmpty())startSearch(ids,DEEP,true);
    }
    private static String artistKey(Row row){return TextPlaylistNative.normalize(TextPlaylistNative.utf8(row.artist));}
    private void edit(int n){Row r=rows.get(n);if(busy)return;LinearLayout content=ui.column();EditText a=field("Artista",r.artist,300,false),t=field("Música",r.title,300,false);content.addView(a);content.addView(t);new AlertDialog.Builder(activity).setTitle("Corrigir busca").setView(content).setNegativeButton("Cancelar",null).setPositiveButton("Salvar",(d,i)->{if(t.getText().toString().trim().isEmpty())return;r.artist=a.getText().toString().trim();r.title=t.getText().toString().trim();r.choice=-1;r.selected=false;r.manual=false;r.ignored=false;r.manualUri="";r.manualTrack=null;r.candidates=new JSONArray();r.trace=new JSONArray();r.match="PENDING";r.reason="";r.lookup="waiting";r.duplicateOf=0;refresh(r);touch();render();}).show();}
    private void move(int index,int delta){if(busy||index+delta<0||index+delta>=rows.size())return;Collections.swap(rows,index,index+delta);touch();render();}
    private void clearLookupCache(){
        responses.clear();artistCache.clear();cacheBytes=0;
        if(albumTitles!=0){TextPlaylistNative.albumTitleIndexFree(albumTitles);albumTitles=0;}
    }
    private void increment(String metric){metrics.merge(metric,1,Integer::sum);}
    private void updateMetrics(){
        if(metricView==null)return;
        int calls=metrics.getOrDefault("requests_attempted",0), selected=selectedCount(), pending=count("pending");
        metricView.setText(calls+" consultas · "+metrics.getOrDefault("fast_checked",0)+" verificadas na busca rápida · "+
            (selected>0?String.format(Locale.forLanguageTag("pt-BR"),"%.2f",(double)calls/selected):"—")+" por seleção · "+
            (pending>0?String.format(Locale.forLanguageTag("pt-BR"),"%.2f",(double)calls/pending):"—")+" por pendência");
    }
    private void startSearch(HashSet<Integer> ids){startSearch(ids,FAST,false);}
    private void startSearch(HashSet<Integer> ids,int mode,boolean manual){
        if(busy||syncing)return;
        var block=quotaBlock();
        if(block!=null&&(!manual||!api.canProbe(block))){updateQuota();return;}
        if(cacheEpoch!=api.catalogEpoch()){clearLookupCache();cacheEpoch=api.catalogEpoch();}
        ++generation;busy=true;pass=mode;manualProbe=manual;
        artistCalls.clear();batchCalls=0;stopReason="";
        searchOrder.clear();searchCursor=0;
        LinkedHashMap<String,ArrayList<Integer>> groups=new LinkedHashMap<>();
        for(int index=0;index<rows.size();index++){
            Row row=rows.get(index);
            if(row.replacedBy>0)continue;
            if(ids.isEmpty()){
                if(row.manual||row.selected||row.duplicateOf>0||mode==FAST&&row.lookup.equals("done"))continue;
            }else if(!ids.contains(row.id))continue;
            if(mode==FAST)searchOrder.add(index);
            else groups.computeIfAbsent(artistKey(row),key->new ArrayList<>()).add(index);
        }
        for(var group:groups.values())searchOrder.addAll(group);
        touch();autosave();state("Buscando no Spotify…");render();nextRow(0);
    }
    private void freeLookup(){if(lookup!=0){TextPlaylistNative.lookupFree(lookup);lookup=0;}lookupId=-1;pool=new JSONArray();}
    private void cancelSearch(){++generation;if(lookup!=0){int index=indexOf(lookupId);if(index>=0){rows.get(index).lookup="waiting";refresh(rows.get(index));}}freeLookup();busy=false;searchOrder.clear();}
    private void finishSearch(String text){busy=false;searchOrder.clear();state(!text.isEmpty()?text:"Revisão pronta • "+selectedCount()+" selecionadas, "+count("pending")+" pendentes, "+count("ignored")+" ignoradas de "+rows.size()+". Homônimos de outros artistas ficam separados.");render();}
    private void nextRow(int cursor){
        for(;cursor<searchOrder.size();cursor++){
            Row row=rows.get(searchOrder.get(cursor));
            if(!row.manual&&!row.selected&&row.duplicateOf==0)break;
        }
        if(cursor>=searchOrder.size()){finishSearch("");return;}
        searchCursor=cursor;
        int index=searchOrder.get(cursor);
        if(pass!=FAST&&albumTitles==0)albumTitles=TextPlaylistNative.albumTitleIndexCreate();
        Row row=rows.get(index);freeLookup();lookup=TextPlaylistNative.lookupCreate(TextPlaylistNative.utf8(row.artist),TextPlaylistNative.utf8(row.title),
            TextPlaylistNative.utf8(row.original==null?"":row.original),pass,pass==REFINE?24:120,albumTitles);lookupId=row.id;
        String key=artistKey(row);ArtistPage cached=artistCache.get(key);
        if(cached!=null&&cached.expires>SystemClock.elapsedRealtime())TextPlaylistNative.lookupArtists(lookup,cached.artists,true);
        JSONObject pin=pins.optJSONObject(key);if(pin!=null)TextPlaylistNative.lookupSetPreferred(lookup,TextPlaylistNative.utf8(pin.optString("id")),TextPlaylistNative.utf8("cadastro fixado por você para "+row.artist+" nesta lista"));
        row.lookup="searching";refresh(row);state("Buscando "+(cursor+1)+" / "+searchOrder.size()+" • "+row.artist+" — "+row.title);updateReviewCard(index);step();
    }
    private void step(){
        if(lookup==0)return;String[] r=TextPlaylistNative.lookupNext(lookup);if(r==null||r[0].isEmpty()){completeRow();return;}
        StringBuilder url=new StringBuilder(r[1].startsWith("/")?r[1].substring(1):r[1]);for(int i=8;i+1<r.length;i+=2)url.append(i==8?'?':'&').append(r[i]).append('=').append(SpotifyClient.encode(r[i+1]));
        String kind=r[0];String[] album={r[3],r[4],r[5],r[6],r[7]};int id=lookupId,serial=generation;String path=url.toString();
        Row row=rows.get(indexOf(id));
        String key=r[2].equals("busca estruturada (artista + música)")?"reference:"+TextPlaylistNative.lookupKey(TextPlaylistNative.utf8(row.artist),TextPlaylistNative.utf8(row.title)):path;
        ResponsePage cached=responses.get(key);
        if(cached!=null&&cached.expires>SystemClock.elapsedRealtime()){
            increment("cache_hits");
            main.post(()->{if(lookupCurrent(serial,id))acceptLookup(kind,album,cached.body,null);});return;
        }
        String artist=artistKey(row);
        boolean disco=kind.equals("albums")||kind.equals("albumTracks");
        if(pass!=FAST&&(batchCalls>=(pass==REFINE?80:120)||disco&&artistCalls.getOrDefault(artist,0)>=(pass==REFINE?24:120))){
            TextPlaylistNative.lookupCut(lookup);completeRow();return;
        }
        if(fixture){
            main.postDelayed(()->{if(lookupCurrent(serial,id)){
                recordSent(kind,artist,disco);JSONObject reply=fixtureLookup(kind,path,row);
                recordResponse(kind,key,reply,true,null);acceptLookup(kind,album,reply,null);
            }},20);return;
        }
        boolean[] sent={false};
        api.importLookup(path,result->{
            if(lookupCurrent(serial,id)){recordResponse(kind,key,result,sent[0],null);acceptLookup(kind,album,result,null);}
        },error->{
            if(lookupCurrent(serial,id)){recordResponse(kind,key,null,sent[0],error);acceptLookup(kind,album,null,error);}
        },()->!closed&&generation==serial&&lookupId==id,()->main.post(()->{
            if(!closed&&generation==serial&&lookupId==id){sent[0]=true;recordSent(kind,artist,disco);}
        }),manualProbe);
    }
    private boolean lookupCurrent(int serial,int id){
        if(closed||generation!=serial||lookupId!=id)return false;
        if(cacheEpoch==api.catalogEpoch())return true;
        cancelSearch();finishSearch("A conta Spotify mudou. Use Buscar pendentes para continuar.");return false;
    }
    private void recordSent(String kind,String artist,boolean disco){
        manualProbe=false;++batchCalls;
        if(disco&&artistCalls.merge(artist,1,Integer::sum)==1&&pass==DEEP)increment("deep_scans");
        increment("requests_attempted");families.merge(kind,1,Integer::sum);updateMetrics();
    }
    private void recordResponse(String kind,String key,JSONObject result,boolean sent,Exception error){
        if(sent)increment("network_requests_completed");
        if(result!=null){
            if(sent)increment("success");else increment("cache_hits");
            int size=result.toString().length()*2;
            if(size>128*1024)return;
            JSONObject box=kind.equals("tracks")?MusicStore.object(result,"tracks"):kind.equals("artists")?MusicStore.object(result,"artists"):result;
            var page=new ResponsePage(result,SystemClock.elapsedRealtime()+(MusicStore.array(box,"items").length()==0?60_000:600_000),size);
            var old=responses.put(key,page);
            cacheBytes+=size-(old==null?0:old.size);
            while(cacheBytes>8*1024*1024||responses.size()>1024){
                var first=responses.entrySet().iterator();cacheBytes-=first.next().getValue().size;first.remove();
            }
        }else if(error instanceof SpotifyClient.ApiFailure failure){
            if(failure.status==429){
                increment(switch(failure.reason){case "QUOTA_EXCEEDED"->"429_quota";case "RATE_LIMIT"->"429_rate";case "ENDPOINT_LIMIT"->"429_endpoint";default->"429_unknown";});
                retryAfterSeconds=failure.block==null?failure.retryAfter:failure.block.retryAfter;
                last429Family=failure.block==null?kind:failure.block.family;
            }else if(failure.status>=500)increment("5xx");
        }
    }
    private static String lookupFailure(int status,String error){if(status==401||status==403)return "Sessão Spotify sem permissão (HTTP "+status+"). Autorize novamente e use Buscar pendentes.";if(status==429)return error;if(status==0)return "Falha de rede ou tempo esgotado";return "Spotify HTTP "+status+" na busca";}
    private static String join(ArrayList<String> values){StringBuilder b=new StringBuilder();for(String v:values){if(b.length()>0)b.append('\u001f');b.append(v.replace('\u001f',' '));}return b.toString();}
    private void acceptLookup(String kind,String[] album,JSONObject result,Exception error){
        if(lookup==0||closed)return;
        if(error!=null){
            int status=error instanceof SpotifyClient.ApiFailure failure?failure.status:0;
            String message=lookupFailure(status,error.getMessage());
            TextPlaylistNative.lookupFail(lookup,status,TextPlaylistNative.utf8(status==429?"O Spotify pausou esta consulta (HTTP 429)":message));
            if(TextPlaylistNative.lookupFinished(lookup)&&(status==401||status==403||status==429||status==0))stopReason=message;
        }
        else if(kind.equals("artists")){ArrayList<String> pairs=new ArrayList<>();for(Object v:MusicStore.values(MusicStore.array(MusicStore.object(result,"artists"),"items"))){JSONObject a=(JSONObject)v;pairs.add(a.optString("id"));pairs.add(a.optString("name"));if(pairs.size()>=100)break;}TextPlaylistNative.lookupArtists(lookup,pairs.toArray(new String[0]),false);}
        else if(kind.equals("albums")){ArrayList<String> fields=new ArrayList<>();for(Object v:MusicStore.values(MusicStore.array(result,"items"))){JSONObject a=(JSONObject)v;JSONArray images=MusicStore.array(a,"images");fields.add(a.optString("id"));fields.add(a.optString("name"));fields.add(a.optString("album_type"));fields.add(a.optString("release_date"));fields.add(images.length()>0?images.optJSONObject(0).optString("url"):"");if(fields.size()>=250)break;}TextPlaylistNative.lookupAlbums(lookup,fields.toArray(new String[0]),result.has("total")?result.optInt("total",-1):-1);}
        else{JSONArray items=kind.equals("albumTracks")?MusicStore.array(result,"items"):MusicStore.array(MusicStore.object(result,"tracks"),"items");ArrayList<String> fields=new ArrayList<>();ArrayList<JSONObject> maps=new ArrayList<>();
            for(Object v:MusicStore.values(items)){JSONObject item=(JSONObject)v;if(!item.optString("uri").startsWith("spotify:track:")||maps.size()>=60)continue;JSONObject albumObject=MusicStore.object(item,"album");ArrayList<String> names=new ArrayList<>(),ids=new ArrayList<>();
                for(Object a:MusicStore.values(MusicStore.array(item,"artists"))){names.add(((JSONObject)a).optString("name"));ids.add(((JSONObject)a).optString("id"));}
                fields.add(item.optString("id"));fields.add(item.optString("uri"));fields.add(item.optString("name"));fields.add(albumObject.length()>0?albumObject.optString("name"):album[1]);fields.add(albumObject.length()>0?albumObject.optString("album_type"):album[2]);fields.add(albumObject.length()>0?albumObject.optString("release_date"):album[3]);
                fields.add(join(names));fields.add(join(ids));fields.add(String.valueOf(item.optInt("popularity",-1)));fields.add(String.valueOf(item.optInt("duration_ms",0)));fields.add(item.has("is_playable")?(item.optBoolean("is_playable")?"1":"0"):"-1");
                fields.add(MusicStore.object(item,"restrictions").optString("reason"));fields.add(MusicStore.object(item,"linked_from").optString("uri"));
                JSONObject t=MusicStore.spotifyTrack(item);MusicStore.put(t,"artists",new JSONArray(names));MusicStore.put(t,"artistIds",new JSONArray(ids));if(t.optString("album").isEmpty())MusicStore.put(t,"album",album[1]);if(t.optString("image").isEmpty()&&!album[4].isEmpty())MusicStore.put(t,"image",album[4]);MusicStore.put(t,"playable",!"0".equals(fields.get(fields.size()-3)));maps.add(t);}
            int total=kind.equals("albumTracks")&&result.has("total")?result.optInt("total",-1):-1;
            int[] map=TextPlaylistNative.lookupTracks(lookup,fields.toArray(new String[0]),total);if(map!=null)for(int i=0;i<map.length;i++)if(map[i]==pool.length())pool.put(maps.get(i));}
        if(TextPlaylistNative.lookupFinished(lookup)){completeRow();return;}
        // Transient failure: the native lookup asks for a backoff before repeating the same request (+ jitter).
        int backoff=TextPlaylistNative.lookupBackoff(lookup);int id=lookupId,serial=generation;
        main.postDelayed(()->{if(!closed&&generation==serial&&lookupId==id)step();},fixture?0:backoff>0?backoff+(long)(Math.random()*250):350);
    }
    private void applyDecision(Row row){
        String[] d=TextPlaylistNative.lookupDecision(lookup);if(d==null||d.length<5)return;row.match=d[0];row.reason=d[4];JSONArray ordered=new JSONArray();
        for(int i=5;i+6<d.length;i+=7){JSONObject source=pool.optJSONObject(Integer.parseInt(d[i]));if(source==null)continue;try{JSONObject c=new JSONObject(source.toString());c.put("match",d[i+1]).put("matchLabel",d[i+2]).put("safe",d[i+3].equals("1")).put("reason",d[i+4]).put("requestedArtist",d[i+5].equals("1")).put("group",d[i+6]);ordered.put(c);}catch(JSONException ignored){}}
        row.discography=TextPlaylistNative.lookupDiscographyComplete(lookup);
        String[] trace=TextPlaylistNative.lookupTrace(lookup);row.trace=trace==null?new JSONArray():new JSONArray(Arrays.asList(trace));
        row.lookup=row.match.equals("LOOKUP_ERROR")?"error":"done";
        if(row.manual){int found=-1;for(int i=0;i<ordered.length()&&!row.manualUri.isEmpty();i++)if(row.manualUri.equals(ordered.optJSONObject(i).optString("uri"))){found=i;break;}if(found<0&&row.manualTrack!=null){ordered.put(row.manualTrack);found=ordered.length()-1;}row.choice=found;}
        else{row.choice=Integer.parseInt(d[2]);row.selected=d[3].equals("1");}
        row.candidates=ordered;refresh(row);markDuplicate(row);
    }
    private void completeRow(){
        if(lookup==0)return;int index=indexOf(lookupId);Row row=index>=0?rows.get(index):null;if(row!=null)applyDecision(row);
        if(row!=null&&row.selected&&!row.manual)increment("matches_safe");
        String[] resolved=TextPlaylistNative.lookupResolvedArtists(lookup);
        if(row!=null&&!row.match.equals("LOOKUP_ERROR")&&resolved!=null&&resolved.length>0&&resolved[0].equals("1")){
            String key=artistKey(row);long now=SystemClock.elapsedRealtime();
            ArtistPage previous=artistCache.get(key);
            if(!key.isEmpty()&&(previous==null||previous.expires<=now))artistCache.put(key,new ArtistPage(Arrays.copyOfRange(resolved,1,resolved.length),now+(resolved.length==1?60_000:600_000)));
        }
        freeLookup();
        touch();
        if(!stopReason.isEmpty()){autosave();finishSearch("Busca pausada: "+stopReason+" As referências restantes continuam pendentes.");return;}
        if(pass==FAST)increment("fast_checked");
        updateMetrics();
        updateReviewCard(index);int serial=generation;main.postDelayed(()->{if(!closed&&busy&&!syncing&&generation==serial)nextRow(searchCursor+1);},fixture?0:350);
    }
    // ---- V3.1: exit question, drafts, more songs, pinned profile ----------------------------------------
    private static String now(){java.text.SimpleDateFormat f=new java.text.SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss'Z'",Locale.ROOT);f.setTimeZone(TimeZone.getTimeZone("UTC"));return f.format(new Date());}
    private void touch(){if(rows.isEmpty()||!saved.isEmpty())return;dirty=true;if(!autosaveScheduled){autosaveScheduled=true;main.postDelayed(autosaveTask,3000);}}
    private File draftDir(){File d=new File(activity.getFilesDir(),"text-drafts");d.mkdirs();return d;}
    private static JSONObject batch(String id,String label,String print,String mode,JSONArray ids,JSONArray replaced){JSONObject b=new JSONObject();MusicStore.put(b,"batchId",id);MusicStore.put(b,"createdAt",now());MusicStore.put(b,"label",label);MusicStore.put(b,"fingerprint",print);MusicStore.put(b,"mode",mode);MusicStore.put(b,"rows",ids);MusicStore.put(b,"replaced",replaced);return b;}
    /** V3.1 13.1: exactly three actions; outside taps and BACK on this question never discard. */
    private void requestExit(boolean parseAfter){
        if(syncing)return;
        if(!(dirty&&!rows.isEmpty()&&saved.isEmpty()&&(step==1||step==2||parseAfter))){if(parseAfter)parse();else dialog.dismiss();return;}
        AlertDialog q=new AlertDialog.Builder(activity).setTitle(parseAfter?"Trocar a lista em revisão?":"Sair da criação da playlist?").setMessage("Você pode salvar um rascunho e continuar depois. As músicas, escolhas e pendências serão mantidas.")
            .setPositiveButton("Salvar rascunho e sair",null).setNeutralButton("Sair sem salvar",null).setNegativeButton("Continuar editando",null).setCancelable(false).create();
        q.setOnShowListener(x->{
            q.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{if(saveDraft("")){q.dismiss();if(parseAfter)parse();else dialog.dismiss();}else q.setMessage("Não foi possível salvar o rascunho: "+message+"\n\nNada foi descartado.");});
            q.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener(v->{q.dismiss();discardChanges();if(parseAfter)parse();else dialog.dismiss();});
            q.getButton(AlertDialog.BUTTON_NEGATIVE).setOnClickListener(v->q.dismiss());});
        q.show();
    }
    private JSONObject rowJson(Row r){
        JSONObject o=new JSONObject();JSONArray kept=new JSONArray();int choice=r.choice;
        for(int i=0;i<r.candidates.length()&&kept.length()<STORED_CANDIDATES;i++)kept.put(r.candidates.opt(i));
        if(choice>=STORED_CANDIDATES&&choice<r.candidates.length()){kept.put(r.candidates.opt(choice));choice=kept.length()-1;}
        MusicStore.put(o,"requestId",r.id);MusicStore.put(o,"artist",r.artist);MusicStore.put(o,"title",r.title);MusicStore.put(o,"original",r.original);MusicStore.put(o,"batchId",r.batchId);
        MusicStore.put(o,"match",r.match);MusicStore.put(o,"reason",r.reason);MusicStore.put(o,"candidates",kept);MusicStore.put(o,"choice",choice);MusicStore.put(o,"selected",r.selected);
        MusicStore.put(o,"manual",r.manual);MusicStore.put(o,"ignored",r.ignored);MusicStore.put(o,"manualUri",r.manualUri);if(r.manualTrack!=null)MusicStore.put(o,"manualTrack",r.manualTrack);
        MusicStore.put(o,"replacementOf",r.replacementOf);MusicStore.put(o,"replacedBy",r.replacedBy);MusicStore.put(o,"duplicateOf",r.duplicateOf);MusicStore.put(o,"discographyComplete",r.discography);MusicStore.put(o,"trace",r.trace);return o;
    }
    private static Row rowFrom(JSONObject o){Row r=new Row();r.id=o.optInt("requestId");r.artist=o.optString("artist");r.title=o.optString("title");r.original=o.optString("original");r.batchId=o.optString("batchId","b1");
        r.match=o.optString("match","PENDING");r.reason=o.optString("reason");r.candidates=o.optJSONArray("candidates")==null?new JSONArray():o.optJSONArray("candidates");r.choice=o.optInt("choice",-1);r.selected=o.optBoolean("selected");
        r.manual=o.optBoolean("manual");r.ignored=o.optBoolean("ignored");r.manualUri=o.optString("manualUri");r.manualTrack=o.optJSONObject("manualTrack");r.replacementOf=o.optInt("replacementOf");r.replacedBy=o.optInt("replacedBy");
        r.duplicateOf=o.optInt("duplicateOf");r.discography=o.optBoolean("discographyComplete");r.trace=MusicStore.array(o,"trace");
        r.lookup=r.match.equals("PENDING")?"waiting":r.match.equals("LOOKUP_ERROR")?"error":"done";return r;}
    private JSONObject draftJson(){
        JSONObject o=new JSONObject();JSONArray list=new JSONArray();for(Row r:rows)list.put(rowJson(r));
        MusicStore.put(o,"schemaVersion",1);MusicStore.put(o,"draftId",draftId);MusicStore.put(o,"createdAt",createdAt.isEmpty()?now():createdAt);MusicStore.put(o,"updatedAt",now());MusicStore.put(o,"source","Text to Tonalify");
        MusicStore.put(o,"name",draftName);MusicStore.put(o,"format",format);MusicStore.put(o,"defaultArtist",defaultArtist);MusicStore.put(o,"cover",cover);MusicStore.put(o,"market","from_token");MusicStore.put(o,"nextId",nextId);
        MusicStore.put(o,"nextBatch",nextBatch);MusicStore.put(o,"pins",pins);MusicStore.put(o,"batches",batches);MusicStore.put(o,"rows",list);MusicStore.put(o,"publication","not_started");return o;
    }
    /** Temporary file, fsync, then rename: a crash leaves either the old or the new draft, never half of one. */
    private static boolean writeAtomically(File target,byte[] data){
        File tmp=new File(target.getParentFile(),target.getName()+".tmp");
        try(FileOutputStream out=new FileOutputStream(tmp)){out.write(data);out.getFD().sync();}catch(IOException e){tmp.delete();return false;}
        return tmp.renameTo(target)||(target.delete()&&tmp.renameTo(target));
    }
    private boolean saveDraft(String name){
        if(rows.isEmpty()||!saved.isEmpty()){state("Não há revisão em andamento para salvar.");return false;}
        if(!name.trim().isEmpty())draftName=name.trim();if(draftName.isEmpty())draftName="Rascunho de "+new java.text.SimpleDateFormat("dd/MM HH:mm",Locale.ROOT).format(new Date());
        File file=new File(draftDir(),draftId+".json");
        if(!file.exists()&&listDrafts().size()>=MAX_DRAFTS){state("Limite de "+MAX_DRAFTS+" rascunhos. Exclua um rascunho antigo antes de salvar outro.");return false;}
        byte[] data=draftJson().toString().getBytes(java.nio.charset.StandardCharsets.UTF_8);
        if(fixture&&activity.getIntent().getBooleanExtra("textDraftFailWrite",false))data=null;
        if(data==null||!writeAtomically(file,data)){state("Não foi possível salvar o rascunho (espaço ou permissão). Nada foi descartado; tente novamente.");return false;}
        try{if(!new JSONObject(new String(java.nio.file.Files.readAllBytes(file.toPath()),java.nio.charset.StandardCharsets.UTF_8)).optString("draftId").equals(draftId))throw new IOException("verify");}
        catch(Exception e){state("O rascunho não pôde ser conferido depois da gravação. Tente salvar de novo.");return false;}
        new File(draftDir(),draftId+".autosave.json").delete();main.removeCallbacks(autosaveTask);autosaveScheduled=false;dirty=false;state("Rascunho salvo: "+draftName);return true;
    }
    private void autosave(){autosaveScheduled=false;main.removeCallbacks(autosaveTask);if(!dirty||rows.isEmpty()||!saved.isEmpty())return;JSONObject o=draftJson();MusicStore.put(o,"autosave",true);writeAtomically(new File(draftDir(),draftId+".autosave.json"),o.toString().getBytes(java.nio.charset.StandardCharsets.UTF_8));}
    private void discardChanges(){cancelSearch();if(!draftId.isEmpty())new File(draftDir(),draftId+".autosave.json").delete();main.removeCallbacks(autosaveTask);autosaveScheduled=false;rows.clear();batches=new JSONArray();pins=new JSONObject();draftId="";draftName="";dirty=false;step=0;}
    private ArrayList<JSONObject> listDrafts(){
        ArrayList<JSONObject> out=new ArrayList<>();HashMap<String,String> savedAt=new HashMap<>();File[] files=draftDir().listFiles((d,n)->n.endsWith(".json"));if(files==null)return out;
        Arrays.sort(files,(a,b)->Long.compare(b.lastModified(),a.lastModified()));
        for(File f:files){if(f.length()>16*1024*1024)continue;try{JSONObject o=new JSONObject(new String(java.nio.file.Files.readAllBytes(f.toPath()),java.nio.charset.StandardCharsets.UTF_8));if(o.optInt("schemaVersion")!=1)continue;
            boolean recovery=f.getName().endsWith(".autosave.json");int total=0,selected=0,pending=0;
            for(Object v:MusicStore.values(MusicStore.array(o,"rows"))){Row r=rowFrom((JSONObject)v);if(r.replacedBy>0)continue;total++;String sec=section(r);if(sec.equals("selected"))selected++;else if(!sec.equals("ignored"))pending++;}
            if(!recovery)savedAt.put(o.optString("draftId"),o.optString("updatedAt"));
            JSONObject e=new JSONObject();MusicStore.put(e,"id",recovery?o.optString("draftId")+".autosave":o.optString("draftId"));MusicStore.put(e,"draftId",o.optString("draftId"));MusicStore.put(e,"recovery",recovery);
            MusicStore.put(e,"name",recovery?"Recuperação automática: "+(o.optString("name").isEmpty()?"sessão interrompida":o.optString("name")):o.optString("name"));MusicStore.put(e,"updatedAt",o.optString("updatedAt"));
            MusicStore.put(e,"total",total);MusicStore.put(e,"selected",selected);MusicStore.put(e,"pending",pending);out.add(e);}catch(Exception ignored){}}
        // A crash copy older than its saved draft is stale.
        ArrayList<JSONObject> result=new ArrayList<>();for(JSONObject e:out){if(e.optBoolean("recovery")){String at=savedAt.get(e.optString("draftId"));if(at!=null&&at.compareTo(e.optString("updatedAt"))>=0)continue;if(e.optString("draftId").equals(draftId))continue;}result.add(e);}
        return result;
    }
    private boolean loadDraft(String id){
        if(busy||syncing||!id.matches("[A-Za-z0-9-]{8,64}(\\.autosave)?"))return false;
        try{JSONObject o=new JSONObject(new String(java.nio.file.Files.readAllBytes(new File(draftDir(),id+".json").toPath()),java.nio.charset.StandardCharsets.UTF_8));
            if(o.optInt("schemaVersion")!=1||o.optString("draftId").isEmpty())throw new IOException("schema");
            ArrayList<Row> list=new ArrayList<>();int maxId=0;for(Object v:MusicStore.values(MusicStore.array(o,"rows"))){Row r=rowFrom((JSONObject)v);if(r.id<=0||r.title.isEmpty())throw new IOException("row");refresh(r);list.add(r);maxId=Math.max(maxId,r.id);}
            freeLookup();rows.clear();rows.addAll(list);draftId=o.optString("draftId");draftName=o.optString("name");createdAt=o.optString("createdAt");format=o.optInt("format");defaultArtist=o.optString("defaultArtist");cover=o.optString("cover");
            nextId=Math.max(maxId,o.optInt("nextId"));nextBatch=o.optInt("nextBatch",1);pins=o.optJSONObject("pins")==null?new JSONObject():o.optJSONObject("pins");batches=MusicStore.array(o,"batches");saved="";targetId="";clearLookupCache();metrics.clear();families.clear();sawQuota=false;
            dirty=id.endsWith(".autosave");step=1;page=0;filter="all";state("Rascunho aberto: "+(draftName.isEmpty()?"sem nome":draftName)+" • "+rows.size()+" músicas. Escolhas manuais preservadas; use Buscar pendentes para rever o que faltou.");render();return true;
        }catch(Exception e){state("O rascunho está corrompido ou é de uma versão incompatível; ele foi mantido sem alterações.");return false;}
    }
    private void draftsSection(LinearLayout content){
        ArrayList<JSONObject> drafts=listDrafts();if(drafts.isEmpty())return;
        content.addView(ui.title("Continuar rascunho",20));
        for(JSONObject d:drafts){LinearLayout card=ui.column();card.setTag("draft-card");ui.pad(card,10,8);ui.rounded(card,Ui.CARD,12);
            TextView name=ui.title(d.optString("name"),15);if(d.optBoolean("recovery"))name.setTextColor(0xfff3c98a);card.addView(name);
            card.addView(ui.text(d.optInt("total")+" músicas · "+d.optInt("selected")+" selecionadas · "+d.optInt("pending")+" pendentes · "+d.optString("updatedAt").replace('T',' ').substring(0,Math.min(16,d.optString("updatedAt").length())),12,Ui.MUTED));
            LinearLayout buttons=ui.row();String id=d.optString("id");ui.weight(buttons,action("Continuar",()->loadDraft(id)));
            if(!d.optBoolean("recovery"))ui.weight(buttons,action("Renomear",()->{EditText f=field("Nome do rascunho",d.optString("name"),100,false);new AlertDialog.Builder(activity).setTitle("Renomear rascunho").setView(f).setNegativeButton("Cancelar",null).setPositiveButton("Salvar",(x,y)->{renameDraft(id,f.getText().toString());render();}).show();}));
            ui.weight(buttons,action("Excluir",()->new AlertDialog.Builder(activity).setTitle("Excluir rascunho?").setMessage("\""+d.optString("name")+"\" será apagado deste aparelho. Os outros rascunhos e as playlists já salvas não são afetados.").setNegativeButton("Cancelar",null)
                .setPositiveButton("Excluir",(x,y)->{new File(draftDir(),id+".json").delete();if(!id.endsWith(".autosave"))new File(draftDir(),id+".autosave.json").delete();render();}).show()));
            card.addView(buttons);content.addView(card);ui.space(content,6);}
        content.addView(ui.text("Ou cole uma nova lista abaixo para criar outra playlist; os rascunhos acima não são alterados.",12,Ui.MUTED));ui.space(content,12);
    }
    private void renameDraft(String id,String name){if(name.trim().isEmpty()||!id.matches("[A-Za-z0-9-]{8,64}"))return;File f=new File(draftDir(),id+".json");
        try{JSONObject o=new JSONObject(new String(java.nio.file.Files.readAllBytes(f.toPath()),java.nio.charset.StandardCharsets.UTF_8));MusicStore.put(o,"name",name.trim());MusicStore.put(o,"updatedAt",now());writeAtomically(f,o.toString().getBytes(java.nio.charset.StandardCharsets.UTF_8));if(id.equals(draftId))draftName=name.trim();}catch(Exception ignored){}}
    private String[] parseBatch(String text){try{return TextPlaylistNative.parse(TextPlaylistNative.utf8(text),format,TextPlaylistNative.utf8(defaultArtist));}catch(Exception e){state(e.getMessage());return null;}}
    /** "Adicionar mais músicas": same parser; Add (total grows) or Replace pending lines (total kept), with a preview first. */
    private void addSongsDialog(){
        if(busy)return;LinearLayout box=ui.column();ui.pad(box,16,8);
        Spinner mode=spinner(new String[]{"Adicionar ao final (o total cresce)","Substituir pendentes (mantém o total)"},0);mode.setTag("add-mode");box.addView(mode);
        EditText input=field("Artista - Música",fixture?activity.getIntent().getStringExtra("textAppendText")==null?"":activity.getIntent().getStringExtra("textAppendText"):"",64*1024,true);input.setMinLines(4);input.setTag("add-text");box.addView(input);
        TextView preview=ui.text("",13,Ui.TEXT);preview.setTag("add-preview");CheckBox include=new CheckBox(activity);include.setText("Adicionar mesmo assim (repetições intencionais)");include.setTextColor(Ui.TEXT);include.setVisibility(View.GONE);
        LinearLayout pending=ui.column();ArrayList<CheckBox> pendingChecks=new ArrayList<>();
        TextView check=ui.action("Conferir lista",()->{});box.addView(check);box.addView(preview);box.addView(include);box.addView(pending);
        String[][] state=new String[1][];
        check.setOnClickListener(v->{String[] parsed=parseBatch(input.getText().toString());state[0]=parsed;pending.removeAllViews();pendingChecks.clear();if(parsed==null){preview.setText(message);return;}
            HashMap<String,Integer> existing=new HashMap<>();for(int i=0;i<rows.size();i++){Row r=rows.get(i);if(r.replacedBy==0)existing.put(TextPlaylistNative.referenceKey(TextPlaylistNative.utf8(r.artist),TextPlaylistNative.utf8(r.title)),i);}
            int total=0,dups=0;StringBuilder dupText=new StringBuilder();ArrayList<String> pairs=new ArrayList<>();
            for(int i=1;i+2<parsed.length;i+=3){total++;pairs.add(parsed[i]);pairs.add(parsed[i+1]);Integer at=existing.get(TextPlaylistNative.referenceKey(TextPlaylistNative.utf8(parsed[i]),TextPlaylistNative.utf8(parsed[i+1])));if(at!=null){dups++;dupText.append(parsed[i]).append(" - ").append(parsed[i+1]).append(" (linha ").append(at+1).append("); ");}}
            boolean repeated=false;String print=TextPlaylistNative.fingerprint(pairs.toArray(new String[0]));for(Object b:MusicStore.values(batches))repeated|=((JSONObject)b).optString("fingerprint").equals(print);
            preview.setText(total+" referência(s) reconhecida(s) · "+(total-dups)+" nova(s) · "+dups+" já está(ão) na lista"+(repeated?" · esta mesma lista já foi adicionada":"")+(dups>0?"\nJá na lista: "+dupText:""));
            include.setVisibility(dups>0||repeated?View.VISIBLE:View.GONE);
            if(mode.getSelectedItemPosition()==1){int n=0;for(Row r:rows){String sec=section(r);if(sec.equals("selected")||sec.equals("replaced"))continue;CheckBox c=new CheckBox(activity);c.setText(r.artist+" - "+r.title+" ("+sec+")");c.setTextColor(Ui.TEXT);c.setTag(r.id);c.setChecked(n++<total-dups);pendingChecks.add(c);pending.addView(c);}}
        });
        ScrollView scroll=new ScrollView(activity);scroll.addView(box);
        AlertDialog d=new AlertDialog.Builder(activity).setTitle("Adicionar mais músicas a esta playlist").setView(scroll).setNegativeButton("Cancelar",null).setPositiveButton("Adicionar à playlist atual",null).create();
        d.setOnShowListener(x->d.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
            if(state[0]==null){check.performClick();if(state[0]==null)return;}
            ArrayList<Integer> targets=new ArrayList<>();for(CheckBox c:pendingChecks)if(c.isChecked())targets.add((Integer)c.getTag());
            if(addBatch(state[0],mode.getSelectedItemPosition()==1?"replace":"add",targets,include.isChecked()))d.dismiss();else preview.setText(message);}));
        d.show();
    }
    private boolean addBatch(String[] parsed,String mode,ArrayList<Integer> targets,boolean includeDuplicates){
        if(busy||syncing||!saved.isEmpty()||rows.isEmpty())return false;
        HashSet<String> existing=new HashSet<>();for(Row r:rows)if(r.replacedBy==0)existing.add(TextPlaylistNative.referenceKey(TextPlaylistNative.utf8(r.artist),TextPlaylistNative.utf8(r.title)));
        ArrayList<String> pairs=new ArrayList<>();for(int i=1;i+2<parsed.length;i+=3){pairs.add(parsed[i]);pairs.add(parsed[i+1]);}
        if(pairs.isEmpty()){state("Nenhuma música reconhecida na nova lista.");return false;}
        String print=TextPlaylistNative.fingerprint(pairs.toArray(new String[0]));boolean repeated=false;for(Object b:MusicStore.values(batches))repeated|=((JSONObject)b).optString("fingerprint").equals(print);
        if(repeated&&!includeDuplicates){state("Esta mesma lista já foi adicionada. Marque \"Adicionar mesmo assim\" para repetir.");return false;}
        if(mode.equals("replace")&&targets.isEmpty())for(Row r:rows){String sec=section(r);if(!sec.equals("selected")&&!sec.equals("replaced"))targets.add(r.id);}
        String id="b"+(++nextBatch);JSONArray ids=new JSONArray(),replaced=new JSONArray();HashSet<Integer> created=new HashSet<>();int skipped=0;
        for(int i=1;i+2<parsed.length;i+=3){
            if(!includeDuplicates&&existing.contains(TextPlaylistNative.referenceKey(TextPlaylistNative.utf8(parsed[i]),TextPlaylistNative.utf8(parsed[i+1])))){skipped++;continue;}
            if(rows.size()>=500+count("replaced")){state("Limite de 500 músicas por playlist do Text to Tonalify.");break;}
            Row r=new Row();r.id=++nextId;r.artist=parsed[i];r.title=parsed[i+1];r.original=parsed[i+2];r.batchId=id;refresh(r);int position=rows.size();
            while(mode.equals("replace")&&!targets.isEmpty()){int at=indexOf(targets.remove(0));if(at<0)continue;Row old=rows.get(at);String sec=section(old);if(sec.equals("selected")||sec.equals("replaced"))continue;
                // The original stays as "Substituída" for audit and undo; the new line takes its position.
                old.replacedBy=r.id;refresh(old);r.replacementOf=old.id;position=at+1;JSONObject pair=new JSONObject();MusicStore.put(pair,"old",old.id);MusicStore.put(pair,"new",r.id);replaced.put(pair);break;}
            rows.add(position,r);ids.put(r.id);created.add(r.id);
        }
        batches.put(batch(id,"Lote "+(batches.length()+1),print,mode,ids,replaced));touch();filter="batch";page=0;
        state(ids.length()+" música(s) adicionada(s)"+(replaced.length()>0?", "+replaced.length()+" substituindo pendentes":"")+(skipped>0?"; "+skipped+" duplicada(s) ignorada(s)":"")+". Buscando só as novas…");
        startSearch(created);return true;
    }
    private void undoLastBatch(){
        if(busy||syncing||batches.length()<2)return;JSONObject b=(JSONObject)batches.remove(batches.length()-1);HashSet<Integer> ids=new HashSet<>();for(Object v:MusicStore.values(MusicStore.array(b,"rows")))ids.add(((Number)v).intValue());
        for(int i=rows.size()-1;i>=0;i--)if(ids.contains(rows.get(i).id))rows.remove(i);
        for(Object v:MusicStore.values(MusicStore.array(b,"replaced"))){int at=indexOf(((JSONObject)v).optInt("old"));if(at>=0){rows.get(at).replacedBy=0;refresh(rows.get(at));}}
        touch();filter="all";state("Última importação desfeita ("+ids.size()+" música(s)). As escolhas dos lotes anteriores foram mantidas.");render();
    }
    /** Same track URI already selected on an earlier line from another batch: not selected twice by accident (V3.1 14.3). */
    private void markDuplicate(Row row){
        if(row.manual||!row.selected||row.choice<0||row.choice>=row.candidates.length())return;String uri=row.candidates.optJSONObject(row.choice).optString("uri");
        for(int i=0;i<rows.size();i++){Row o=rows.get(i);if(o==row||o.replacedBy>0||!o.selected||o.choice<0||o.choice>=o.candidates.length()||o.batchId.equals(row.batchId))continue;
            if(!uri.equals(o.candidates.optJSONObject(o.choice).optString("uri")))continue;
            row.selected=false;row.duplicateOf=o.id;row.reason="Já está na playlist (linha "+(i+1)+": "+o.artist+" — "+o.title+"). Marque para adicionar mesmo assim.";refresh(row);return;}
    }
    /** V3 section 3: the user fixes one Spotify profile for every line of that artist in this list. */
    private void pinArtist(int n,int candidate){
        Row r=rows.get(n);JSONObject t=r.candidates.optJSONObject(candidate);if(t==null)return;JSONArray names=t.optJSONArray("artists"),ids=t.optJSONArray("artistIds");if(names==null||ids==null)return;
        String id="",name="";for(int i=0;i<names.length()&&i<ids.length();i++)if(TextPlaylistNative.normalize(TextPlaylistNative.utf8(names.optString(i))).equals(TextPlaylistNative.normalize(TextPlaylistNative.utf8(r.artist)))){id=ids.optString(i);name=names.optString(i);break;}
        if(!id.matches("[A-Za-z0-9]{22}"))return;String key=TextPlaylistNative.normalize(TextPlaylistNative.utf8(r.artist));JSONObject pin=new JSONObject();MusicStore.put(pin,"id",id);MusicStore.put(pin,"name",name);MusicStore.put(pin,"album",t.optString("album"));MusicStore.put(pins,key,pin);
        HashSet<Integer> again=new HashSet<>();for(Row o:rows)if(o.replacedBy==0&&!o.manual&&!o.selected&&TextPlaylistNative.normalize(TextPlaylistNative.utf8(o.artist)).equals(key))again.add(o.id);
        touch();state("Cadastro de "+name+" fixado para esta lista (álbum "+t.optString("album")+").");if(!again.isEmpty()&&!busy)startSearch(again);else render();
    }
    // ---- 0.27.0: search log ----------------------------------------------------------------------------
    private static String clean(String value){return value.replace('\u001f',' ').replace('\u001e',' ');}
    /** Same text as Windows: this only hands the review over to the shared C++ core. */
    private byte[] searchLog(){
        int limited=0;for(String key:new String[]{"429_quota","429_rate","429_endpoint","429_unknown"})limited+=metrics.getOrDefault(key,0);
        String[] info={draftName,"Tonalify "+BuildConfig.VERSION_NAME+" (Android)",new java.text.SimpleDateFormat("dd/MM/yyyy HH:mm",Locale.ROOT).format(new Date()),
            String.valueOf(metrics.getOrDefault("requests_attempted",0)),String.valueOf(limited)};
        ArrayList<String> fields=new ArrayList<>(rows.size()*TextPlaylistNative.LOG_FIELDS);
        for(Row r:rows){
            StringBuilder trace=new StringBuilder(),found=new StringBuilder();
            for(Object step:MusicStore.values(r.trace)){if(trace.length()>0)trace.append('\u001f');trace.append(clean(String.valueOf(step)));}
            for(int n=0;n<r.candidates.length();n++){if(n>0)found.append('\u001e');
                // The log shows the closest three and the chosen one; the others only count.
                JSONObject c=r.candidates.optJSONObject(n);if(c==null||n>=3&&n!=r.choice)continue;
                String[] parts={c.optString("title"),c.optString("artist"),c.optString("album"),c.optInt("year")>0?c.optString("year"):"",c.optString("uri"),c.optString("matchLabel"),c.optString("reason")};
                for(int i=0;i<parts.length;i++){if(i>0)found.append('\u001f');found.append(clean(parts[i]));}}
            Collections.addAll(fields,r.artist,r.title,r.original==null?"":r.original,section(r),r.match,r.status,r.reason==null?"":r.reason,trace.toString(),String.valueOf(r.choice),found.toString());
        }
        return TextPlaylistNative.searchLog(info,fields.toArray(new String[0]));
    }
    private void downloadLog(){
        if(busy||rows.isEmpty())return;
        String name=TextPlaylistNative.searchLogName(draftName,new java.text.SimpleDateFormat("yyyy-MM-dd HH'h'mm",Locale.ROOT).format(new Date()));
        try{pendingLog=searchLog();pendingLogOwner=new WeakReference<>(this);
            activity.startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("text/plain").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,name),LOG_REQUEST);
        }catch(ActivityNotFoundException missing){pendingLog=null;logDone(activity,"Este aparelho não tem um seletor de arquivos para salvar o log.");}
        catch(RuntimeException failed){pendingLog=null;logDone(activity,"Não foi possível montar o log da busca.");}
    }
    static void logResult(Activity a,int request,int result,Intent data){
        if(request!=LOG_REQUEST)return;byte[] bytes=pendingLog;pendingLog=null;
        if(result!=Activity.RESULT_OK||data==null||data.getData()==null)return;
        Uri uri=data.getData();Context app=a.getApplicationContext();
        new Thread(()->{
            boolean saved=false;
            // The picker already created the file: without the text (the app was closed meanwhile) an empty one must not stay.
            // Only an empty file is removed; the person may have picked one of theirs to overwrite.
            if(bytes!=null)try(OutputStream out=app.getContentResolver().openOutputStream(uri,"wt")){if(out!=null){out.write(bytes);out.flush();saved=true;}}catch(IOException|RuntimeException ignored){}
            if(!saved)try(ParcelFileDescriptor file=app.getContentResolver().openFileDescriptor(uri,"r")){if(file!=null&&file.getStatSize()==0)android.provider.DocumentsContract.deleteDocument(app.getContentResolver(),uri);}catch(Exception ignored){}
            boolean ok=saved;new Handler(Looper.getMainLooper()).post(()->logDone(app,ok?"Log da busca salvo.":"Não foi possível salvar o log da busca. Escolha outra pasta e tente novamente."));
        },"tonal-search-log").start();
    }
    /** The notice may be showing the Spotify wait, so the result also appears as a toast. */
    private static void logDone(Context context,String text){
        Toast.makeText(context,text,Toast.LENGTH_LONG).show();TextPlaylistWizard w=pendingLogOwner.get();if(w!=null&&!w.closed&&!w.busy)w.state(text);
    }
    private void details(){LinearLayout content=ui.column();content.addView(ui.title("A sua identidade",23));
        ArrayList<String> destinations=new ArrayList<>();destinations.add("Criar uma nova playlist");int chosen=0;for(int i=0;i<targets.size();i++){JSONObject target=targets.get(i);destinations.add(target.optString("name"));if(target.optString("id").equals(targetId))chosen=i+1;}destinationInput=spinner(destinations.toArray(new String[0]),chosen);destinationInput.setTag("import-target-playlist");content.addView(destinationInput);content.addView(ui.text("Ao escolher uma playlist existente, as músicas serão acrescentadas ao final, sem substituir o conteúdo atual. Uma cópia local das adições fica neste aparelho.",13,Ui.ACCENT_SOFT));
        nameInput=field("Nome da playlist",name,100,false);descriptionInput=field("Descrição (opcional)",description,300,true);descriptionInput.setMinLines(3);content.addView(nameInput);content.addView(descriptionInput);
        ImageView image=new ImageView(activity);image.setScaleType(ImageView.ScaleType.FIT_CENTER);if(!cover.isEmpty()){byte[] bytes=Base64.decode(cover.substring(cover.indexOf(',')+1),Base64.DEFAULT);image.setImageBitmap(BitmapFactory.decodeByteArray(bytes,0,bytes.length));}else image.setImageDrawable(new Ui.Symbol("image",Ui.MUTED));content.addView(image,new LinearLayout.LayoutParams(-1,ui.dp(180)));
        LinearLayout choices=ui.row();ui.weight(choices,action("Escolher capa…",()->{collectDetails();pendingCover=new WeakReference<>(this);Intent i=new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("image/*").addCategory(Intent.CATEGORY_OPENABLE);activity.startActivityForResult(i,COVER_REQUEST);}));ui.weight(choices,action("Remover capa",()->{collectDetails();cover="";render();}));content.addView(choices);deduplicateInput=new CheckBox(activity);deduplicateInput.setText("Remover músicas repetidas");deduplicateInput.setTextColor(Ui.TEXT);deduplicateInput.setChecked(deduplicate);content.addView(deduplicateInput);content.addView(ui.text("A playlist é salva neste aparelho primeiro. Você escolhe depois se deseja copiá-la para sua conta Spotify.",14,Ui.MUTED));scroll(content);
    }
    private void collectDetails(){if(step==2&&nameInput!=null){name=nameInput.getText().toString().trim();description=descriptionInput.getText().toString();deduplicate=deduplicateInput.isChecked();int target=destinationInput==null?0:destinationInput.getSelectedItemPosition();targetId=target>0&&target-1<targets.size()?targets.get(target-1).optString("id"):"";}}
    private void saveLocal(){
        collectDetails();
        autosave();
        JSONArray selected=new JSONArray(),audit=new JSONArray();
        HashSet<String> seen=new HashSet<>();
        for(Row row:rows){
            if(row.replacedBy!=0||!row.selected||row.choice<0)continue;
            JSONObject track=row.candidates.optJSONObject(row.choice);
            if(track==null||(deduplicate&&!seen.add(track.optString("uri"))))continue;
            selected.put(track);
            JSONObject entry=new JSONObject();
            MusicStore.put(entry,"requested",row.artist+" - "+row.title);
            MusicStore.put(entry,"uri",track.optString("uri"));
            MusicStore.put(entry,"match",track.optString("match"));
            MusicStore.put(entry,"reason",(row.manual?"Escolha manual: ":"")+track.optString("reason")+
                    (row.replacementOf>0?" (substitui a referência "+row.replacementOf+")":""));
            MusicStore.put(entry,"manual",row.manual);
            audit.put(entry);
        }
        try{
            boolean partial=count("pending")>0;
            String importId=draftId;
            if(partial&&selected.length()>0){
                if(!saveDraft(name))return;
                StringBuilder identity=new StringBuilder(draftId).append('\n').append(targetId);
                for(Object track:MusicStore.values(selected))identity.append('\n').append(((JSONObject)track).optString("uri"));
                importId=UUID.nameUUIDFromBytes(identity.toString().getBytes(java.nio.charset.StandardCharsets.UTF_8)).toString();
            }
            boolean existing=!importId.isEmpty()&&store.playlist(importId).length()>0;
            saved=store.importPlaylist(name,description,cover,selected,audit,importId,targetId);
            busy=true;
            state("Confirmando gravação local…");render();
            int serial=generation;
            String id=saved,completedDraft=draftId;
            store.persist(ok->{
                if(!ok&&!existing)store.delete(id);
                if(ok&&!partial&&!completedDraft.isEmpty()){
                    new File(draftDir(),completedDraft+".json").delete();
                    new File(draftDir(),completedDraft+".autosave.json").delete();
                }
                if(closed||generation!=serial)return;
                if(ok){
                    step=3;
                    main.removeCallbacks(autosaveTask);autosaveScheduled=false;dirty=false;
                    finish(partial?"Selecionadas salvas no Tonalify. A lista completa continua em Continuar rascunho.":"Playlist salva no Tonalify. Deseja salvar também na conta Spotify?");
                }else{
                    saved="";
                    finish(store.lastStorageError+". O rascunho continua disponível para tentar novamente.");
                }
            });
        }catch(Exception error){state(error.getMessage());}
    }
    private JSONObject saved(){return store.playlist(saved);}
    private void patch(Object... values){JSONObject p=new JSONObject();for(int i=0;i<values.length;i+=2)MusicStore.put(p,String.valueOf(values[i]),values[i+1]);store.patchPlaylist(saved,p);}
    private void complete(){JSONObject p=saved();LinearLayout content=ui.column();content.addView(ui.title(p.optString("name"),25));content.addView(ui.text(p.optString("description"),15,Ui.MUTED));content.addView(ui.text(MusicStore.array(p,"tracks").length()+" músicas • salvas neste aparelho",15,Ui.BLUE));content.addView(action("Ouvir / abrir playlist local",()->{dialog.dismiss();MusicPanel.showPlaylist(activity,api,saved);}));ui.space(content,20);content.addView(ui.title(p.optBoolean("appendMode")?"Adicionar à playlist Spotify existente":"Salvar também no Spotify?",22));visibilityInput=spinner(new String[]{"Fora do meu perfil","No meu perfil"},p.optBoolean("spotifyPublic")?1:0);visibilityInput.setEnabled(!busy&&p.optString("spotifyId").isEmpty());visibilityInput.setVisibility(p.optBoolean("appendMode")?View.GONE:View.VISIBLE);content.addView(visibilityInput);content.addView(action(p.optBoolean("appendMode")?"Adicionar músicas à playlist":p.optString("spotifyId").isEmpty()?"Salvar também no Spotify":"Concluir / conferir envio",()->sync(visibilityInput.getSelectedItemPosition()==1)));if(!p.optBoolean("appendMode")){TextView note=ui.text("Pela API, o Spotify só decide se a playlist aparece no seu perfil. Para que ninguém a abra pelo link, deixe-a privada no app do Spotify (menu ⋯ da playlist → Tornar privada).",13,Ui.MUTED);note.setTag("text-playlist-privacy-note");content.addView(note);}if(p.optString("spotifyId").matches("[A-Za-z0-9]{22}")){View open=action("Abrir no Spotify",()->openInSpotify(p.optString("spotifyId")));open.setTag("text-playlist-open-spotify");open.setEnabled(!busy);content.addView(open);};
        if(message.contains("403")||message.contains("401")||message.contains("Autorize"))content.addView(action("Autorizar permissões…",()->activity.authorizeTextPlaylist()));
        if(p.optBoolean("cloudUncertain")&&p.optString("spotifyId").isEmpty())content.addView(action("Já conferi a conta; permitir nova criação…",()->new AlertDialog.Builder(activity).setTitle("Conferiu sua Biblioteca Spotify?").setMessage("A resposta pode ter se perdido após a criação. Só continue se conferiu a conta e deseja permitir uma nova playlist.").setNegativeButton("Cancelar",null).setPositiveButton("Conferi",(d,w)->{patch("cloudUncertain",false);state("Verificação confirmada. Solicite uma nova cópia se desejar.");render();}).show()));
        content.addView(ui.text("O envio é uma cópia. Sua coleção local permanece salva se a rede ou a API falhar. A capa exige permissão de imagens na conta.",13,Ui.MUTED));scroll(content);
    }
    private void call(String method,String path,String payload,String mime,java.util.function.Consumer<JSONObject> result,java.util.function.Consumer<String> failure){
        call(method,path,payload,mime,result,(status,error)->failure.accept(error));
    }
    private void call(String method,String path,String payload,String mime,java.util.function.Consumer<JSONObject> result,java.util.function.BiConsumer<Integer,String> failure){int serial=generation;Runnable send=()->{if(closed||generation!=serial)return;if(fixture){main.postDelayed(()->{if(!closed&&generation==serial)fixtureCall(method,path,payload,mime,result,error->failure.accept(0,error));},30);return;}api.importCall(method,path,payload,mime,result,failure,()->!closed&&generation==serial);};if(method.equals("GET"))send.run();else store.persist(ok->{if(closed||generation!=serial)return;if(ok)send.run();else finish("Não foi possível confirmar a gravação local. O envio foi interrompido. Confira o espaço em disco e faça backup.");});}
    private static String fixtureArtistId(String artist){return String.format(Locale.ROOT,"%022d",Math.abs((long)artist.hashCode()));}
    private JSONObject fixtureTrack(String artist,String title)throws Exception{return new JSONObject().put("uri","spotify:track:"+String.format(Locale.ROOT,"%022d",Math.abs((long)(artist+"|"+title).hashCode()))).put("name",title).put("artists",new JSONArray().put(new JSONObject().put("name",artist).put("id",fixtureArtistId(artist)))).put("album",new JSONObject().put("name","Coleção de teste nativo"));}
    private JSONObject fixtureLookup(String kind,String path,Row row){try{
        if(kind.equals("artists"))return new JSONObject().put("artists",new JSONObject().put("items",new JSONArray().put(new JSONObject().put("id",fixtureArtistId(row.artist)).put("name",row.artist))));
        if(kind.equals("albums")||kind.equals("albumTracks"))return new JSONObject().put("items",new JSONArray());
        if(activity.getIntent().getBooleanExtra("textPlaylistMissing",false)&&row.title.equals("Shove"))return new JSONObject().put("tracks",new JSONObject().put("items",new JSONArray()));
        if(activity.getIntent().getBooleanExtra("textPlaylistUncertain",false)&&row.title.equals("Música 2"))return new JSONObject().put("tracks",new JSONObject().put("items",new JSONArray().put(fixtureTrack(row.artist,"Música 2 - Live"))));
        return new JSONObject().put("tracks",new JSONObject().put("items",new JSONArray().put(fixtureTrack("Karaoke Tribute",row.title).put("popularity",99)).put(fixtureTrack(row.artist,row.title))));
    }catch(Exception impossible){throw new AssertionError(impossible);}}
    private void fixtureCall(String method,String path,String payload,String mime,java.util.function.Consumer<JSONObject> result,java.util.function.Consumer<String> failure){try{
        JSONObject out=new JSONObject();if(method.equals("POST")&&path.equals("me/playlists")){fixtureCreates++;fixtureWrites++;fixturePublic=true;/* simula o Spotify ignorando "public": false */out.put("id","abcdefghijklmnopqrstuv");}
        else if(method.equals("GET")&&path.equals("playlists/abcdefghijklmnopqrstuv?fields=public")){out.put("public",fixturePublic);}
        else if(method.equals("PUT")&&path.equals("playlists/abcdefghijklmnopqrstuv")){JSONObject o=new JSONObject(payload);if(o.length()!=1||!o.has("public"))throw new IOException("fixture visibility payload");fixtureWrites++;fixtureVisibilityPuts++;fixturePublic=o.getBoolean("public");}
        else if(method.equals("GET")){JSONArray items=new JSONArray();for(String uri:fixtureRemote)items.put(new JSONObject().put("item",new JSONObject().put("uri",uri)));out.put("items",items);}
        else if(path.endsWith("/items")){fixtureWrites++;if(method.equals("PUT")){fixturePuts++;fixtureRemote.clear();}for(Object uri:MusicStore.values(new JSONObject(payload).getJSONArray("uris")))fixtureRemote.add(String.valueOf(uri));if(activity.getIntent().getBooleanExtra("textPlaylistDropBatch",false)&&!fixtureDropped){fixtureDropped=true;failure.accept("Spotify HTTP 503: resposta de teste perdida");fixtureReceipt();return;}}
        else if(path.endsWith("/images")){fixtureWrites++;fixtureMime=mime;if(payload.length()>256*1024)throw new IOException("fixture cover limit");}
        result.accept(out);fixtureReceipt();
    }catch(Exception error){failure.accept(error.getMessage());}}
    private void fixtureReceipt(){if(!fixture)return;try{JSONObject report=new JSONObject().put("fixture",true).put("native_cpp",true).put("real_spotify_writes",0).put("local_id",saved).put("local_tracks",MusicStore.array(saved(),"tracks").length()).put("description",saved().optString("description")).put("has_cover",!saved().optString("cover").isEmpty()).put("cloud_creates",fixtureCreates).put("cloud_puts",fixturePuts).put("append_mode",saved().optBoolean("appendMode")).put("append_base",MusicStore.array(saved(),"appendBase").length()).put("cloud_writes",fixtureWrites).put("cloud_items",fixtureRemote.size()).put("cover_mime",fixtureMime).put("public",fixturePublic).put("visibility_puts",fixtureVisibilityPuts).put("uncertain",saved().optBoolean("cloudUncertain")).put("message",message);java.nio.file.Files.write(new File(activity.getExternalFilesDir(null),"text-playlist-tests.json").toPath(),report.toString(2).getBytes(java.nio.charset.StandardCharsets.UTF_8));}catch(Exception ignored){}}

    private void finish(String text){busy=syncing=false;state(text);render();fixtureReceipt();}
    private void sync(boolean publicPlaylist){if(busy||saved.isEmpty())return;JSONObject p=saved();upload=store.resolve(MusicStore.array(p,"tracks"));if(upload.length()==0)return;cloudId=p.optString("spotifyId");cursor=Math.max(0,Math.min(upload.length(),p.optInt("syncedCount")));++generation;busy=syncing=true;state("Copiando para o Spotify…");render();
        if(!cloudId.isEmpty()){if(!cloudId.matches("[A-Za-z0-9]{22}")){finish("Identificação da playlist Spotify inválida");return;}verifyPages=0;if(p.optBoolean("appendMode")||p.optBoolean("cloudUncertain"))verify("playlists/"+cloudId+"/items?limit=50",new ArrayList<>());else batch();return;}
        if(p.optBoolean("cloudUncertain")){finish("O envio anterior não confirmou a criação. Confira sua Biblioteca Spotify antes de criar outra cópia.");return;}
        JSONObject body=new JSONObject();MusicStore.put(body,"name",p.optString("name"));MusicStore.put(body,"description",p.optString("description"));MusicStore.put(body,"public",publicPlaylist);patch("cloudUncertain",true,"spotifyPublic",publicPlaylist);
        call("POST","me/playlists",body.toString(),"application/json",result->{String id=result.optString("id");if(!id.matches("[A-Za-z0-9]{22}")){finish("O Spotify não confirmou a identificação da playlist. Confira a conta antes de repetir.");return;}cloudId=id;cursor=0;patch("spotifyId",id,"syncedCount",0,"cloudUncertain",false);batch();},(status,error)->{if(status>=400&&status<500)patch("cloudUncertain",false);finish(error+" Sua playlist local continua salva.");});
    }
    private void verify(String path,ArrayList<String> remote){if(++verifyPages>12){finish("Não foi possível conferir a paginação. Nenhuma faixa extra foi enviada.");return;}call("GET",path,null,null,result->{for(Object v:MusicStore.values(MusicStore.array(result,"items"))){JSONObject item=(JSONObject)v,t=item.optJSONObject("item");if(t==null)t=item.optJSONObject("track");remote.add(t==null?"":t.optString("uri"));}
        JSONObject state=saved();boolean append=state.optBoolean("appendMode");if(!append&&remote.size()>upload.length()){finish("A playlist Spotify foi alterada. Confira seu conteúdo antes de continuar.");return;}
        String next=result.optString("next");if(!next.isEmpty()&&!next.equals("null")){verify(next,remote);return;}
        if(append){
            ArrayList<String> base=new ArrayList<>();for(Object value:MusicStore.values(MusicStore.array(state,"appendBase")))base.add(String.valueOf(value));
            if(!state.optBoolean("appendBaseReady")){cursor=0;patch("appendBase",new JSONArray(remote),"appendBaseReady",true,"syncedCount",0,"cloudUncertain",false);batch();return;}
            if(remote.size()<base.size()||remote.size()>base.size()+upload.length()){finish("A playlist Spotify mudou desde o início da adição. Confira seu conteúdo antes de continuar.");return;}
            for(int i=0;i<base.size();i++)if(!remote.get(i).equals(base.get(i))){finish("A parte original da playlist Spotify mudou. Nenhuma faixa extra foi enviada.");return;}
            int received=remote.size()-base.size();for(int i=0;i<received;i++)if(!remote.get(base.size()+i).equals(upload.optJSONObject(i).optString("uri"))){finish("As adições confirmadas no Spotify divergem desta retomada. Confira a playlist antes de continuar.");return;}
            cursor=received;patch("syncedCount",cursor,"cloudUncertain",false);batch();return;
        }
        for(int i=0;i<remote.size();i++)if(!remote.get(i).equals(upload.optJSONObject(i).optString("uri"))){finish("A ordem no Spotify mudou. Nenhuma faixa extra foi enviada.");return;}cursor=remote.size();patch("syncedCount",cursor,"cloudUncertain",false);batch();},this::finish);}
    private void batch(){if(cursor>=upload.length()){patch("cloudComplete",true);uploadCover();return;}JSONArray uris=new JSONArray();for(int i=cursor;i<Math.min(cursor+100,upload.length());i++)uris.put(upload.optJSONObject(i).optString("uri"));JSONObject body=new JSONObject();MusicStore.put(body,"uris",uris);int end=cursor+uris.length();patch("cloudUncertain",true);state("Spotify • enviando "+(cursor+1)+"–"+end+" / "+upload.length());call(saved().optBoolean("appendMode")||cursor>0?"POST":"PUT","playlists/"+cloudId+"/items",body.toString(),"application/json",r->{cursor=end;patch("syncedCount",cursor,"cloudUncertain",false);batch();},error->finish(error+". Sua playlist local está salva. Na próxima tentativa, o conteúdo será conferido antes de continuar."));}
    private void uploadCover(){if(saved().optBoolean("appendMode")){finish("Músicas adicionadas à playlist Spotify existente. A cópia local das adições continua salva.");return;}if(cover.isEmpty()||saved().optBoolean("coverSynced")){confirmVisibility("Playlist salva no Tonalify e no Spotify.",false);return;}call("PUT","playlists/"+cloudId+"/images",cover.substring(cover.indexOf(',')+1),"image/jpeg",r->{patch("coverSynced",true);confirmVisibility("Playlist e capa salvas no Tonalify e no Spotify.",false);},error->confirmVisibility("Músicas copiadas. Capa pendente: "+error+". Autorize imagens e conclua o envio novamente.",false));}
    /** "public" da Web API = aparece no perfil e na busca. O Spotify pode ignorar o valor enviado na criação: relê, corrige
     *  uma vez com PUT e relê. Privacidade do app do Spotify (ninguém abre pelo link) não existe na Web API. */
    private void confirmVisibility(String text,boolean corrected){boolean wanted=saved().optBoolean("spotifyPublic");if(!corrected)state("Conferindo no Spotify se a playlist ficou no seu perfil…");
        call("GET","playlists/"+cloudId+"?fields=public",null,null,result->{
            if(!(result.opt("public") instanceof Boolean)){finish(text+" Não foi possível conferir agora se ela ficou no seu perfil do Spotify.");return;}
            boolean now=result.optBoolean("public");
            if(now!=wanted&&!corrected){JSONObject body=new JSONObject();MusicStore.put(body,"public",wanted);
                call("PUT","playlists/"+cloudId,body.toString(),"application/json",r->confirmVisibility(text,true),error->finish(text+" O Spotify não aplicou a escolha de perfil: "+error));return;}
            patch("spotifyPublic",now);
            if(now==wanted&&!now)finish(text+" Ela ficou fora do seu perfil. A API do Spotify não torna playlists privadas: quem tiver o link ainda pode abri-la. Para ninguém mais ver, use Abrir no Spotify e escolha Tornar privada no menu ⋯ da playlist.");
            else if(now==wanted)finish(text+" Ela aparece no seu perfil do Spotify.");
            else finish(text+(now?" O Spotify manteve a playlist no seu perfil mesmo depois do pedido. Use Abrir no Spotify para ajustar.":" O Spotify deixou a playlist fora do seu perfil mesmo depois do pedido. Use Abrir no Spotify para ajustar."));
        },error->finish(text+" Não foi possível conferir agora se ela ficou no seu perfil do Spotify."));}
    private void openInSpotify(String id){if(fixture){state("Abrir no Spotify: spotify:playlist:"+id);render();return;}
        Intent app=new Intent(Intent.ACTION_VIEW,Uri.parse("spotify:playlist:"+id));
        try{activity.startActivity(app);}catch(ActivityNotFoundException missing){
            try{activity.startActivity(new Intent(Intent.ACTION_VIEW,Uri.parse("https://open.spotify.com/playlist/"+id)));}catch(ActivityNotFoundException none){state("Nenhum app abre links do Spotify neste aparelho.");render();}}}
    static void photoResult(Activity a,int request,int result,Intent data){if(request!=COVER_REQUEST||result!=Activity.RESULT_OK||data==null||data.getData()==null)return;TextPlaylistWizard w=pendingCover.get();if(w==null||w.closed||w.activity!=a)return;Uri uri=data.getData();w.busy=true;w.state("Preparando capa…");int serial=w.generation;w.api.worker.execute(()->{try{
        ByteArrayOutputStream bytes=new ByteArrayOutputStream();try(InputStream in=a.getContentResolver().openInputStream(uri)){byte[] block=new byte[8192];int n;while((n=in.read(block))!=-1){if(bytes.size()+n>16*1024*1024)throw new IOException("Imagem maior que 16 MiB");bytes.write(block,0,n);}}byte[] source=bytes.toByteArray();BitmapFactory.Options o=new BitmapFactory.Options();o.inJustDecodeBounds=true;BitmapFactory.decodeByteArray(source,0,source.length,o);if(o.outWidth<=0||o.outHeight<=0||(long)o.outWidth*o.outHeight>16000000)throw new IOException("Escolha uma imagem com até 16 megapixels");o.inSampleSize=1;while(o.outWidth/o.inSampleSize>512||o.outHeight/o.inSampleSize>512)o.inSampleSize*=2;o.inJustDecodeBounds=false;Bitmap bitmap=BitmapFactory.decodeByteArray(source,0,source.length,o);if(bitmap==null)throw new IOException("Não foi possível ler a imagem");ByteArrayOutputStream jpeg=new ByteArrayOutputStream();bitmap.compress(Bitmap.CompressFormat.JPEG,80,jpeg);bitmap.recycle();String encoded=Base64.encodeToString(jpeg.toByteArray(),Base64.NO_WRAP);if(encoded.length()>256*1024)throw new IOException("Capa muito grande; escolha uma imagem menor");a.runOnUiThread(()->{if(!w.closed&&w.generation==serial){w.cover="data:image/jpeg;base64,"+encoded;w.busy=false;w.state("Capa pronta");w.render();}});
    }catch(Exception error){a.runOnUiThread(()->{if(!w.closed){w.busy=false;w.state(error.getMessage());w.render();}});}});}
}
