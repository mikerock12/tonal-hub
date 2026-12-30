#include <jni.h>
#include <memory>
#include "playlist/SearchLog.hpp"
#include "playlist/SearchSuggest.hpp"
#include "playlist/TextPlaylistCore.hpp"
#include <string>
#include <vector>
#include <stdexcept>

namespace {
std::string bytes(JNIEnv *e,jbyteArray a){if(!a)return {};jsize n=e->GetArrayLength(a);if(n>128*1024)return {};std::string s(n,'\0');e->GetByteArrayRegion(a,0,n,reinterpret_cast<jbyte*>(s.data()));return s;}
jstring string(JNIEnv *e,const std::string &s){auto cls=e->FindClass("java/lang/String");auto ctor=e->GetMethodID(cls,"<init>","([BLjava/lang/String;)V");auto b=e->NewByteArray(jsize(s.size()));e->SetByteArrayRegion(b,0,jsize(s.size()),reinterpret_cast<const jbyte*>(s.data()));auto utf=e->NewStringUTF("UTF-8");auto result=static_cast<jstring>(e->NewObject(cls,ctor,b,utf));e->DeleteLocalRef(b);e->DeleteLocalRef(utf);e->DeleteLocalRef(cls);return result;}
std::string fromString(JNIEnv *e,jstring s){if(!s)return {};auto cls=e->FindClass("java/lang/String");auto method=e->GetMethodID(cls,"getBytes","(Ljava/lang/String;)[B");auto utf=e->NewStringUTF("UTF-8");auto b=static_cast<jbyteArray>(e->CallObjectMethod(s,method,utf));auto out=bytes(e,b);e->DeleteLocalRef(b);e->DeleteLocalRef(utf);e->DeleteLocalRef(cls);return out;}
jobjectArray strings(JNIEnv *e,const std::vector<std::string> &values){auto cls=e->FindClass("java/lang/String");auto a=e->NewObjectArray(jsize(values.size()),cls,nullptr);for(jsize i=0;i<jsize(values.size());++i){auto s=string(e,values[i]);e->SetObjectArrayElement(a,i,s);e->DeleteLocalRef(s);}e->DeleteLocalRef(cls);return a;}
void error(JNIEnv *e,const std::exception &x){auto cls=e->FindClass("java/lang/IllegalArgumentException");e->ThrowNew(cls,x.what());e->DeleteLocalRef(cls);}
}
extern "C" JNIEXPORT jobjectArray JNICALL Java_app_tonal_android_TextPlaylistNative_parse(JNIEnv *e,jclass,jbyteArray text,jint format,jbyteArray artist){
    try{if(!text||e->GetArrayLength(text)>128*1024)throw std::length_error("Texto acima de 128 KiB");auto parsed=tonal::playlist::parse(bytes(e,text),format,bytes(e,artist));std::vector<std::string> out{parsed.detectedArtist};for(const auto &s:parsed.songs){out.push_back(s.artist);out.push_back(s.title);out.push_back(s.original);}return strings(e,out);}catch(const std::exception &x){error(e,x);return nullptr;}
}
// 0.18.2: the progressive lookup (artist identity, versions, availability) runs in shared C++.
// Java keeps one native Lookup per reference, only on the UI thread, and frees it when done.
namespace {
namespace tp=tonal::playlist;
tp::Lookup *lookup(jlong h){return reinterpret_cast<tp::Lookup*>(h);}
std::vector<std::string> list(JNIEnv *e,jobjectArray a,size_t maxItems){
    std::vector<std::string> out;if(!a)return out;const jsize n=e->GetArrayLength(a);if(size_t(n)>maxItems)throw std::length_error("Resposta grande demais");
    for(jsize i=0;i<n;++i){auto s=static_cast<jstring>(e->GetObjectArrayElement(a,i));out.push_back(fromString(e,s));if(s)e->DeleteLocalRef(s);}return out;
}
std::vector<std::string> split(const std::string &s,char separator='\x1f'){std::vector<std::string> out;if(s.empty())return out;size_t start=0;for(size_t p;(p=s.find(separator,start))!=std::string::npos;start=p+1)out.push_back(s.substr(start,p-start));out.push_back(s.substr(start));return out;}
// 13 fields per track: id, uri, title, album, albumType, releaseDate, artists(0x1f), artistIds(0x1f), popularity, durationMs, playable, restriction, linkedFrom.
std::vector<tp::Candidate> candidates(JNIEnv *e,jobjectArray fields,size_t limit){
    const auto f=list(e,fields,13*limit);if(f.size()%13)throw std::length_error("Campos de faixa inválidos");std::vector<tp::Candidate> out;
    for(size_t i=0;i<f.size();i+=13){tp::Candidate c;c.id=f[i];c.uri=f[i+1];c.title=f[i+2];c.album=f[i+3];c.albumType=f[i+4];c.releaseDate=f[i+5];c.artists=split(f[i+6]);c.artistIds=split(f[i+7]);
        c.popularity=std::atoi(f[i+8].c_str());c.durationMs=std::atoi(f[i+9].c_str());c.playable=std::atoi(f[i+10].c_str());c.restriction=f[i+11];c.linkedFrom=f[i+12];out.push_back(std::move(c));}
    return out;
}
std::vector<std::string> decisionStrings(const tp::Decision &d){
    std::vector<std::string> out{tp::code(d.match),tp::label(d.match),std::to_string(d.choice),d.autoSelect?"1":"0",d.reason};
    for(const auto &x:d.ordered){out.push_back(std::to_string(x.index));out.push_back(tp::code(x.match));out.push_back(tp::label(x.match));out.push_back(x.safe?"1":"0");out.push_back(x.reason);out.push_back(tp::requestedArtistResult(x.match)?"1":"0");out.push_back(tp::group(x.match));}
    return out;
}
}
extern "C" JNIEXPORT jlong JNICALL Java_app_tonal_android_TextPlaylistNative_lookupCreate(JNIEnv *e,jclass,jbyteArray artist,jbyteArray title,jbyteArray original,jint pass,jint artistBudget,jlong titleIndex){
    try {
        auto result=std::make_unique<tp::Lookup>(tp::Song{bytes(e,artist),bytes(e,title),bytes(e,original)},"from_token",pass==1?6:18,artistBudget,static_cast<tp::Pass>(pass));
        result->setAlbumTitleIndex(reinterpret_cast<tp::AlbumTitleIndex*>(titleIndex));
        return reinterpret_cast<jlong>(result.release());
    }catch(const std::exception &x){error(e,x);return 0;}
}
extern "C" JNIEXPORT jlong JNICALL Java_app_tonal_android_TextPlaylistNative_albumTitleIndexCreate(JNIEnv *e,jclass){
    try{return reinterpret_cast<jlong>(new tp::AlbumTitleIndex);}catch(const std::exception &x){error(e,x);return 0;}
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_TextPlaylistNative_albumTitleIndexFree(JNIEnv *,jclass,jlong h){
    delete reinterpret_cast<tp::AlbumTitleIndex*>(h);
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_TextPlaylistNative_lookupCut(JNIEnv *,jclass,jlong h){lookup(h)->cut();}
extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_TextPlaylistNative_lookupKey(JNIEnv *e,jclass,jbyteArray artist,jbyteArray title){return string(e,tp::lookupKey({bytes(e,artist),bytes(e,title),{}}));}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_TextPlaylistNative_lookupFree(JNIEnv*,jclass,jlong h){delete lookup(h);}
// [kind, path, label, albumId, albumName, albumType, albumDate, albumImage, key1, value1, ...]; kind "" = finished.
extern "C" JNIEXPORT jobjectArray JNICALL Java_app_tonal_android_TextPlaylistNative_lookupNext(JNIEnv *e,jclass,jlong h){
    if(!h)return nullptr;const auto r=lookup(h)->next();
    static const char *kinds[]={"","tracks","artists","albums","albumTracks"};
    std::vector<std::string> out{kinds[r.kind],r.path,r.label,r.album.id,r.album.name,r.album.type,r.album.releaseDate,r.album.image};
    for(const auto &[k,v]:r.query){out.push_back(k);out.push_back(v);}return strings(e,out);
}
extern "C" JNIEXPORT jintArray JNICALL Java_app_tonal_android_TextPlaylistNative_lookupTracks(JNIEnv *e,jclass,jlong h,jobjectArray fields,jint total){
    try{if(!h)return nullptr;const auto input=candidates(e,fields,60);
        const auto map=lookup(h)->acceptTracks(input,total);auto a=e->NewIntArray(jsize(map.size()));e->SetIntArrayRegion(a,0,jsize(map.size()),map.data());return a;
    }catch(const std::exception &x){error(e,x);return nullptr;}
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_TextPlaylistNative_lookupArtists(JNIEnv *e,jclass,jlong h,jobjectArray pairs,jboolean seed){
    try{if(!h)return;const auto f=list(e,pairs,2*50);std::vector<tp::ArtistHit> hits;for(size_t i=0;i+1<f.size();i+=2)hits.push_back({f[i],f[i+1]});
        if(seed)lookup(h)->seedArtists(hits);else lookup(h)->acceptArtists(hits);}catch(const std::exception &x){error(e,x);}
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_TextPlaylistNative_lookupAlbums(JNIEnv *e,jclass,jlong h,jobjectArray fields,jint total){
    try{if(!h)return;const auto f=list(e,fields,5*50);std::vector<tp::AlbumHit> hits;for(size_t i=0;i+4<f.size();i+=5)hits.push_back({f[i],f[i+1],f[i+2],f[i+3],f[i+4]});lookup(h)->acceptAlbums(hits,total);}catch(const std::exception &x){error(e,x);}
}
// Profile pinned by the user for every line of this artist (V3 section 3).
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_TextPlaylistNative_lookupSetPreferred(JNIEnv *e,jclass,jlong h,jbyteArray id,jbyteArray reason,jbyteArray name){
    if(!h)return;tp::Context ctx;ctx.preferredId=bytes(e,id);ctx.preferredReason=bytes(e,reason);ctx.preferredName=bytes(e,name);lookup(h)->setContext(ctx);
}
// 0.28.0: the answer came from a page the app already had, so it does not spend the lookup's network budget.
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_TextPlaylistNative_lookupReused(JNIEnv *,jclass,jlong h){if(h)lookup(h)->reused();}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_TextPlaylistNative_lookupPeek(JNIEnv *,jclass,jlong h){if(h)lookup(h)->peekDiscography();}
// true: the pending request was only a look at loaded pages; the caller asks lookupNext again instead of the network.
extern "C" JNIEXPORT jboolean JNICALL Java_app_tonal_android_TextPlaylistNative_lookupMiss(JNIEnv *,jclass,jlong h){if(!h||!lookup(h)->peeking())return false;lookup(h)->miss();return true;}
// Decide again over recordings already loaded (13 fields each, same order), without any request.
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_TextPlaylistNative_lookupReview(JNIEnv *e,jclass,jlong h,jobjectArray fields){
    try{if(h)lookup(h)->review(candidates(e,fields,200));}catch(const std::exception &x){error(e,x);}
}
// rows, 3 values each: artist, title, recordings (0x1e between items; uri, title, album, playable, artists(0x1d), artistIds(0x1d) split by 0x1f).
// Result, 4 values per hint: artist, id, name, lines.
extern "C" JNIEXPORT jobjectArray JNICALL Java_app_tonal_android_TextPlaylistNative_profileHints(JNIEnv *e,jclass,jobjectArray rows){
    try{const auto f=list(e,rows,3*1200);std::vector<tp::ProfileEvidence> evidence;
        for(size_t i=0;i+2<f.size();i+=3){tp::ProfileEvidence x{{f[i],f[i+1],{}},{}};
            for(const auto &item:split(f[i+2],'\x1e')){auto v=split(item);v.resize(6);tp::Candidate c;c.uri=v[0];c.title=v[1];c.album=v[2];c.playable=std::atoi(v[3].c_str());c.artists=split(v[4],'\x1d');c.artistIds=split(v[5],'\x1d');x.candidates.push_back(std::move(c));}
            if(!x.candidates.empty())evidence.push_back(std::move(x));}
        std::vector<std::string> out;for(const auto &h:tp::suggestProfiles(evidence)){out.push_back(h.artist);out.push_back(h.id);out.push_back(h.name);out.push_back(std::to_string(h.lines));}return strings(e,out);
    }catch(const std::exception &x){error(e,x);return nullptr;}
}
// ---- 0.28.0: suggestions while typing. Java draws, keeps the time and sends the request; every rule is in SearchSuggest. ----
namespace {
namespace sg=tp::suggest;
sg::Session *session(jlong h){return reinterpret_cast<sg::Session*>(h);}
// 9 fields per recording: uri, title, album, albumType, year, artists(0x1f), artistIds(0x1f), playable, asked.
std::vector<sg::Item> suggestItems(JNIEnv *e,jobjectArray fields){
    const auto f=list(e,fields,9*1000);if(f.size()%9)throw std::length_error("Campos de sugestão inválidos");std::vector<sg::Item> out;
    for(size_t i=0;i<f.size();i+=9)out.push_back({f[i],f[i+1],f[i+2],f[i+3],f[i+4],split(f[i+5]),split(f[i+6]),std::atoi(f[i+7].c_str()),f[i+8]});return out;
}
std::vector<sg::ArtistItem> suggestArtists(JNIEnv *e,jobjectArray pairs){const auto f=list(e,pairs,2*100);std::vector<sg::ArtistItem> out;for(size_t i=0;i+1<f.size();i+=2)out.push_back({f[i],f[i+1],{}});return out;}
}
#define SUGGEST(type,name) extern "C" JNIEXPORT type JNICALL Java_app_tonal_android_TextPlaylistNative_suggest##name
SUGGEST(jlong,Create)(JNIEnv *e,jclass){try{return reinterpret_cast<jlong>(new sg::Session);}catch(const std::exception &x){error(e,x);return 0;}}
SUGGEST(void,Free)(JNIEnv *,jclass,jlong h){delete session(h);}
SUGGEST(void,Add)(JNIEnv *e,jclass,jlong h,jobjectArray items,jobjectArray artists){
    try{for(auto &i:suggestItems(e,items))session(h)->add(std::move(i));for(auto &a:suggestArtists(e,artists))session(h)->addArtist(std::move(a));}catch(const std::exception &x){error(e,x);}
}
SUGGEST(jint,Epoch)(JNIEnv *,jclass,jlong h,jint epoch){session(h)->setEpoch(epoch);return jint(session(h)->size());}
SUGGEST(void,Open)(JNIEnv *e,jclass,jlong h,jbyteArray artist,jbyteArray title,jbyteArray preferred){session(h)->open({bytes(e,artist),bytes(e,title),{}},bytes(e,preferred));}
SUGGEST(void,Close)(JNIEnv *,jclass,jlong h){session(h)->close();}
SUGGEST(void,Type)(JNIEnv *e,jclass,jlong h,jboolean artist,jbyteArray value,jlong now){session(h)->type(artist?sg::Kind::Artist:sg::Kind::Track,bytes(e,value),now);}
SUGGEST(void,UseArtist)(JNIEnv *e,jclass,jlong h,jbyteArray id,jbyteArray name,jbyteArray title){session(h)->useArtist({bytes(e,id),bytes(e,name),{}},bytes(e,title));}
SUGGEST(void,Ask)(JNIEnv *,jclass,jlong h,jlong now){session(h)->ask(now);}
// ["wait", ms] | ["fetch", ticket, query, "artist"|"track"] | ["none"]
SUGGEST(jobjectArray,Next)(JNIEnv *e,jclass,jlong h,jlong now,jboolean blocked){
    auto &s=*session(h);if(s.verdict(now,blocked)==sg::Verdict::Waiting)return strings(e,{"wait",std::to_string(s.waitMs(now)+1)});
    if(const auto t=s.begin(now,blocked))return strings(e,{"fetch",std::to_string(t->id),t->query,t->kind==sg::Kind::Artist?"artist":"track"});
    return strings(e,{"none"});
}
SUGGEST(void,Sent)(JNIEnv *,jclass,jlong h){session(h)->sent();}
SUGGEST(void,Accept)(JNIEnv *e,jclass,jlong h,jlong ticket,jobjectArray items,jobjectArray artists,jlong now){
    try{session(h)->accept(ticket,suggestItems(e,items),suggestArtists(e,artists),now);}catch(const std::exception &x){session(h)->fail(ticket);error(e,x);}
}
SUGGEST(void,Fail)(JNIEnv *,jclass,jlong h,jlong ticket){session(h)->fail(ticket);}
// First the status line, then 4 values per suggestion: "track"|"artist", uri|id, note|name, caution.
SUGGEST(jobjectArray,List)(JNIEnv *e,jclass,jlong h,jlong now,jboolean blocked){
    const auto &s=*session(h);std::vector<std::string> out{s.status(now,blocked)};const bool artists=s.kind()==sg::Kind::Artist;
    for(const auto &x:s.suggestions()){
        if(artists){const auto &a=s.artist(x.index);out.insert(out.end(),{"artist",a.id,a.name,""});}
        else out.insert(out.end(),{"track",s.item(x.index).uri,sg::note(x),sg::caution(x)});
    }
    return strings(e,out);
}
SUGGEST(void,Selected)(JNIEnv *e,jclass,jlong h,jbyteArray uri){session(h)->selected(session(h)->fromSpotify(bytes(e,uri)));}
// [requests that reached Spotify, choices, choices answered without Spotify]
SUGGEST(jintArray,Counts)(JNIEnv *e,jclass,jlong h){const jint v[]={session(h)->remoteRequests(),session(h)->selections(),session(h)->localHits()};auto a=e->NewIntArray(3);if(a)e->SetIntArrayRegion(a,0,3,v);return a;}
#undef SUGGEST
extern "C" JNIEXPORT jboolean JNICALL Java_app_tonal_android_TextPlaylistNative_lookupDiscographyComplete(JNIEnv*,jclass,jlong h){return h&&lookup(h)->discographyComplete();}
extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_TextPlaylistNative_referenceKey(JNIEnv *e,jclass,jbyteArray artist,jbyteArray title){return string(e,tp::referenceKey({bytes(e,artist),bytes(e,title),{}}));}
// pairs: artist, title, artist, title... in list order.
extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_TextPlaylistNative_fingerprint(JNIEnv *e,jclass,jobjectArray pairs){
    try{const auto f=list(e,pairs,2*tp::kReviewMax);std::vector<tp::Song> songs;for(size_t i=0;i+1<f.size();i+=2)songs.push_back({f[i],f[i+1],{}});return string(e,tp::fingerprint(songs));}catch(const std::exception &x){error(e,x);return nullptr;}
}
extern "C" JNIEXPORT void JNICALL Java_app_tonal_android_TextPlaylistNative_lookupFail(JNIEnv *e,jclass,jlong h,jint status,jbyteArray message){if(h)lookup(h)->fail(status,bytes(e,message));}
extern "C" JNIEXPORT jboolean JNICALL Java_app_tonal_android_TextPlaylistNative_lookupFinished(JNIEnv*,jclass,jlong h){return h&&lookup(h)->finished();}
extern "C" JNIEXPORT jint JNICALL Java_app_tonal_android_TextPlaylistNative_lookupRequests(JNIEnv*,jclass,jlong h){return h?lookup(h)->requests():0;}
extern "C" JNIEXPORT jint JNICALL Java_app_tonal_android_TextPlaylistNative_lookupBackoff(JNIEnv*,jclass,jlong h){return h?lookup(h)->backoffMs():0;}
// [code, label, choice, autoSelect, reason, then per ordered candidate: index, code, label, safe, reason, requestedArtist, group]
extern "C" JNIEXPORT jobjectArray JNICALL Java_app_tonal_android_TextPlaylistNative_lookupDecision(JNIEnv *e,jclass,jlong h){return h?strings(e,decisionStrings(lookup(h)->decision())):nullptr;}
// ["1"|"0" resolved, id1, name1, ...] for the per-import artist cache.
extern "C" JNIEXPORT jobjectArray JNICALL Java_app_tonal_android_TextPlaylistNative_lookupResolvedArtists(JNIEnv *e,jclass,jlong h){
    if(!h)return nullptr;std::vector<std::string> out{lookup(h)->artistsResolved()?"1":"0"};for(const auto &a:lookup(h)->artists()){out.push_back(a.id);out.push_back(a.name);}return strings(e,out);
}
extern "C" JNIEXPORT jobjectArray JNICALL Java_app_tonal_android_TextPlaylistNative_lookupTrace(JNIEnv *e,jclass,jlong h){return h?strings(e,lookup(h)->trace()):nullptr;}
// 0.27.0 search log. info: list, app, createdAt, requests, limited. rows, 11 fields each: artist, title, original, section, code,
// status, reason, trace (0x1f), choice, candidates (0x1e between items; title, artist, album, year, uri, label, reason split by 0x1f), manual.
extern "C" JNIEXPORT jbyteArray JNICALL Java_app_tonal_android_TextPlaylistNative_searchLog(JNIEnv *e,jclass,jobjectArray info,jobjectArray rows){
    namespace sl=tp::searchlog;
    try{
        const auto head=list(e,info,5),f=list(e,rows,11*4000);if(head.size()!=5||f.size()%11)throw std::length_error("Campos do log inválidos");
        std::vector<sl::Row> out;
        for(size_t i=0;i<f.size();i+=11){
            sl::Row row{f[i],f[i+1],f[i+2],f[i+3],f[i+4],f[i+5],f[i+6],split(f[i+7]),{},std::atoi(f[i+8].c_str()),f[i+10]=="1"};
            for(const auto &item:split(f[i+9],'\x1e')){auto c=split(item);c.resize(7);row.candidates.push_back({c[0],c[1],c[2],c[3],c[4],c[5],c[6]});}
            out.push_back(std::move(row));
        }
        const auto log=sl::toText({head[0],head[1],head[2],std::atoi(head[3].c_str()),std::atoi(head[4].c_str())},out);
        auto a=e->NewByteArray(jsize(log.size()));if(a)e->SetByteArrayRegion(a,0,jsize(log.size()),reinterpret_cast<const jbyte*>(log.data()));return a;
    }catch(const std::exception &x){error(e,x);return nullptr;}
}
extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_TextPlaylistNative_searchLogName(JNIEnv *e,jclass,jstring name,jstring stamp){return string(e,tp::searchlog::fileName(fromString(e,name),fromString(e,stamp)));}
extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_TextPlaylistNative_overLimit(JNIEnv *e,jclass,jint selected){return string(e,tp::overLimit(selected));}
extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_TextPlaylistNative_addProblem(JNIEnv *e,jclass,jint active,jint stored,jint added){return string(e,tp::addProblem(active,stored,added));}
extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_TextPlaylistNative_normalize(JNIEnv *e,jclass,jbyteArray value){return string(e,tp::normalize(bytes(e,value)));}
extern "C" JNIEXPORT jstring JNICALL Java_app_tonal_android_TextPlaylistNative_label(JNIEnv *e,jclass,jbyteArray value){return string(e,tp::label(tp::matchFromCode(bytes(e,value))));}

#include "playback/ListeningMixCore.hpp"
#include "playback/QueueMergeCore.hpp"
extern "C" JNIEXPORT jintArray JNICALL Java_app_tonal_android_ListeningMixNative_alignQueue(JNIEnv *e,jclass,jobjectArray prepared,jobjectArray observed){
 if(!prepared||!observed||e->GetArrayLength(prepared)>500||e->GetArrayLength(observed)>101)return nullptr;
 auto read=[&](jobjectArray array){std::vector<std::string> out;for(jsize n=0;n<e->GetArrayLength(array);++n){auto value=static_cast<jstring>(e->GetObjectArrayElement(array,n));auto s=fromString(e,value);if(value)e->DeleteLocalRef(value);if(s.empty()||s.size()>256)throw std::length_error("URI inválida na fila");out.push_back(std::move(s));}return out;};
 try{auto old=read(prepared),seen=read(observed);auto result=tonal::queue::align(old,seen);result.matches.push_back(result.suffix);auto a=e->NewIntArray(jsize(result.matches.size()));e->SetIntArrayRegion(a,0,jsize(result.matches.size()),result.matches.data());return a;}catch(const std::exception &x){error(e,x);return nullptr;}
}
namespace {
jintArray mixInts(JNIEnv*e,const std::vector<int>&v){auto a=e->NewIntArray(jsize(v.size()));e->SetIntArrayRegion(a,0,jsize(v.size()),v.data());return a;}
std::vector<tonal::mix::Track> mixTracks(JNIEnv*e,jobjectArray array,int limit){std::vector<tonal::mix::Track> out;if(!array)return out;int n=e->GetArrayLength(array);if(n%7||n>limit*7)return out;for(int i=0;i<n;i+=7){std::string f[7];for(int j=0;j<7;++j){auto s=static_cast<jstring>(e->GetObjectArrayElement(array,i+j));f[j]=fromString(e,s);e->DeleteLocalRef(s);}int year=std::atoi(f[4].c_str()),heard=std::atoi(f[5].c_str());out.push_back({f[0],f[1],f[2],f[3],year,bool(heard&1),bool(heard&2),unsigned(std::atoi(f[6].c_str())),bool(heard&4)});}return out;}
}
extern "C" JNIEXPORT jintArray JNICALL Java_app_tonal_android_ListeningMixNative_order(JNIEnv*e,jclass,jint count,jint seed){return mixInts(e,tonal::mix::order(count,seed));}
extern "C" JNIEXPORT jintArray JNICALL Java_app_tonal_android_ListeningMixNative_window(JNIEnv*e,jclass,jint count,jint selected,jboolean random,jint seed,jint max){return mixInts(e,tonal::mix::window(count,selected,random,uint32_t(seed),max));}
extern "C" JNIEXPORT jintArray JNICALL Java_app_tonal_android_ListeningMixNative_plan(JNIEnv*e,jclass,jobjectArray source,jobjectArray pool,jint selected,jboolean random,jboolean discover,jint seed,jboolean album){try{return mixInts(e,tonal::mix::plan(mixTracks(e,source,500),mixTracks(e,pool,120),selected,random,discover,seed,album));}catch(const std::exception&x){error(e,x);return nullptr;}}
extern "C" JNIEXPORT jobjectArray JNICALL Java_app_tonal_android_ListeningMixNative_queries(JNIEnv*e,jclass,jstring genres,jint year){return strings(e,tonal::mix::queries(fromString(e,genres),year));}
