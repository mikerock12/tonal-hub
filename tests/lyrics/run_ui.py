"""Exercise the actual LyricsPage with isolated services and synthetic text, without account/network access."""
import os
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'out/lyrics-inline-ui'
QT = Path(os.environ.get('QTDIR', str(ROOT / 'out/tools/Qt/6.8.3/msvc2022_64')))


def main():
    module = OUT / 'LyricsHarness'
    module.mkdir(parents=True, exist_ok=True)
    (module / 'qmldir').write_text('module LyricsHarness\nsingleton App 1.0 App.qml\nsingleton Lyrics 1.0 Lyrics.qml\nsingleton Theme 1.0 Theme.qml\n', encoding='utf-8')
    shutil.copyfile(ROOT / 'qml/Theme.qml', module / 'Theme.qml')
    (module / 'Lyrics.qml').write_text('pragma Singleton\nimport QtQuick\nQtObject { enum Status { Idle, Loading, Synced, Plain, Instrumental, NotFound, Error } }\n', encoding='utf-8')
    (module / 'App.qml').write_text('''pragma Singleton
import QtQuick
QtObject {
    function dominantColor(url, callback) { callback("#344455") }
    property QtObject audio:QtObject{property var metrics:({});property bool visualizerActive:false}
    property QtObject player: QtObject {
        property string trackUri: "spotify:track:fixture"
        property string coverUrl: ""
        property int positionMs: 0
        property bool isPlaying: false
        property string trackName: "Synthetic song"
        property string artistsText: "Example artist"
        property var artists: [{name:"Example artist",id:"AAAAAAAAAAAAAAAAAAAAAA"}]
        property string albumName: "Example album"
        property string albumUri: "spotify:album:BBBBBBBBBBBBBBBBBBBBBB"
        property bool liked: false
        function togglePlay(){isPlaying=!isPlaying}
        function toggleLike(){liked=!liked}
        signal positionChanged()
        signal stateChanged()
        signal trackChanged()
        function seek(ms) { positionMs = ms }
    }
    property QtObject lyrics: QtObject {
        property bool active: false
        property int status: 3
        property var lines: [{time:-1,text:"Hello world"},{time:-1,text:""},{time:-1,text:"A synthetic verse"}]
        signal changed()
        function lineAt(ms) { return 0 }
        function lineTime(i) { return -1 }
        function retry() {}
        property int reloadCalls:0
        function reload(){reloadCalls++}
        property string providerId: "lrclib"
        property string providerLabel: "LRCLIB"
    }
    property QtObject music: QtObject {
        property var current: ({uri:"spotify:track:fixture"})
        property string background:"Aurora"
        property string photo:""
        property var lyricStyle:({lyricFont:"Sans",translationFont:"Sans",lyricColor:"#F5F5F5",translationColor:"#CEE9F0",lyricSize:26,translationSize:21})
        function setLyricStyle(key,value){let style=Object.assign({},lyricStyle);style[key]=value;lyricStyle=style}
        property var lines: []
        property string lyricStatus: ""
        // 0.24.0: modo da letra, fonte e tradução (o C++ real fica em MusicCompanion + src/lyrics).
        property string lyricViewMode: "bilingual"
        property var translationInfo: ({})
        property string lyricSource: "LRCLIB"
        property string manualTranslationProvider: ""
        property var translationProviders: [{id:"mymemory",label:"MyMemory",implemented:true,activation:"enabled",enabled:true,quotaText:"Cota gratuita de hoje: cerca de 5000 de 5000 caracteres",note:"API pública sem chave."},{id:"google_web",label:"Google Tradutor",implemented:true,unofficial:true,activation:"enabled",enabled:true,note:"Sem chave."}]
        property var lyricSourceInfo: ({})
        property var sourceTestResults: []
        property bool sourceTesting: false
        function testSources(){sourceTestResults=[{id:"lrclib",label:"LRCLIB",role:"lyrics",status:"found",ms:640,detail:"Letra sincronizada"},{id:"unison",label:"Unison (Better Lyrics)",role:"lyrics",status:"not_found",ms:410,detail:""},{id:"mymemory",label:"MyMemory",role:"translation",status:"rate_limited",ms:300,detail:"quota"},{id:"google_web",label:"Google Tradutor",role:"translation",status:"found",ms:520,detail:""}]}
        function referenceLinks(){return [{id:"utanet",label:"Uta-Net (consulta)",url:"https://www.google.com/search?q=site%3Auta-net.com"},{id:"genius",label:"Genius (consulta)",url:"https://www.google.com/search?q=site%3Agenius.com"}]}
        property var importedFiles: []
        function importLyricsFile(url,translation){importedFiles=importedFiles.concat([translation]);return true}
        property var translateWithCalls: []
        function translateWith(id){translateWithCalls=translateWithCalls.concat([id])}
        property var lyricProviders: ({localSidecar:true,lrclib:true,unison:true,karalyr:true,netease:true,kugou:true,qqmusic:true,migu:true,lyricsovh:true})
        function setLyricProvider(id,on){let m=Object.assign({},lyricProviders);m[id]=on;lyricProviders=m}
        function setTranslationProvider(id,on){translationProviders=translationProviders.map(p=>p.id===id?Object.assign({},p,{enabled:on,activation:on?"enabled":"disabled"}):p)}
        function lyricSourceRegistry(){return [{id:"local",key:"localSidecar",label:"Arquivo local",implemented:true,note:"No computador."},{id:"lrclib",key:"lrclib",label:"LRCLIB",implemented:true,note:"API pública."},{id:"unison",key:"unison",label:"Unison (Better Lyrics)",implemented:true,note:"Crédito a quem enviou."},{id:"netease",key:"netease",label:"NetEase Cloud Music",implemented:true,unofficial:true,note:"Herdada."},{id:"utanet",key:"utanet",label:"Uta-Net",implemented:false,note:"Só consulta externa."}]}
        property bool busy: false
        function refreshMetadata(){}
        function insights(days){return {vibe:"Clima intenso",ms:60000,plays:3,coverage:1,lyricCoverage:1,artistCount:1,albumCount:1,modelCoverage:1,themes:[{label:"rebeldia",percent:75}],artists:[{label:"Artista de teste",ms:60000,plays:3,trackCount:1,tracks:[]}],albums:[],genres:[],model:"Modelo de teste"}}
        property bool syncEnabled:true
        property int syncOffset:0
        function alignLyrics(row,pos){syncOffset=row*1000-pos;syncEnabled=true}
        function lineAt(pos){return syncEnabled?0:-1}
        function exportSyncFeedback(url){return true}
        signal changed()
        property string lastLanguage: ""
        property int fetchCalls: 0
        function fetchLyrics(){fetchCalls++}
        function reloadLyrics(){fetchCalls++}
        property int translateCalls: 0
        property string displayedProvider: ""
        function useDisplayedLyrics(uri, source, providerId, providerLabel) {
            displayedProvider = providerId || ""
            if (uri !== current.uri) return false
            lines = source.slice()
            return true
        }
        function translate(language) { translateCalls++; lastLanguage=language; busy=true; lyricStatus="Traduzindo para pt-BR" }
    }
}
''', encoding='utf-8')
    # Use the production page, changing only its module import for the test doubles.
    (OUT / 'LyricsPage.qml').write_text('import LyricsHarness 1.0\n' + (ROOT / 'qml/pages/LyricsPage.qml').read_text(encoding='utf-8').replace('qrc:/companion/qml/companion','.'), encoding='utf-8')
    for source in [*(ROOT / 'qml/companion').glob('*.qml'), *(ROOT / 'qml/companion').glob('*.js')]:
        shutil.copyfile(source,OUT / source.name)
    shutil.copyfile(ROOT / 'qml/components/ThinScrollBar.qml', OUT / 'ThinScrollBar.qml')
    (OUT / 'Chip.qml').write_text('import QtQuick.Controls\nButton {}\n', encoding='utf-8')
    shutil.copyfile(Path(__file__).with_name('tst_inline.qml'), OUT / 'tst_inline.qml')
    env = os.environ.copy()
    env.update(QT_QPA_PLATFORM='offscreen', QT_QUICK_BACKEND='software', QT_QUICK_CONTROLS_STYLE='Basic',
               QT_PLUGIN_PATH=str(QT / 'plugins'), QML_IMPORT_PATH=str(QT / 'qml'),
               QT_QPA_FONTDIR=str(Path(env['WINDIR']) / 'Fonts'))
    result = subprocess.run([str(QT / 'bin/qmltestrunner.exe'), '-input', str(OUT / 'tst_inline.qml'),
                             '-import', str(OUT), '-o', str(OUT / 'results.txt') + ',txt'],
                            env=env, cwd=OUT, timeout=35, capture_output=True, text=True,
                            creationflags=subprocess.CREATE_NO_WINDOW)
    (OUT / 'stderr.log').write_text(result.stderr, encoding='utf-8')
    print((OUT / 'results.txt').read_text(encoding='utf-8'))
    if result.returncode:
        print(result.stderr)
        raise SystemExit(result.returncode)


if __name__ == '__main__':
    main()
