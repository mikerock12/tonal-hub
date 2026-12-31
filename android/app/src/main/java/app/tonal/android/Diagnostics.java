package app.tonal.android;

import android.content.Context;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.concurrent.*;

/** Bounded private diagnostics; no OAuth, full URLs or library credentials. */
final class Diagnostics {
    private static File directory;
    private static final ThreadPoolExecutor writer=new ThreadPoolExecutor(1,1,20,TimeUnit.SECONDS,new ArrayBlockingQueue<>(128),r->{Thread t=new Thread(r,"tonal-diagnostics");t.setDaemon(true);return t;},new ThreadPoolExecutor.DiscardPolicy());
    static void initialize(Context context,String module){directory=new File(context.getFilesDir(),"diagnostics/"+module);}
    /** For components that may start in a fresh process; never redirects a log already in use. */
    static void initializeIfAbsent(Context context,String module){if(directory==null)initialize(context,module);}
    static String sanitize(String value){return value.replaceAll("(?i)https?://[^\\s]+","<url>").replaceAll("(?i)(bearer\\s+|(?:access_token|refresh_token|password|token|authorization)[\\s\"':=]+)[^\\s,;}]+","$1<redacted>").replaceAll("[A-Za-z0-9_+/=-]{32,}","<redacted>");}
    static void write(String value){DevLog.write(DevLog.GUESS,"motor",value);File dir=directory;if(dir==null)return;String safe=sanitize(value);writer.execute(()->{try{dir.mkdirs();File log=new File(dir,"playback.log");if(log.length()>256*1024){File old=new File(dir,"playback.log.1");if(old.exists()&&!old.delete())return;if(!log.renameTo(old))return;}try(FileOutputStream out=new FileOutputStream(log,true)){out.write((System.currentTimeMillis()+" "+safe.substring(0,Math.min(2048,safe.length()))+"\n").getBytes(StandardCharsets.UTF_8));}}catch(IOException ignored){}});}
    /** What the engine was asked to play and which song it chose; the last lines, without names or accounts. */
    static boolean isJamLine(String line){return line.contains("Tonal pedido ")||line.contains("Tonal: <")||line.contains("Skipping to next track")||line.contains("Audio key response timeout")||line.contains("failed to handle request");}
    static void jamLog(java.util.function.Consumer<String> done){File dir=directory;Thread reader=new Thread(()->{ArrayDeque<String> lines=new ArrayDeque<>();for(String name:new String[]{"playback.log.1","playback.log"}){File log=new File(dir,name);if(dir==null||!log.isFile())continue;try(BufferedReader in=new BufferedReader(new InputStreamReader(new FileInputStream(log),StandardCharsets.UTF_8))){String line;while((line=in.readLine())!=null)if(isJamLine(line)){if(lines.size()>=200)lines.removeFirst();lines.addLast(line.length()>400?line.substring(0,400):line);}}catch(IOException ignored){}}done.accept(String.join("\n",lines));},"tonal-jam-log");reader.setDaemon(true);reader.start();}
    private Diagnostics(){}
}
