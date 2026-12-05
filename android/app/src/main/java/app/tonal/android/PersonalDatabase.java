package app.tonal.android;
import android.content.*;
import android.database.Cursor;
import android.database.sqlite.*;
import org.json.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.*;

/** Normalized library rows. Track updates are a delta, never a replacement of the catalog. */
final class PersonalDatabase extends SQLiteOpenHelper {
    private final File path;private JSONObject previous=new JSONObject();
    PersonalDatabase(Context c,String name){super(c,name,null,3);path=c.getDatabasePath(name);setWriteAheadLoggingEnabled(true);}
    @Override public void onCreate(SQLiteDatabase db){
        db.execSQL("CREATE TABLE settings(id TEXT PRIMARY KEY,json TEXT NOT NULL)");
        db.execSQL("CREATE TABLE tracks(id TEXT PRIMARY KEY,provider TEXT,title TEXT,artist TEXT,genre TEXT,json TEXT NOT NULL)");
        db.execSQL("CREATE TABLE listens(id TEXT PRIMARY KEY,track_id TEXT,started_at INTEGER,listened_ms INTEGER,qualified INTEGER,json TEXT NOT NULL)");
        db.execSQL("CREATE TABLE favorites(id TEXT PRIMARY KEY,position INTEGER,json TEXT NOT NULL)");
        db.execSQL("CREATE TABLE playlists(id TEXT PRIMARY KEY,name TEXT,position INTEGER,json TEXT NOT NULL)");
        db.execSQL("CREATE TABLE playlist_items(playlist_id TEXT,position INTEGER,track_id TEXT,PRIMARY KEY(playlist_id,position))");
        db.execSQL("CREATE INDEX listens_date ON listens(started_at)");
        db.execSQL("CREATE INDEX tracks_artist ON tracks(artist)");
        addLibraryIndexes(db);
        addSearchIndex(db);
    }
    private static void addLibraryIndexes(SQLiteDatabase db){
        db.execSQL("CREATE INDEX IF NOT EXISTS playlist_items_track ON playlist_items(track_id)");
        db.execSQL("CREATE INDEX IF NOT EXISTS favorites_position ON favorites(position,id)");
        db.execSQL("CREATE TABLE IF NOT EXISTS artwork(id TEXT PRIMARY KEY,image TEXT NOT NULL)");
        db.execSQL("CREATE TABLE IF NOT EXISTS playlist_artwork(playlist_id TEXT PRIMARY KEY,cover_id TEXT NOT NULL)");
        db.execSQL("CREATE INDEX IF NOT EXISTS playlist_artwork_cover ON playlist_artwork(cover_id)");
    }
    private static void addSearchIndex(SQLiteDatabase db){
        db.execSQL("CREATE INDEX IF NOT EXISTS tracks_search_fields ON tracks(id,title,artist)");
    }
    @Override public void onUpgrade(SQLiteDatabase db,int oldVersion,int newVersion){
        if(oldVersion==1)addLibraryIndexes(db);
        if(oldVersion>=1&&oldVersion<=2&&newVersion==3){addSearchIndex(db);return;}
        throw new SQLiteException("Versão de biblioteca não suportada");
    }
    private SQLiteDatabase reader;
    private synchronized SQLiteDatabase readOnly(){
        if(reader==null)reader=SQLiteDatabase.openDatabase(path.getPath(),null,SQLiteDatabase.OPEN_READONLY);
        return reader;
    }
    @Override public synchronized void close(){
        if(reader!=null){reader.close();reader=null;}
        super.close();
    }
    JSONObject read()throws Exception{
        if(!path.exists())return new JSONObject();
        JSONObject result=readState(readOnly());
        previous=new JSONObject(result.toString());
        return result;
    }
    private JSONObject readState(SQLiteDatabase db)throws Exception{
        JSONObject result=new JSONObject();
        try(Cursor c=db.rawQuery("SELECT json FROM settings WHERE id='preferences'",null)){
            if(c.moveToFirst())result=new JSONObject(c.getString(0));
        }
        JSONArray events=new JSONArray(),favorites=new JSONArray(),playlists=new JSONArray();
        try(Cursor c=db.rawQuery("SELECT json FROM (SELECT id,started_at,json FROM listens ORDER BY started_at DESC,id DESC LIMIT 10000) ORDER BY started_at,id",null)){
            while(c.moveToNext())events.put(new JSONObject(c.getString(0)));
        }
        try(Cursor c=db.rawQuery("SELECT id FROM favorites ORDER BY position,id",null)){
            while(c.moveToNext())favorites.put(c.getString(0));
        }
        try(Cursor c=db.rawQuery("SELECT id,name FROM playlists ORDER BY position,id",null)){
            while(c.moveToNext())playlists.put(new JSONObject().put("id",c.getString(0)).put("name",c.getString(1)));
        }
        return result.put("events",events).put("favorites",favorites).put("playlists",playlists);
    }
    static JSONObject playlistSummary(JSONObject row)throws JSONException{
        return new JSONObject().put("id",row.getString("id")).put("name",row.optString("name"));
    }
    private static final String PLAYLIST_WITH_ARTWORK="SELECT p.id,p.json,a.image FROM playlists p "
            +"LEFT JOIN playlist_artwork l ON l.playlist_id=p.id LEFT JOIN artwork a ON a.id=l.cover_id";
    JSONObject playlistById(String id)throws JSONException{
        if(!path.exists())return new JSONObject();
        SQLiteDatabase db=readOnly();
        try(Cursor c=db.rawQuery(PLAYLIST_WITH_ARTWORK+" WHERE p.id=?",new String[]{id})){
            if(!c.moveToFirst())return new JSONObject();
            JSONObject row=new JSONObject(c.getString(1));
            row.remove("position");
            if(!c.isNull(2))row.put("cover",c.getString(2));
            return row;
        }catch(SQLiteException error){
            if(db.getVersion()!=1)throw error;
            try(Cursor c=db.rawQuery("SELECT json FROM playlists WHERE id=?",new String[]{id})){
                if(!c.moveToFirst())return new JSONObject();
                JSONObject row=new JSONObject(c.getString(0));
                row.remove("position");
                return row;
            }
        }
    }
    private static void writePlaylistArtwork(SQLiteDatabase db,String id,JSONObject row)throws Exception{
        String cover=row.optString("cover");
        row.remove("cover");
        db.delete("playlist_artwork","playlist_id=?",new String[]{id});
        if(cover.isEmpty())return;
        String hash=hex(MessageDigest.getInstance("SHA-256").digest(cover.getBytes(StandardCharsets.UTF_8)));
        db.execSQL("INSERT OR IGNORE INTO artwork VALUES(?,?)",new Object[]{hash,cover});
        db.execSQL("INSERT INTO playlist_artwork VALUES(?,?)",new Object[]{id,hash});
    }
    JSONArray playlistKeys(String id,int start,int limit)throws JSONException{
        JSONArray keys=new JSONArray();
        if(!path.exists())return keys;
        try(Cursor c=getReadableDatabase().rawQuery("SELECT track_id FROM playlist_items WHERE playlist_id=? AND position>=? ORDER BY position LIMIT ?",
                new String[]{id,String.valueOf(start),String.valueOf(limit)})){
            while(c.moveToNext())keys.put(c.getString(0));
        }
        return keys;
    }
    java.util.List<String> unresolvedSpotifyTracks(int limit){
        ArrayList<String> ids=new ArrayList<>();
        if(limit<=0||!path.exists())return ids;
        try(Cursor c=readOnly().rawQuery("SELECT id FROM tracks WHERE provider='Spotify' AND (title LIKE 'Faixa Spotify • %' OR json LIKE '%\"unresolved\":true%') ORDER BY RANDOM() LIMIT ?",new String[]{String.valueOf(limit)})){
            while(c.moveToNext())ids.add(c.getString(0));
        }
        return ids;
    }
    JSONObject tracksById(Collection<String> ids)throws JSONException{
        JSONObject result=new JSONObject();
        if(ids.isEmpty()||!path.exists())return result;
        ArrayList<String> keys=new ArrayList<>(ids);
        SQLiteDatabase db=readOnly();
        for(int start=0;start<keys.size();start+=200){
            List<String> batch=keys.subList(start,Math.min(start+200,keys.size()));
            String placeholders=String.join(",",Collections.nCopies(batch.size(),"?"));
            try(Cursor c=db.rawQuery("SELECT id,json FROM tracks WHERE id IN ("+placeholders+")",batch.toArray(new String[0]))){
                while(c.moveToNext())result.put(c.getString(0),new JSONObject(c.getString(1)));
            }
        }
        return result;
    }
    JSONArray trackPage(String after,String query,int limit)throws JSONException{
        JSONArray result=new JSONArray();
        if(!path.exists())return result;
        String count=String.valueOf(Math.max(1,Math.min(limit,201)));
        String sql="SELECT id,json FROM tracks WHERE id>? ORDER BY id LIMIT ?";
        String[] args=new String[]{after,count};
        if(!query.isEmpty()){
            sql="SELECT t.id,t.json FROM (SELECT id FROM tracks INDEXED BY tracks_search_fields "
                    +"WHERE id>? AND (instr(lower(title),lower(?))>0 OR instr(lower(artist),lower(?))>0) "
                    +"ORDER BY id LIMIT ?) matches JOIN tracks t ON t.id=matches.id ORDER BY matches.id";
            args=new String[]{after,query,query,count};
        }
        try(Cursor c=getReadableDatabase().rawQuery(sql,args)){
            while(c.moveToNext())result.put(new JSONObject().put("key",c.getString(0)).put("track",new JSONObject(c.getString(1))));
        }
        return result;
    }
    long trackCount(){
        if(!path.exists())return 0;
        try(Cursor c=getReadableDatabase().rawQuery("SELECT COUNT(*) FROM tracks",null)){
            return c.moveToFirst()?c.getLong(0):0;
        }
    }
    private static Map<String,JSONObject> rows(JSONObject data,String table)throws Exception{
        LinkedHashMap<String,JSONObject> result=new LinkedHashMap<>();
        if(table.equals("tracks")){JSONObject all=MusicStore.object(data,"tracks");for(Iterator<String> it=all.keys();it.hasNext();){String k=it.next();result.put(k,all.getJSONObject(k));}return result;}
        if(table.equals("settings")){JSONObject settings=new JSONObject(data.toString());for(String k:new String[]{"tracks","events","favorites","playlists"})settings.remove(k);result.put("preferences",settings);return result;}
        JSONArray array=MusicStore.array(data,table.equals("listens")?"events":table);for(int i=0;i<array.length();i++){JSONObject row=table.equals("favorites")?new JSONObject().put("key",array.getString(i)).put("position",i):new JSONObject(array.getJSONObject(i).toString());if(table.equals("playlists"))row.put("position",i);String id=table.equals("favorites")?array.getString(i):table.equals("playlists")?row.optString("id"):row.optString("session");if(id.isEmpty())id=i+"|"+row.optString("key");result.put(id,row);}return result;
    }
    void write(String snapshot)throws Exception{JSONObject data=new JSONObject(snapshot);SQLiteDatabase db=getWritableDatabase();db.beginTransaction();try{
        JSONObject oldData=previous;
        if(!data.optString("libraryEpoch").equals(previous.optString("libraryEpoch"))){for(String t:new String[]{"settings","tracks","listens","favorites","playlists","playlist_items","playlist_artwork","artwork"})db.delete(t,null,null);oldData=new JSONObject();}
        else if(!data.optString("historyEpoch").equals(previous.optString("historyEpoch"))){db.delete("listens",null,null);oldData=new JSONObject(previous.toString());oldData.put("events",new JSONArray());}
        for(String table:new String[]{"settings","tracks","listens","favorites","playlists"}){Map<String,JSONObject> next=rows(data,table),old=rows(oldData,table);
            for(String id:old.keySet())if(!table.equals("listens")&&!table.equals("tracks")&&!next.containsKey(id)){
                if(table.equals("playlists"))db.delete("playlist_artwork","playlist_id=?",new String[]{id});
                db.delete(table,"id=?",new String[]{id});
            }
            for(Map.Entry<String,JSONObject> entry:next.entrySet()){JSONObject row=entry.getValue();
                if(old.containsKey(entry.getKey())&&old.get(entry.getKey()).toString().equals(row.toString()))continue;
                if(table.equals("playlists")&&!row.has("tracks")){
                    try(Cursor c=db.rawQuery("SELECT json FROM playlists WHERE id=?",new String[]{entry.getKey()})){
                        if(!c.moveToFirst())throw new SQLiteException("Playlist não encontrada");
                        row=new JSONObject(c.getString(0)).put("position",row.getInt("position"));
                    }
                }else if(table.equals("playlists")){
                    writePlaylistArtwork(db,entry.getKey(),row);
                }
                ContentValues values=new ContentValues();values.put("id",entry.getKey());values.put("json",row.toString());
                if(table.equals("tracks"))for(String k:new String[]{"provider","title","artist","genre"})values.put(k,row.optString(k));
                if(table.equals("listens")){values.put("track_id",row.optString("key"));values.put("started_at",row.optLong("at"));values.put("listened_ms",row.optLong("ms"));values.put("qualified",row.optBoolean("play")?1:0);}
                if(table.equals("favorites")||table.equals("playlists"))values.put("position",row.optInt("position"));
                if(table.equals("playlists"))values.put("name",row.optString("name"));
                if(table.equals("tracks")){
                    // Android 9 can ship SQLite before ON CONFLICT ... DO UPDATE.
                    if(db.update(table,values,"id=?",new String[]{entry.getKey()})==0)db.insertOrThrow(table,null,values);
                }else if(db.insertWithOnConflict(table,null,values,SQLiteDatabase.CONFLICT_REPLACE)<0)
                    throw new SQLiteException("Falha ao gravar biblioteca");
            }
        }
        Map<String,JSONObject> oldPlaylists=rows(oldData,"playlists"),newPlaylists=rows(data,"playlists");
        Set<String> changed=new HashSet<>();
        for(String id:oldPlaylists.keySet())if(!newPlaylists.containsKey(id))changed.add(id);
        for(Map.Entry<String,JSONObject> entry:newPlaylists.entrySet()){
            JSONObject old=oldPlaylists.get(entry.getKey());
            if(entry.getValue().has("tracks")&&(old==null||!MusicStore.array(old,"tracks").toString().equals(MusicStore.array(entry.getValue(),"tracks").toString())))
                changed.add(entry.getKey());
        }
        if(!oldPlaylists.keySet().equals(newPlaylists.keySet())||newPlaylists.values().stream().anyMatch(row->row.has("tracks")))
            db.execSQL("DELETE FROM artwork WHERE NOT EXISTS(SELECT 1 FROM playlist_artwork WHERE cover_id=artwork.id)");
        try(SQLiteStatement insert=db.compileStatement("INSERT INTO playlist_items VALUES(?,?,?)")){
            for(String id:changed){
                db.delete("playlist_items","playlist_id=?",new String[]{id});
                JSONObject playlist=newPlaylists.get(id);
                if(playlist==null)continue;
                JSONArray entries=MusicStore.array(playlist,"tracks");
                for(int position=0;position<entries.length();position++){
                    insert.bindString(1,id);
                    insert.bindLong(2,position);
                    insert.bindString(3,entries.getString(position));
                    insert.executeInsert();
                }
            }
        }
        db.setTransactionSuccessful();
    }finally{db.endTransaction();}
        data.remove("tracks");
        JSONArray summaries=new JSONArray();
        for(Object value:MusicStore.values(MusicStore.array(data,"playlists")))summaries.put(playlistSummary((JSONObject)value));
        previous=data.put("playlists",summaries);
    }

    long bytes(){return path.length()+new File(path+"-wal").length()+new File(path+"-shm").length();}
    JSONArray storyTracks(long cutoff)throws JSONException{
        JSONArray result=new JSONArray();
        if(!path.exists())return result;
        String query="SELECT t.json,ranked.duration FROM (SELECT l.track_id,SUM(l.listened_ms) AS duration FROM listens l "
                +"JOIN tracks m ON m.id=l.track_id WHERE l.started_at>=? AND l.started_at<=? "
                +"AND l.listened_ms>0 AND m.title<>'' GROUP BY l.track_id ORDER BY duration DESC,l.track_id LIMIT 50000) ranked "
                +"JOIN tracks t ON t.id=ranked.track_id ORDER BY ranked.duration DESC,ranked.track_id";
        try(Cursor cursor=getReadableDatabase().rawQuery(query,new String[]{String.valueOf(cutoff),String.valueOf(System.currentTimeMillis())})){
            while(cursor.moveToNext()){JSONObject row=new JSONObject(cursor.getString(0));row.put("listenedMs",cursor.getLong(1));result.put(row);}
        }
        return result;
    }

    JSONObject historySnapshot(JSONObject current,long cutoff)throws Exception{
        JSONObject result=new JSONObject(current.toString()),tracks=MusicStore.object(result,"tracks");JSONArray events=MusicStore.array(result,"events");SQLiteDatabase db=getReadableDatabase();
        db.beginTransactionNonExclusive();try{
        db.execSQL("DROP TABLE IF EXISTS temp.active_sessions");db.execSQL("CREATE TEMP TABLE active_sessions(id TEXT PRIMARY KEY)");
        try(SQLiteStatement insert=db.compileStatement("INSERT OR IGNORE INTO active_sessions VALUES(?)")){for(int i=0;i<events.length();i++){JSONObject e=events.optJSONObject(i);String id=e.optString("session");if(id.isEmpty())id=i+"|"+e.optString("key");insert.bindString(1,id);insert.executeInsert();}}
        try(Cursor c=db.rawQuery("SELECT id,json FROM tracks WHERE id IN(SELECT track_id FROM listens WHERE id IN(SELECT id FROM active_sessions))",null)){while(c.moveToNext())if(!tracks.has(c.getString(0)))tracks.put(c.getString(0),new JSONObject(c.getString(1)));}
        try(Cursor c=db.rawQuery("SELECT l.track_id,MIN(l.started_at),SUM(l.listened_ms),SUM(l.qualified),t.json,MAX(l.started_at) FROM listens l JOIN tracks t ON t.id=l.track_id WHERE l.started_at>=? AND l.started_at<=? AND NOT EXISTS(SELECT 1 FROM active_sessions a WHERE a.id=l.id) GROUP BY l.track_id,date(l.started_at/1000,'unixepoch','localtime')",new String[]{String.valueOf(cutoff),String.valueOf(System.currentTimeMillis())})){while(c.moveToNext()){String key=c.getString(0);if(!tracks.has(key))tracks.put(key,new JSONObject(c.getString(4)));events.put(new JSONObject().put("key",key).put("at",c.getLong(1)).put("ms",c.getLong(2)).put("plays",c.getInt(3)).put("lastAt",c.getLong(5)));}}
        db.execSQL("DROP TABLE active_sessions");result.put("tracks",tracks).put("events",events);db.setTransactionSuccessful();return result;
        }finally{db.endTransaction();}
    }
    JSONObject fullSnapshot()throws Exception{
        SQLiteDatabase db=getReadableDatabase();JSONObject result=new JSONObject();try(Cursor c=db.rawQuery("SELECT json FROM settings WHERE id='preferences'",null)){if(c.moveToFirst())result=new JSONObject(c.getString(0));}
        JSONObject tracks=new JSONObject();try(Cursor c=db.rawQuery("SELECT id,json FROM tracks",null)){while(c.moveToNext())tracks.put(c.getString(0),new JSONObject(c.getString(1)));}result.put("tracks",tracks);
        for(String table:new String[]{"listens","favorites","playlists"}){JSONArray list=new JSONArray();try(Cursor c=db.rawQuery("SELECT json FROM "+table+" ORDER BY "+(table.equals("listens")?"started_at,id":"position"),null)){while(c.moveToNext()){JSONObject row=new JSONObject(c.getString(0));row.remove("position");list.put(table.equals("favorites")?row.optString("key"):row);}}result.put(table.equals("listens")?"events":table,list);}return result;
    }
    private static final List<String> BACKUP_TABLES=Arrays.asList("settings","tracks","listens","favorites","playlists");
    private static final int MAXIMUM_BACKUP_ROW=8*1024*1024;
    private static final String BACKUP_FORMAT="tonal-personal-backup";
    interface BackupProgress {boolean update(long bytes);}
    private static String hex(byte[] digest){
        StringBuilder text=new StringBuilder(digest.length*2);
        for(byte value:digest){
            text.append(Character.forDigit((value>>4)&15,16));
            text.append(Character.forDigit(value&15,16));
        }
        return text.toString();
    }
    private static final class BackupWriter {
        final OutputStream stream;
        final MessageDigest hash;
        final BackupProgress progress;
        long bytes;
        BackupWriter(OutputStream stream,BackupProgress progress)throws Exception{
            this.stream=stream;this.progress=progress;hash=MessageDigest.getInstance("SHA-256");
        }
        void write(JSONObject row,boolean signed)throws IOException{
            byte[] line=(row.toString()+"\n").getBytes(StandardCharsets.UTF_8);
            if(line.length>MAXIMUM_BACKUP_ROW)throw new IOException("Registro excede 8 MiB no backup");
            stream.write(line);
            if(signed)hash.update(line);
            bytes+=line.length;
            if(!progress.update(bytes))throw new InterruptedIOException("Backup cancelado");
        }
    }
    long writeBackup(OutputStream output,String module,BackupProgress progress)throws Exception{
        BackupWriter writer=new BackupWriter(output,progress);
        writer.write(new JSONObject().put("format",BACKUP_FORMAT).put("version",2).put("module",module),true);
        SQLiteDatabase db=getReadableDatabase();
        JSONObject counts=new JSONObject();
        db.beginTransactionNonExclusive();
        try{
            for(String table:BACKUP_TABLES){
                long count=0;
                String query=table.equals("playlists")?PLAYLIST_WITH_ARTWORK+" ORDER BY p.id":"SELECT id,json FROM "+table+" ORDER BY id";
                try(Cursor cursor=db.rawQuery(query,null)){
                    while(cursor.moveToNext()){
                        JSONObject row=new JSONObject(cursor.getString(1));
                        if(table.equals("playlists")&&!cursor.isNull(2))row.put("cover",cursor.getString(2));
                        writer.write(new JSONObject().put("table",table).put("id",cursor.getString(0)).put("row",row),true);
                        count++;
                    }
                }
                if(table.equals("settings")&&count==0){
                    writer.write(new JSONObject().put("table",table).put("id","preferences").put("row",new JSONObject()),true);
                    count=1;
                }
                counts.put(table,count);
            }
            db.setTransactionSuccessful();
        }finally{db.endTransaction();}
        writer.write(new JSONObject().put("counts",counts).put("sha256",hex(writer.hash.digest())),false);
        output.flush();
        return writer.bytes;
    }
    private static byte[] backupLine(InputStream stream)throws IOException{
        ByteArrayOutputStream line=new ByteArrayOutputStream(256);
        for(int value;(value=stream.read())!=-1;){
            if(line.size()>=MAXIMUM_BACKUP_ROW)throw new IOException("Registro excede 8 MiB no backup");
            line.write(value);
            if(value=='\n')return line.toByteArray();
        }
        throw new EOFException("Backup incompleto");
    }
    static boolean isStreamingBackup(byte[] line){
        try{return new JSONObject(new String(line,StandardCharsets.UTF_8)).optInt("version")==2;}
        catch(JSONException e){return false;}
    }
    private static void insertBackupRow(SQLiteDatabase db,String table,String id,JSONObject row,String epoch)throws Exception{
        ContentValues values=new ContentValues();
        values.put("id",id);
        switch(table){
            case "settings":
                if(!id.equals("preferences")||row.has("tracks")||row.has("listens")||
                        row.has("events")||row.has("playlists")||row.has("favorites"))
                    throw new IOException("Preferências inválidas no backup");
                row.put("libraryEpoch",epoch);
                break;
            case "tracks":
                if(!MusicStore.key(row).equals(id))throw new IOException("Identificação de faixa inválida");
                for(String field:new String[]{"provider","title","artist","genre"})values.put(field,row.optString(field));
                break;
            case "listens":
                if(!(row.opt("key") instanceof String)||!(row.opt("at") instanceof Number)||
                        !(row.opt("ms") instanceof Number)||!(row.opt("play") instanceof Boolean)||
                        row.optLong("ms")<0||row.optLong("ms")>86400000)throw new IOException("Escuta inválida no backup");
                values.put("track_id",row.getString("key"));
                values.put("started_at",row.getLong("at"));
                values.put("listened_ms",row.getLong("ms"));
                values.put("qualified",row.getBoolean("play")?1:0);
                break;
            case "favorites":
                if(!id.equals(row.optString("key"))||row.optInt("position",-1)<0)
                    throw new IOException("Posição de favorita inválida no backup");
                values.put("position",row.getInt("position"));
                break;
            case "playlists":
                if(!id.equals(row.optString("id"))||row.optInt("position",-1)<0||
                        row.optJSONArray("tracks")==null||row.getJSONArray("tracks").length()>1000||
                        row.optString("cover").length()>262200)throw new IOException("Playlist inválida no backup");
                values.put("position",row.getInt("position"));
                values.put("name",row.optString("name"));
                break;
        }
        if(table.equals("playlists"))writePlaylistArtwork(db,id,row);
        values.put("json",row.toString());
        db.insertOrThrow(table,null,values);
        if(!table.equals("playlists"))return;
        JSONArray entries=row.getJSONArray("tracks");
        try(SQLiteStatement insert=db.compileStatement("INSERT INTO playlist_items VALUES(?,?,?)")){
            for(int position=0;position<entries.length();position++){
                Object track=entries.get(position);
                if(!(track instanceof String)||((String)track).isEmpty())throw new IOException("Item de playlist inválido");
                insert.bindString(1,id);
                insert.bindLong(2,position);
                insert.bindString(3,(String)track);
                insert.executeInsert();
            }
        }
    }
    JSONObject readBackup(InputStream input,String module,BackupProgress progress)throws Exception{
        byte[] line=backupLine(input);
        JSONObject header=new JSONObject(new String(line,StandardCharsets.UTF_8));
        if(!BACKUP_FORMAT.equals(header.optString("format"))||header.optInt("version")!=2||
                !module.equals(header.optString("module")))throw new IOException("Backup incompatível com este player");
        long bytes=line.length;
        MessageDigest hash=MessageDigest.getInstance("SHA-256");
        hash.update(line);
        long[] counts=new long[BACKUP_TABLES.size()];
        String epoch=UUID.randomUUID().toString();
        SQLiteDatabase db=getWritableDatabase();
        db.beginTransactionNonExclusive();
        try{
            for(String table:Arrays.asList("playlist_items","playlist_artwork","artwork","settings","tracks","listens","favorites","playlists"))db.delete(table,null,null);
            int previousTable=-1;
            while(true){
                line=backupLine(input);
                bytes+=line.length;
                if(!progress.update(bytes))throw new InterruptedIOException("Restauração cancelada");
                JSONObject record=new JSONObject(new String(line,StandardCharsets.UTF_8));
                if(record.has("sha256")){
                    JSONObject expected=record.getJSONObject("counts");
                    boolean valid=input.read()==-1&&counts[0]==1&&expected.length()==counts.length&&
                            hex(hash.digest()).equals(record.optString("sha256"));
                    for(int i=0;i<counts.length;i++)valid&=expected.optLong(BACKUP_TABLES.get(i),-1)==counts[i];
                    if(!valid)throw new IOException("Backup corrompido ou incompleto");
                    break;
                }
                String table=record.getString("table"),id=record.getString("id");
                int index=BACKUP_TABLES.indexOf(table);
                if(index<0||index<previousTable||id.isEmpty())throw new IOException("Registro inválido no backup");
                insertBackupRow(db,table,id,record.getJSONObject("row"),epoch);
                counts[index]++;
                previousTable=index;
                hash.update(line);
            }
            db.setTransactionSuccessful();
        }finally{db.endTransaction();}
        return read();
    }
}
