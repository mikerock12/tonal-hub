package app.tonal.android;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.util.Base64;
import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.security.*;
import java.util.concurrent.*;
import java.util.function.Consumer;
import java.util.function.BooleanSupplier;
import java.util.function.BiConsumer;
import org.json.*;

final class SpotifyClient {
    static final String REDIRECT="http://127.0.0.1:8898/callback";
    static final String ENGINE_CLIENT_ID="65b708073fc0480ea92a077233ca87bd";
    static final String ENGINE_REDIRECT="http://127.0.0.1:5588/login";
    static final String ENGINE_SCOPES="streaming user-read-playback-state user-modify-playback-state user-read-currently-playing";
    static final String ENGINE_CACHE="librespot-oauth-v2";
    static final String SCOPES="streaming user-read-private user-read-playback-state user-modify-playback-state user-read-currently-playing user-library-read user-library-modify playlist-modify-private playlist-modify-public playlist-read-private playlist-read-collaborative user-read-recently-played user-top-read user-follow-read user-follow-modify ugc-image-upload";
    final ExecutorService worker=Executors.newFixedThreadPool(2);
    private final java.util.concurrent.atomic.AtomicLong webOrder=new java.util.concurrent.atomic.AtomicLong();
    private final ThreadPoolExecutor web=new ThreadPoolExecutor(2,2,0,TimeUnit.MILLISECONDS,new PriorityBlockingQueue<>());
    private final Activity activity;
    private volatile boolean closed;
    private final SpotifyCatalogPolicy catalogPolicy=new SpotifyCatalogPolicy();
    private final SpotifySessionCache sessionCache=new SpotifySessionCache();
    private final java.util.HashMap<String,java.util.ArrayList<GetWaiter>> inFlightGets=new java.util.HashMap<>();
    private final SpotifyRequestCoordinator coordinator;
    private static final ScheduledExecutorService deadlines=Executors.newSingleThreadScheduledExecutor(r->{Thread t=new Thread(r,"spotify-deadlines");t.setDaemon(true);return t;});
    private final Secrets secrets;
    private final boolean engine;
    private final File sessionCacheFile;
    private volatile boolean sessionCacheLoaded;
    private volatile boolean staleFallbackActive;
    private volatile JSONObject tokens;
    private volatile ServerSocket callback;
    private static final class GetWaiter {
        final Consumer<JSONObject> result;
        final BiConsumer<Integer,String> failure;
        final BooleanSupplier valid;
        GetWaiter(Consumer<JSONObject> result,BiConsumer<Integer,String> failure,BooleanSupplier valid){this.result=result;this.failure=failure;this.valid=valid;}
    }
    private static final class WebTask implements Runnable,Comparable<WebTask> {
        final int priority;final long order;final Runnable task;
        WebTask(int priority,long order,Runnable task){this.priority=priority;this.order=order;this.task=task;}
        @Override public int compareTo(WebTask other){
            int byPriority=Integer.compare(priority,other.priority);
            return byPriority==0?Long.compare(order,other.order):byPriority;
        }
        @Override public void run(){task.run();}
    }
    private void webExecute(String method,String path,boolean mass,Runnable task){
        boolean control=path.startsWith("me/player")||path.startsWith("https://api.spotify.com/v1/me/player");
        int priority=mass?3:control?0:method.equals("GET")?2:1;
        try{web.execute(new WebTask(priority,webOrder.getAndIncrement(),task));}
        catch(RejectedExecutionException error){if(!closed)throw error;}
    }
    SpotifyClient(Activity activity){this(activity,false);}
    SpotifyClient(Activity activity,boolean engine){
        this.activity=activity;this.engine=engine;secrets=new Secrets(activity,engine);tokens=secrets.load();
        this.sessionCacheFile=engine?null:new File(activity.getCacheDir(),"spotify-session-cache.dat");
        int bootCount=-1;
        if(!engine){
            try{bootCount=android.provider.Settings.Global.getInt(activity.getContentResolver(),android.provider.Settings.Global.BOOT_COUNT,-1);}
            catch(Exception ignored){}
        }
        var preferences=activity.getSharedPreferences("spotify_request_policy",0);
        String savedHash=preferences.getString("clientHash","");
        String currentHash=clientHash(clientId());
        coordinator=new SpotifyRequestCoordinator(System::currentTimeMillis,android.os.SystemClock::elapsedRealtime,
            bootCount,preferences.getString("state",""),state->preferences.edit().putString("state",state).commit());
        if(!currentHash.isEmpty()&&!currentHash.equals(savedHash)){
            if(!savedHash.isEmpty()){
                coordinator.clearForClientChange();
                if(sessionCacheFile!=null)sessionCacheFile.delete();
            }
            preferences.edit().putString("clientHash",currentHash).apply();
        }
    }
    private static String clientHash(String id){
        if(id==null||id.trim().isEmpty())return "";
        try{
            byte[] digest=MessageDigest.getInstance("SHA-256").digest(id.trim().toLowerCase(java.util.Locale.ROOT).getBytes(StandardCharsets.UTF_8));
            StringBuilder hex=new StringBuilder(16);
            for(int i=0;i<8;i++)hex.append(String.format(java.util.Locale.ROOT,"%02x",digest[i]&0xff));
            return hex.toString();
        }catch(Exception ignored){return "";}
    }
    private synchronized void ensureCacheLoaded(){
        if(sessionCacheLoaded){return;}
        sessionCacheLoaded=true;
        if(sessionCacheFile==null||!sessionCacheFile.isFile())return;
        try{
            byte[] raw=java.nio.file.Files.readAllBytes(sessionCacheFile.toPath());
            if(raw.length<=3*1024*1024)sessionCache.restore(new String(raw,StandardCharsets.UTF_8));
        }catch(Exception ignored){}
    }
    private void scheduleCacheSave(){
        if(sessionCacheFile==null||closed||!sessionCache.takeDirty())return;
        final String data=sessionCache.serialize();
        try{
            worker.execute(()->{
                if(closed)return;
                try{java.nio.file.Files.write(sessionCacheFile.toPath(),data.getBytes(StandardCharsets.UTF_8));}
                catch(IOException ignored){}
            });
        }catch(RejectedExecutionException ignored){}
    }
    int catalogEpoch(){return catalogPolicy.epoch();}
    SpotifyRequestCoordinator.Block importBlock(){return coordinator.importBlock();}
    SpotifyRequestCoordinator.Block activeBlock(){return coordinator.activeBlock();}
    String unlockClock(long remainingSeconds){return coordinator.unlockClock(remainingSeconds);}
    boolean staleFallbackActive(){return staleFallbackActive;}
    boolean isBlocked(String method,String path){
        try{return coordinator.blocked(SpotifyCatalogPolicy.scope(method,apiUrl(path)))!=null;}
        catch(IOException ignored){return false;}
    }
    boolean hasCached(String path){
        try{
            ensureCacheLoaded();
            String url=apiUrl(path);
            return catalogPolicy.cached(url)!=null||sessionCache.cachedStale(url)!=null;
        }catch(IOException ignored){return false;}
    }
    boolean canProbe(SpotifyRequestCoordinator.Block block){return coordinator.mayProbe(block);}
    long remaining(SpotifyRequestCoordinator.Block block){return coordinator.remaining(block);}
    boolean loggedIn(){return tokens!=null;}
    static String encode(String s){try{return java.net.URLEncoder.encode(s,"UTF-8");}catch(java.io.UnsupportedEncodingException impossible){throw new AssertionError(impossible);}}
    private static String random(){byte[] bytes=new byte[32];new SecureRandom().nextBytes(bytes);return Base64.encodeToString(bytes,Base64.URL_SAFE|Base64.NO_WRAP|Base64.NO_PADDING);}
    private String clientId(){return engine?ENGINE_CLIENT_ID:activity.getSharedPreferences("settings",0).getString("clientId","");}
    void logout(){
        tokens=null;secrets.clear();catalogPolicy.clear();sessionCache.clear();staleFallbackActive=false;
        if(sessionCacheFile!=null)sessionCacheFile.delete();
    } // keep server cooldown even on logout (same clientId)
    private void deliver(Consumer<String> listener,String value){activity.runOnUiThread(()->{if(!closed)listener.accept(value);});}
    void login(String id,Consumer<String> result){
        if(!id.matches("[0-9a-fA-F]{32}")){deliver(result,"Client ID inválido (32 caracteres hexadecimais).");return;}
        if(engine&&!ENGINE_CLIENT_ID.equals(id)){deliver(result,"Identificação do motor inválida.");return;}
        if(!engine){
            var policyPrefs=activity.getSharedPreferences("spotify_request_policy",0);
            String previousHash=policyPrefs.getString("clientHash","");
            String nextHash=clientHash(id);
            if(!previousHash.isEmpty()&&!nextHash.isEmpty()&&!previousHash.equals(nextHash)){
                coordinator.clearForClientChange();
                catalogPolicy.clear();
                sessionCache.clear();
                staleFallbackActive=false;
                if(sessionCacheFile!=null)sessionCacheFile.delete();
            }
            policyPrefs.edit().putString("clientHash",nextHash).apply();
            activity.getSharedPreferences("settings",0).edit().putString("clientId",id).apply();
        }
        final String redirect=engine?ENGINE_REDIRECT:REDIRECT;
        final String scopes=engine?ENGINE_SCOPES:SCOPES;
        worker.execute(()->{
            try {
                String verifier=random(),state=random();
                String challenge=Base64.encodeToString(MessageDigest.getInstance("SHA-256").digest(verifier.getBytes(StandardCharsets.US_ASCII)),Base64.URL_SAFE|Base64.NO_PADDING|Base64.NO_WRAP);
                if(callback!=null)callback.close();
                ServerSocket server=new ServerSocket();server.setReuseAddress(true);server.bind(new InetSocketAddress("127.0.0.1",engine?5588:8898));server.setSoTimeout(300000);callback=server;
                Uri url=Uri.parse("https://accounts.spotify.com/authorize").buildUpon().appendQueryParameter("client_id",id).appendQueryParameter("response_type","code")
                    .appendQueryParameter("redirect_uri",redirect).appendQueryParameter("scope",scopes).appendQueryParameter("state",state)
                    .appendQueryParameter("code_challenge_method","S256").appendQueryParameter("code_challenge",challenge).build();
                activity.runOnUiThread(()->activity.startActivity(new Intent(Intent.ACTION_VIEW,url)));
                String code=null;
                while(code==null){
                    try(Socket socket=server.accept()){
                        socket.setSoTimeout(5000);BufferedReader reader=new BufferedReader(new InputStreamReader(socket.getInputStream(),StandardCharsets.US_ASCII));
                        StringBuilder requestLine=new StringBuilder();int character;
                        while(requestLine.length()<8192&&(character=reader.read())!=-1&&character!='\n')requestLine.append((char)character);
                        String first=requestLine.toString().trim();if(first.isEmpty()||first.length()>=8192)continue;
                        String[] parts=first.split(" ");if(parts.length<2)continue;
                        Uri returned=Uri.parse("http://127.0.0.1:"+server.getLocalPort()+parts[1]);
                        boolean valid=Uri.parse(redirect).getPath().equals(returned.getPath())&&state.equals(returned.getQueryParameter("state"));
                        String message=valid?"Pode voltar ao Tonal.":"Resposta inválida; volte à autorização do Spotify.";
                        byte[] body=("<!doctype html><meta charset=utf-8><title>Tonal</title><h1>Tonal</h1><p>"+message+"</p>").getBytes(StandardCharsets.UTF_8);
                        OutputStream output=socket.getOutputStream();output.write(("HTTP/1.1 "+(valid?"200 OK":"400 Bad Request")+"\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: "+body.length+"\r\nConnection: close\r\n\r\n").getBytes(StandardCharsets.US_ASCII));output.write(body);output.flush();
                        if(valid){if(returned.getQueryParameter("error")!=null)throw new IOException("Autorização cancelada.");code=returned.getQueryParameter("code");}
                    }
                }
                server.close();callback=null;
                JSONObject value=request("https://accounts.spotify.com/api/token","POST","grant_type=authorization_code&code="+encode(code)+"&redirect_uri="+encode(redirect)+"&client_id="+encode(id)+"&code_verifier="+encode(verifier),null);
                catalogPolicy.clear();store(value,null);deliver(result,"Login concluído");
            }catch(Exception error){deliver(result,"Login: "+error.getMessage());}
            finally{ServerSocket server=callback;if(server!=null){try{server.close();}catch(IOException ignored){}callback=null;}}
        });
    }
    private synchronized void store(JSONObject value,String previousRefresh) throws Exception {
        if(!value.has("access_token"))throw new IOException("Token ausente");
        if(!value.has("refresh_token")&&previousRefresh!=null)value.put("refresh_token",previousRefresh);
        value.put("expires_at",System.currentTimeMillis()+value.optLong("expires_in",3600)*1000);
        secrets.save(value);tokens=value;
    }
    synchronized String accessToken() throws Exception {
        JSONObject current=tokens;if(current==null)throw new IOException("Faça login primeiro.");
        if(current.optLong("expires_at")<System.currentTimeMillis()+60000){
            String refresh=current.optString("refresh_token");
            JSONObject value=request("https://accounts.spotify.com/api/token","POST","grant_type=refresh_token&refresh_token="+encode(refresh)+"&client_id="+encode(clientId()),null);
            store(value,refresh);
        }
        return tokens.getString("access_token");
    }
    void get(String path,Consumer<JSONObject> result,Consumer<String> failure){
        get(path,result,failure,()->!closed);
    }
    void get(String path,Consumer<JSONObject> result,Consumer<String> failure,BooleanSupplier valid){
        get(path,result,(status,error)->failure.accept(error),valid,0);
    }
    void get(String path,Consumer<JSONObject> result,BiConsumer<Integer,String> failure,BooleanSupplier valid){
        get(path,result,failure,valid,0,false);
    }
    void getManual(String path,Consumer<JSONObject> result,Consumer<String> failure,BooleanSupplier valid){
        get(path,result,(status,error)->failure.accept(error),valid,0,true);
    }
    private void get(String path,Consumer<JSONObject> result,BiConsumer<Integer,String> failure,BooleanSupplier valid,int attempt){
        get(path,result,failure,valid,attempt,false);
    }
    private void get(String path,Consumer<JSONObject> result,BiConsumer<Integer,String> failure,BooleanSupplier valid,int attempt,boolean manual){
        if(closed||!valid.getAsBoolean())return;
        webExecute("GET",path,false,()->{if(closed||!valid.getAsBoolean())return;
            String url=null;
            boolean leader=false;
            try{
                ensureCacheLoaded();
                int epoch=catalogPolicy.epoch();
                int sessionEpoch=sessionCache.epoch();
                url=apiUrl(path);
                String cached=catalogPolicy.cached(url);
                if(cached==null)cached=sessionCache.cachedFresh(url);
                if(cached!=null&&!manual){
                    JSONObject json=new JSONObject(cached);
                    activity.runOnUiThread(()->{if(!closed&&valid.getAsBoolean())result.accept(json);});
                    return;
                }
                boolean cacheable=SpotifySessionCache.freshTtlMs(url)>0||SpotifyCatalogPolicy.discography(url);
                if(attempt==0&&cacheable){
                    synchronized(inFlightGets){
                        var waiters=inFlightGets.get(url);
                        if(waiters!=null){waiters.add(new GetWaiter(result,failure,valid));return;}
                        waiters=new java.util.ArrayList<>();
                        waiters.add(new GetWaiter(result,failure,valid));
                        inFlightGets.put(url,waiters);
                        leader=true;
                    }
                }
                String staleOnBlock=null;
                if(!manual&&isBlocked("GET",url)){
                    staleOnBlock=sessionCache.cachedStale(url);
                }
                if(staleOnBlock!=null){
                    staleFallbackActive=true;
                    JSONObject json=new JSONObject(staleOnBlock);
                    dispatchGetSuccess(url,leader,result,valid,json);
                    return;
                }
                JSONObject json=catalogRequest(url,"GET",null,"application/json",false,manual,()->{});
                String raw=json.toString();
                if(json.optJSONArray("items")!=null)catalogPolicy.remember(url,raw,epoch);
                if(sessionCache.remember(url,raw,sessionEpoch))scheduleCacheSave();
                if(!url.contains("/v1/me/player"))staleFallbackActive=false;
                dispatchGetSuccess(url,leader,result,valid,json);
            }catch(Exception error){
                if(error instanceof ApiFailure api){
                    if(api.status==429&&url!=null){
                        String stale=sessionCache.cachedStale(url);
                        if(stale!=null){
                            try{
                                staleFallbackActive=true;
                                JSONObject json=new JSONObject(stale);
                                dispatchGetSuccess(url,leader,result,valid,json);
                                return;
                            }catch(Exception ignored){}
                        }
                    }
                    java.util.ArrayList<GetWaiter> waiters=takeWaiters(url,leader,result,failure,valid);
                    if(api.status==401&&attempt<1){
                        synchronized(this){if(tokens!=null)MusicStore.put(tokens,"expires_at",0);}
                        for(GetWaiter w:waiters)if(w.valid.getAsBoolean())get(path,w.result,w.failure,w.valid,attempt+1);
                        return;
                    }
                    if(api.status==429&&api.block!=null&&api.retryAfter>=0&&api.retryAfter<=30
                        &&api.block.reason!=SpotifyRequestCoordinator.Reason.QUOTA_EXCEEDED&&attempt<2){
                        long delayMs=Math.max(1,api.retryAfter)*1000+ThreadLocalRandom.current().nextInt(100,350);
                        for(GetWaiter w:waiters)if(w.valid.getAsBoolean())deadlines.schedule(()->get(path,w.result,w.failure,w.valid,attempt+1),delayMs,TimeUnit.MILLISECONDS);
                        return;
                    }
                    dispatchGetFailure(waiters,api.status,api.getMessage());
                    return;
                }
                java.util.ArrayList<GetWaiter> waiters=takeWaiters(url,leader,result,failure,valid);
                dispatchGetFailure(waiters,0,error.getMessage());
            }
        });
    }
    private java.util.ArrayList<GetWaiter> takeWaiters(String url,boolean leader,Consumer<JSONObject> result,BiConsumer<Integer,String> failure,BooleanSupplier valid){
        if(leader&&url!=null){
            synchronized(inFlightGets){
                var list=inFlightGets.remove(url);
                if(list!=null)return list;
            }
        }
        var single=new java.util.ArrayList<GetWaiter>(1);
        single.add(new GetWaiter(result,failure,valid));
        return single;
    }
    private void dispatchGetSuccess(String url,boolean leader,Consumer<JSONObject> result,BooleanSupplier valid,JSONObject json){
        var waiters=takeWaiters(url,leader,result,null,valid);
        activity.runOnUiThread(()->{if(closed)return;for(GetWaiter w:waiters)if(w.valid.getAsBoolean())w.result.accept(json);});
    }
    private void dispatchGetFailure(java.util.ArrayList<GetWaiter> waiters,int status,String message){
        activity.runOnUiThread(()->{if(closed)return;for(GetWaiter w:waiters)if(w.valid.getAsBoolean())w.failure.accept(status,message);});
    }
    private JSONObject catalogRequest(String url,String method,String body,String mime,boolean mass,boolean manual,Runnable sent) throws Exception {
        String family=SpotifyCatalogPolicy.scope(method,url);
        SpotifyRequestCoordinator.Block probe;
        synchronized(coordinator){
            var block=coordinator.blocked(family);
            probe=manual&&coordinator.mayProbe(block)?block:null;
            if(block!=null&&probe==null)throw new ApiFailure(block,block.retryAfter<0?-1:coordinator.remaining(block),"");
            long delay=coordinator.admissionDelay(mass);
            if(delay>0)throw new AdmissionDelay(delay);
        }
        int status=0;
        try{
            String token=accessToken();
            synchronized(coordinator){
                var latest=coordinator.blocked(family);
                if(latest!=null&&latest!=probe)throw new ApiFailure(latest,latest.retryAfter<0?-1:coordinator.remaining(latest),"");
            }
            sent.run();
            JSONObject result=requestContent(url,method,body,token,mime);
            status=200;
            return result;
        }catch(ApiFailure error){
            status=error.status;
            if(status==429&&error.block==null){
                var observed=coordinator.observe(SpotifyRequestCoordinator.Reason.fromWire(error.reason),family,error.retryAfter,error.receivedAt);
                throw new ApiFailure(observed,error.retryAfter,error.requestId);
            }
            throw error;
        }finally{
            synchronized(coordinator){coordinator.completeProbe(probe,status);coordinator.release(mass);}
        }
    }
    private static final class AdmissionDelay extends IOException {
        final long millis;
        AdmissionDelay(long millis){this.millis=millis;}
    }
    // Paging links come from Spotify. Never send a bearer token to another origin.
    static String apiUrl(String path) throws IOException {
        URI uri=URI.create(path.contains("://")?path:"https://api.spotify.com/v1/"+path);
        if(!"https".equals(uri.getScheme())||!"api.spotify.com".equals(uri.getHost())||uri.getPort()!=-1||uri.getUserInfo()!=null||!uri.getPath().startsWith("/v1/"))throw new IOException("Endereço de catálogo inválido");
        if(uri.getPath().equals("/v1/search")){
            var query=new java.util.StringJoiner("&");
            int limit=10;
            if(uri.getRawQuery()!=null)for(String field:uri.getRawQuery().split("&")){
                if(field.startsWith("limit=")){
                    try{limit=Math.max(1,Math.min(10,Integer.parseInt(field.substring(6))));}catch(NumberFormatException ignored){}
                }else if(!field.isEmpty())query.add(field);
            }
            query.add("limit="+limit);
            return "https://api.spotify.com/v1/search?"+query;
        }
        return uri.toString();
    }
    void mutate(String method,String path,JSONObject body,Consumer<JSONObject> result,Consumer<String> failure){
        webExecute(method,path,false,()->{if(closed)return;try{String url=apiUrl(path);JSONObject json=catalogRequest(url,method,body==null?null:body.toString(),"application/json",false,false,()->{});if(sessionCache.invalidateForMutation(method,url))scheduleCacheSave();activity.runOnUiThread(()->{if(!closed)result.accept(json);});}catch(Exception error){deliver(failure,error.getMessage());}});
    }
    static final class ApiFailure extends IOException {
        final int status;
        final long retryAfter,receivedAt;
        final String reason,requestId;
        final SpotifyRequestCoordinator.Block block;
        ApiFailure(int status,long retry,String reason,String message,String requestId,long receivedAt){
            super(message);this.status=status;retryAfter=retry;this.reason=reason;this.requestId=requestId;this.receivedAt=receivedAt;block=null;
        }
        ApiFailure(SpotifyRequestCoordinator.Block block,long seconds,String requestId){
            super(SpotifyRequestCoordinator.message(block.reason,seconds,false));
            status=429;retryAfter=seconds;reason=block.reason.name();receivedAt=block.receivedAt;this.block=block;this.requestId=requestId;
        }
    }
    void importCall(String method,String path,String payload,String mime,Consumer<JSONObject> result,BiConsumer<Integer,String> failure,BooleanSupplier valid){
        importRequest(method,path,payload,mime,result,error->failure.accept(error instanceof ApiFailure api?api.status:0,error.getMessage()),valid,()->{},false,false,0);
    }
    void importLookup(String path,Consumer<JSONObject> result,Consumer<Exception> failure,BooleanSupplier valid,Runnable sent,boolean manual){
        importRequest("GET",path,null,"application/json",result,failure,valid,sent,true,manual,0);
    }
    private void importRequest(String method,String path,String payload,String mime,Consumer<JSONObject> result,Consumer<Exception> failure,BooleanSupplier valid,Runnable sent,boolean mass,boolean manual,int attempt){
        if(closed||!valid.getAsBoolean())return;
        webExecute(method,path,mass,()->{if(closed||!valid.getAsBoolean())return;try{
            String url=apiUrl(path);
            JSONObject value=catalogRequest(url,method,payload,mime,mass,manual,sent);
            if(!"GET".equalsIgnoreCase(method)&&sessionCache.invalidateForMutation(method,url))scheduleCacheSave();
            activity.runOnUiThread(()->{if(!closed&&valid.getAsBoolean())result.accept(value);});
        }catch(Exception error){
            if(error instanceof AdmissionDelay){
                deadlines.schedule(()->importRequest(method,path,payload,mime,result,failure,valid,sent,mass,manual,attempt),
                    ((AdmissionDelay)error).millis+ThreadLocalRandom.current().nextInt(50,250),TimeUnit.MILLISECONDS);return;
            }
            if(error instanceof ApiFailure){ApiFailure api=(ApiFailure)error;
                if(api.status==401&&attempt<1){synchronized(this){if(tokens!=null)MusicStore.put(tokens,"expires_at",0);}new android.os.Handler(android.os.Looper.getMainLooper()).post(()->importRequest(method,path,payload,mime,result,failure,valid,sent,mass,false,attempt+1));return;}
            }
            activity.runOnUiThread(()->{if(!closed&&valid.getAsBoolean())failure.accept(error);});
        }});
    }
    static JSONObject request(String url,String method,String form,String token) throws Exception {return request(url,method,form,token,false);}
    private static JSONObject request(String url,String method,String form,String token,boolean jsonBody) throws Exception {return requestContent(url,method,form,token,jsonBody?"application/json":"application/x-www-form-urlencoded");}
    private static JSONObject requestContent(String url,String method,String form,String token,String mime) throws Exception {
        HttpURLConnection connection=(HttpURLConnection)new URL(url).openConnection();
        ScheduledFuture<?> deadline=deadlines.schedule(connection::disconnect,url.contains("/api/token")?20:30,TimeUnit.SECONDS);
        try {
            connection.setConnectTimeout(15000);connection.setReadTimeout(15000);connection.setRequestMethod(method);connection.setInstanceFollowRedirects(false);
            if(token!=null)connection.setRequestProperty("Authorization","Bearer "+token);
            if(form!=null){connection.setDoOutput(true);connection.setRequestProperty("Content-Type",mime);try(OutputStream output=connection.getOutputStream()){output.write(form.getBytes(StandardCharsets.UTF_8));}}
            int code=connection.getResponseCode();long receivedAt=System.currentTimeMillis();InputStream input=code<400?connection.getInputStream():connection.getErrorStream();
            ByteArrayOutputStream bytes=new ByteArrayOutputStream();if(input!=null){try(input){byte[] block=new byte[8192];int count;while((count=input.read(block))!=-1){if(bytes.size()+count>4*1024*1024)throw new IOException("Resposta muito grande");bytes.write(block,0,count);}}}
            String body=new String(bytes.toByteArray(),StandardCharsets.UTF_8);
            if(code>=400){
                String detail="",reason="";
                try{JSONObject error=new JSONObject(body);JSONObject nested=error.optJSONObject("error");
                    detail=nested==null?error.optString("error_description"):nested.optString("message");
                    reason=nested==null?"":nested.optString("reason");
                }catch(JSONException ignored){}
                long retry=SpotifyRequestCoordinator.retryAfter(connection.getHeaderField("Retry-After"),connection.getHeaderField("Date"),receivedAt);
                String id=connection.getHeaderField("Spotify-Request-Id");
                DevLog.write(DevLog.WARN,"Spotify",method+" "+route(url)+" respondeu HTTP "+code+(retry>0?", esperar "+retry+" s":"")+(reason.isEmpty()?"":" "+reason));
                throw new ApiFailure(code,retry,reason,"Spotify HTTP "+code+(detail.isEmpty()?"":": "+detail),id==null?"":id,receivedAt);
            }
            if(body.trim().isEmpty())return new JSONObject();Object parsed=new JSONTokener(body).nextValue();return parsed instanceof JSONArray?new JSONObject().put("items",parsed):(JSONObject)parsed;
        }catch(IOException failure){
            if(!failed(failure))DevLog.write(DevLog.WARN,"Spotify",method+" "+route(url)+" sem resposta ("+failure.getClass().getSimpleName()+")");
            throw failure;
        }finally{deadline.cancel(false);connection.disconnect();}
    }
    private static boolean failed(Exception error){return error instanceof ApiFailure;}
    /** Endpoint without host, IDs or query, for the system log. */
    static String route(String url){String path=Uri.parse(url).getPath();return path==null?"":path.replaceAll("/[A-Za-z0-9]{22}(?=/|$)","/:id");}
    void close(){closed=true;synchronized(inFlightGets){inFlightGets.clear();}try{if(callback!=null)callback.close();}catch(IOException ignored){}web.shutdownNow();worker.shutdownNow();}
}
