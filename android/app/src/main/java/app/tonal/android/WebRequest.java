package app.tonal.android;

import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.*;
import org.json.*;

/** HTTPS only, bounded responses, redirects and a hard wall-clock deadline. */
final class WebRequest {
    static final ScheduledExecutorService deadlines=Executors.newSingleThreadScheduledExecutor(r->{Thread t=new Thread(r,"indie-deadlines");t.setDaemon(true);return t;});
    static class Failure extends IOException {final int code;final String retryAfter;Failure(int c,String retry){super("HTTP "+c);code=c;retryAfter=retry;}}
    static URL url(String value)throws IOException{
        try{URI u=new URI(value);if(!"https".equalsIgnoreCase(u.getScheme())||u.getHost()==null||u.getUserInfo()!=null||u.getFragment()!=null)throw new IOException("Use um endereço HTTPS válido");return u.toURL();}catch(URISyntaxException e){throw new IOException("Endereço inválido");}
    }
    static String encode(String s){try{return URLEncoder.encode(s,"UTF-8");}catch(Exception impossible){throw new AssertionError(impossible);}}
    static String params(String base,String... pairs){StringBuilder b=new StringBuilder(base);for(int i=0;i<pairs.length;i+=2)b.append(b.indexOf("?")<0?'?':'&').append(encode(pairs[i])).append('=').append(encode(pairs[i+1]));return b.toString();}
    static HttpURLConnection open(String address,String range)throws IOException{
        for(int i=0;i<6;i++){
            HttpURLConnection c=(HttpURLConnection)url(address).openConnection();c.setInstanceFollowRedirects(false);c.setConnectTimeout(12000);c.setReadTimeout(12000);c.setRequestProperty("User-Agent","TonalHub/0.8.0 (https://github.com/mikerock12/tonal-hub)");c.setRequestProperty("Accept-Encoding","identity");if(range!=null)c.setRequestProperty("Range",range);
            ScheduledFuture<?> timeout=deadlines.schedule(c::disconnect,25,TimeUnit.SECONDS);
            int code;try{code=c.getResponseCode();}catch(IOException e){c.disconnect();throw e;}finally{timeout.cancel(false);}
            if(code==301||code==302||code==303||code==307||code==308){String next=c.getHeaderField("Location");c.disconnect();if(next==null)throw new IOException("Redirecionamento vazio");address=new URL(url(address),next).toString();continue;}
            if(code<200||code>=300){String retry=c.getHeaderField("Retry-After");c.disconnect();throw new Failure(code,retry==null?"":retry);}return c;
        }throw new IOException("Muitos redirecionamentos");
    }
    static JSONObject json(String address)throws Exception{
        return (JSONObject)value(address);
    }
    static Object value(String address)throws Exception{return value(address,6*1024*1024);}
    private static Object value(String address,int limit)throws Exception{
        HttpURLConnection c=open(address,null);ScheduledFuture<?> timeout=deadlines.schedule(c::disconnect,30000,TimeUnit.MILLISECONDS);
        try(InputStream in=c.getInputStream();ByteArrayOutputStream out=new ByteArrayOutputStream()){
            byte[] bytes=new byte[16384];for(int n;(n=in.read(bytes))!=-1;){if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();if(out.size()+n>limit)throw new IOException("Resposta acima do limite");out.write(bytes,0,n);}return new JSONTokener(new String(out.toByteArray(),StandardCharsets.UTF_8)).nextValue();
        }finally{timeout.cancel(false);c.disconnect();}
    }
    /** Resposta crua para o motor de letras (0.24.0): o núcleo C++ decide o que fazer com cada status. */
    static final class Response{final int status;final String retryAfter,body;Response(int s,String r,String b){status=s;retryAfter=r==null?"":r;body=b==null?"":b;}}
    /**
     * GET/POST HTTPS sem seguir redirecionamentos, com teto de bytes e prazo total. Erros de rede viram
     * status 0. Cabeçalhos (inclusive chaves de API) nunca vão para o log. Corpo de erro HTTP é lido só
     * até 64 KiB, para o núcleo reconhecer, por exemplo, quota esgotada.
     */
    static Response exchange(String method,String address,org.json.JSONArray headers,String body,int timeoutMs,int limit){
        HttpURLConnection c=null;ScheduledFuture<?> timeout=null;
        try{
            c=(HttpURLConnection)url(address).openConnection();c.setInstanceFollowRedirects(false);int t=Math.max(2000,Math.min(timeoutMs<=0?12000:timeoutMs,60000));c.setConnectTimeout(t);c.setReadTimeout(t);
            c.setRequestMethod("POST".equals(method)?"POST":"GET");c.setRequestProperty("Accept-Encoding","identity");
            if(headers!=null)for(int i=0;i<headers.length();i++){org.json.JSONArray h=headers.optJSONArray(i);if(h!=null&&h.length()==2)c.setRequestProperty(h.optString(0),h.optString(1));}
            final HttpURLConnection conn=c;timeout=deadlines.schedule(conn::disconnect,t+5000L,TimeUnit.MILLISECONDS);
            if("POST".equals(method)){byte[] payload=(body==null?"":body).getBytes(StandardCharsets.UTF_8);c.setDoOutput(true);c.setFixedLengthStreamingMode(payload.length);try(OutputStream out=c.getOutputStream()){out.write(payload);}}
            int code=c.getResponseCode();String retry=c.getHeaderField("Retry-After");
            InputStream in=code>=200&&code<300?c.getInputStream():c.getErrorStream();
            int cap=code>=200&&code<300?limit:64*1024;ByteArrayOutputStream out=new ByteArrayOutputStream();
            if(in!=null)try(InputStream stream=in){byte[] bytes=new byte[16384];for(int n;(n=stream.read(bytes))!=-1;){if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();if(out.size()+n>cap){if(code>=200&&code<300)throw new IOException("Resposta acima do limite");break;}out.write(bytes,0,n);}}
            return new Response(code,retry,new String(out.toByteArray(),StandardCharsets.UTF_8));
        }catch(Exception e){return new Response(0,"","");}
        finally{if(timeout!=null)timeout.cancel(false);if(c!=null)c.disconnect();}
    }
    private static long nextMusicBrainz;
    static JSONObject musicBrainz(String path)throws Exception{
        while(true){long delay;synchronized(WebRequest.class){long now=android.os.SystemClock.elapsedRealtime();delay=nextMusicBrainz-now;if(delay<=0){nextMusicBrainz=now+1250;break;}}Thread.sleep(Math.min(delay,1000));}
        try{return (JSONObject)value("https://musicbrainz.org/ws/2/"+path,512*1024);}catch(Failure e){if(e.code==429||e.code==503)synchronized(WebRequest.class){nextMusicBrainz=Math.max(nextMusicBrainz,android.os.SystemClock.elapsedRealtime()+30000);}throw e;}
    }
    private WebRequest(){}
}
