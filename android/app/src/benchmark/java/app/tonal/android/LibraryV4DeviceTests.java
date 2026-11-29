package app.tonal.android;

import android.app.Instrumentation;
import android.content.Context;
import android.database.sqlite.SQLiteDatabase;
import android.os.Debug;
import android.os.SystemClock;

import org.json.JSONArray;
import org.json.JSONObject;
import java.io.*;
import java.util.*;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

final class LibraryV4DeviceTests {
    private static final String MODULE="tonalify";
    private static void require(boolean pass,String message){if(!pass)throw new AssertionError(message);}
    private static JSONObject track(int index)throws Exception{
        String uri=String.format(Locale.ROOT,"spotify:track:%022d",index);
        return new JSONObject().put("id",uri).put("uri",uri).put("provider","Spotify")
                .put("title","Fixture "+index).put("artist","Ohio sintético")
                .put("album","é".repeat(360)).put("playable",true);
    }
    private static String key(int index)throws Exception{return MusicStore.key(track(index));}
    private static void seed(PersonalDatabase db,int from,int to)throws Exception{
        for(int base=from;base<to;base+=1000){
            JSONObject tracks=new JSONObject();
            for(int n=base;n<Math.min(base+1000,to);n++){
                JSONObject row=track(n);
                tracks.put(MusicStore.key(row),row);
            }
            db.write(new JSONObject().put("tracks",tracks).toString());
        }
    }
    private static void threshold(Instrumentation instrumentation,int count)throws Exception{
        Context context=instrumentation.getTargetContext();
        String name="v4-threshold-"+count;
        context.deleteDatabase(name+".sqlite");
        PersonalDatabase db=new PersonalDatabase(context,name+".sqlite");
        seed(db,0,count);
        db.close();
        JSONArray selected=new JSONArray();
        for(int n=count;n<count+200;n++)selected.put(track(n));
        CountDownLatch complete=new CountDownLatch(1);
        String[] playlist={""};
        boolean[] ok={false};
        instrumentation.runOnMainSync(()->{
            try{
                MusicStore store=new MusicStore(context,name+".json");
                playlist[0]=store.importPlaylist("Ohio sintético","","",selected,new JSONArray(),"ohio-fixture","");
                store.persist(success->{ok[0]=success;complete.countDown();});
            }catch(Exception e){throw new IllegalStateException(e);}
        });
        require(complete.await(15,TimeUnit.SECONDS)&&ok[0],"Text to Tonalify save at "+count);
        try(PersonalDatabase reopened=new PersonalDatabase(context,name+".sqlite")){
            require(reopened.trackCount()==count+200,"persisted unique count at "+count);
            require(reopened.playlistKeys(playlist[0],0,201).length()==200,"200 rows persisted at "+count);
            require(reopened.tracksById(Collections.singleton(key(0))).length()==1,"old metadata persisted");
        }
    }
    static String run(Instrumentation instrumentation)throws Exception{
        Context context=instrumentation.getTargetContext();
        for(int count:new int[]{2999,3000,3001,10000,50000})threshold(instrumentation,count);
        String name="v4-large-fixture.sqlite",restoreName="v4-large-restored.sqlite";
        context.deleteDatabase(name);
        context.deleteDatabase(restoreName);
        File archive=new File(context.getFilesDir(),"library-v4-android.tonal-backup");
        File windows=new File(context.getFilesDir(),"library-v4-windows.tonal-backup");
        JSONArray timings=new JSONArray();
        try(PersonalDatabase db=new PersonalDatabase(context,name)){
            int seeded=0;
            for(int count:new int[]{3000,10000,30000,100000}){
                long start=SystemClock.elapsedRealtime();
                seed(db,seeded,count);
                long write=SystemClock.elapsedRealtime()-start;
                seeded=count;
                start=SystemClock.elapsedRealtimeNanos();
                require(!db.read().has("tracks"),"startup eagerly loaded the catalog");
                long open=(SystemClock.elapsedRealtimeNanos()-start)/1000;
                start=SystemClock.elapsedRealtimeNanos();
                require(db.trackPage("","",101).length()==101,"first page");
                long page=(SystemClock.elapsedRealtimeNanos()-start)/1000;
                start=SystemClock.elapsedRealtimeNanos();
                require(db.trackPage("","Fixture 0",101).length()==1,"old track search");
                long search=(SystemClock.elapsedRealtimeNanos()-start)/1000;
                String after="";
                start=SystemClock.elapsedRealtime();
                for(int i=0;i<20;i++){
                    JSONArray items=db.trackPage(after,"",101);
                    require(items.length()==101,"pagination");
                    after=items.getJSONObject(99).getString("key");
                }
                timings.put(new JSONObject().put("tracks",count).put("write_batch_ms",write).put("open_us",open)
                        .put("page_us",page).put("search_us",search).put("twenty_pages_ms",SystemClock.elapsedRealtime()-start)
                        .put("pss_kib",Debug.getPss()));
            }
            JSONArray playlists=new JSONArray(),favorites=new JSONArray();
            for(int i=0;i<50;i++){
                JSONArray entries=new JSONArray();
                for(int j=0;j<500;j++)entries.put(key((i*500+j)%10000));
                playlists.put(new JSONObject().put("id","legacy-"+i).put("name","Fixture").put("tracks",entries)
                        .put("cover","data:image/jpeg;base64,"+"A".repeat(150000)));
            }
            for(int i=0;i<3100;i++)favorites.put(key(i));
            JSONArray history=new JSONArray().put(new JSONObject().put("session","legacy-session").put("key",key(0))
                    .put("at",System.currentTimeMillis()).put("ms",3000).put("play",false));
            db.write(new JSONObject().put("playlists",playlists).put("favorites",favorites).put("events",history).toString());
        }
        try(SQLiteDatabase old=SQLiteDatabase.openDatabase(context.getDatabasePath(name).getPath(),null,SQLiteDatabase.OPEN_READWRITE)){
            old.execSQL("DROP INDEX playlist_items_track");
            old.execSQL("DROP INDEX favorites_position");
            old.setVersion(1);
        }
        try(PersonalDatabase db=new PersonalDatabase(context,name);PersonalDatabase restored=new PersonalDatabase(context,restoreName)){
            JSONObject state=db.read();
            require(db.getReadableDatabase().getVersion()==2&&db.trackCount()==100000,"schema 1 Android upgrade");
            require(state.getJSONArray("events").length()==1&&state.getJSONArray("favorites").length()==3100,"archive after migration");
            require(db.playlistKeys("legacy-49",499,2).length()==1,"playlist last page after migration");
            SQLiteDatabase sql=db.getWritableDatabase();
            sql.execSQL("CREATE TRIGGER v4_fail BEFORE INSERT ON playlist_items WHEN NEW.playlist_id='failure' AND NEW.position=1 "
                    +"BEGIN SELECT RAISE(ABORT,'fixture write failure'); END");
            JSONObject failed=new JSONObject(state.toString());
            failed.getJSONArray("playlists").put(new JSONObject().put("id","failure").put("name","Fail")
                    .put("tracks",new JSONArray().put(key(1)).put(key(2))));
            boolean rejected=false;
            try{db.write(failed.toString());}catch(Exception expected){rejected=true;}
            require(rejected&&db.playlistById("failure").length()==0&&db.playlistKeys("failure",0,3).length()==0,
                    "partial playlist committed");
            sql.execSQL("DROP TRIGGER v4_fail");
            long start=SystemClock.elapsedRealtime(),bytes;
            try(OutputStream output=new BufferedOutputStream(new FileOutputStream(archive))){
                bytes=db.writeBackup(output,MODULE,n->true);
            }
            long exportMs=SystemClock.elapsedRealtime()-start;
            require(bytes>7*1024*1024&&archive.length()==bytes,"backup crosses 7 MiB and reports bytes");
            start=SystemClock.elapsedRealtime();
            try(InputStream input=new BufferedInputStream(new FileInputStream(archive),65536)){
                state=restored.readBackup(input,MODULE,n->true);
            }
            long restoreMs=SystemClock.elapsedRealtime()-start;
            require(restored.trackCount()==100000&&state.getJSONArray("favorites").length()==3100,"backup restored without truncation");
            try(InputStream input=new BufferedInputStream(new FileInputStream(archive),65536)){
                rejected=false;
                try{restored.readBackup(input,MODULE,n->n<100000);}catch(InterruptedIOException expected){rejected=true;}
                require(rejected&&restored.trackCount()==100000,"cancelled restore must roll back");
            }
            if(windows.isFile()){
                try(InputStream input=new BufferedInputStream(new FileInputStream(windows),65536)){
                    state=restored.readBackup(input,MODULE,n->true);
                }
                require(restored.trackCount()==100000&&restored.playlistKeys("windows-49",0,501).length()==500,
                        "Windows to Android streaming backup");
            }
            return new JSONObject().put("seeded_android",timings).put("archive_bytes",bytes)
                    .put("export_ms",exportMs).put("restore_ms",restoreMs)
                    .put("windows_to_android",windows.isFile()).toString();
        }
    }
}
