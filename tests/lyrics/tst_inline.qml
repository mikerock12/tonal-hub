import QtQuick
import QtTest
import LyricsHarness 1.0

Item {
    width: 850
    height: 700
    LyricsPage { id: page; anchors.fill: parent }
    SignalSpy{id:artistNavigation;target:page;signalName:"artistRequested"}
    SignalSpy{id:albumNavigation;target:page;signalName:"albumRequested"}
    ClimateDetail{id:climate;controller:App.music;parent:page}
    LyricSourcesDialog{id:sources;companionController:App.music;parent:page}
    TestCase {
        name: "InlineLyricTranslation"
        when: windowShown
        function test_climate_cards(){climate.open();tryCompare(climate,"visible",true);compare(climate.report.artistCount,1);compare(climate.report.themes[0].label,"rebeldia");grabImage(page).save("climate-cards.png");climate.close()}
        function test_header_icons(){
            for(const name of ["refreshLyricsButton","lyricModeSelector","lyricModeOriginal","lyricModeBilingual","lyricModeTranslation","syncLyricsButton","exportSyncButton"])verify(findChild(page,name)!==null,name)
            const artist=findChild(page,"lyricArtistLink"),album=findChild(page,"lyricAlbumLink");verify(artist!==null&&album!==null);verify(artist.navigable&&album.navigable)
            mouseClick(artist);compare(artistNavigation.count,1);compare(artistNavigation.signalArguments[0][0],"AAAAAAAAAAAAAAAAAAAAAA")
            mouseClick(album);compare(albumNavigation.count,1);compare(albumNavigation.signalArguments[0][0],"BBBBBBBBBBBBBBBBBBBBBB")
            const sync=findChild(page,"syncLyricsButton");const before=App.music.syncEnabled
            compare(sync.filled,before);mouseClick(sync);compare(App.music.syncEnabled,!before);compare(sync.filled,!before)
            mouseClick(sync);compare(App.music.syncEnabled,before)
            // Atualizar ignora o cache e pede nova tradução; o teste restaura a chave para os demais casos.
            const saved=page.requestedTranslation;const calls=App.lyrics.reloadCalls;mouseClick(findChild(page,"refreshLyricsButton"));compare(App.lyrics.reloadCalls,calls+1);compare(page.requestedTranslation,"");page.requestedTranslation=saved
        }
        // 0.18.2: fonts and effects are previewed in their menus; colors come from a 0–1000 rainbow rail with −/+.
        function test_style_dialog_previews_and_rail(){
            const dialog=findChild(page,"lyricStyleDialog");verify(dialog!==null);dialog.open();tryCompare(dialog,"opened",true)
            const root=dialog.contentItem,box=findChild(root,"lyricFontBox")
            verify(box!==null);verify(box.count>=10);const effects=findChild(root,"lyricEffectBox");verify(effects!==null);verify(effects.count>=10)
            compare(box.model.indexOf("Cursiva")>=0,true);compare(effects.model.indexOf("Vazado")>=0,true)
            const rail=findChild(root,"lyricColorRail"),plus=findChild(root,"lyricColorPlus"),minus=findChild(root,"lyricColorMinus"),value=()=>findChild(root,"lyricColorValue").text
            verify(rail!==null&&plus!==null&&minus!==null);compare(rail.from,0);compare(rail.to,1000)
            mouseClick(minus);verify(/^#[0-9A-F]{6}$/.test(App.music.lyricStyle.lyricColor))
            rail.value=0;rail.moved();compare(value(),"#FFFFFF · 0")
            mouseClick(plus);verify(App.music.lyricStyle.lyricColor!=="#FFFFFF");compare(value().indexOf("· 1")>0,true)
            rail.value=1000;rail.moved();compare(value(),"#000000 · 1000")
            rail.value=50;rail.moved();compare(value(),"#FF4040 · 50")
            rail.value=200;rail.moved();compare(value(),"#FF8000 · 200")
            rail.value=600;rail.moved();compare(value(),"#00FFFF · 600")
            rail.value=800;rail.moved();compare(value(),"#8000FF · 800")
            App.music.setLyricStyle("lyricColor","#F5F5F5");dialog.close();tryCompare(dialog,"visible",false)
        }
        function test_style_dialog_screenshots(){
            const dialog=findChild(page,"lyricStyleDialog");verify(dialog!==null);dialog.open();tryCompare(dialog,"opened",true);wait(150)
            grabImage(dialog.contentItem).save("style-dialog-0182.png")
            const fonts=findChild(dialog.contentItem,"lyricFontBox");fonts.popup.open();tryCompare(fonts.popup,"opened",true);wait(250)
            grabImage(page).save("style-fonts-0182.png");fonts.popup.close()
            const effects=findChild(dialog.contentItem,"lyricEffectBox");App.music.setLyricStyle("lyricOutlineColor","#00C9FF");effects.popup.open();tryCompare(effects.popup,"opened",true);wait(250)
            grabImage(page).save("style-effects-0182.png");effects.popup.close();dialog.close()
        }
        function test_manual_sync_toggle(){App.music.alignLyrics(1,15000);compare(App.music.syncOffset,-14000);App.music.syncEnabled=false;compare(App.music.lineAt(15000),-1);App.music.syncEnabled=true}
        function test_fullscreen_styles_and_controls() {
            const savedBusy=App.music.busy
            const full=findChild(page,"lyricsFullscreenWindow")
            verify(full!==null)
            full.present()
            tryCompare(full,"visibility",5) // QWindow::FullScreen
            const controls=findChild(full,"lyricsFullscreenControls")
            verify(controls!==null)
            verify(!controls.visible)
            App.music.setLyricStyle("lyricFont","Mono")
            App.music.setLyricStyle("translationColor","#FFBBD9")
            compare(full.style.lyricFont,"Mono")
            compare(full.style.translationColor,"#FFBBD9")
            App.music.background="Estrelas"
            wait(3700)
            compare(controls.visible,false)
            const refresh=findChild(full,"fullscreenRefreshLyrics")
            verify(refresh!==null)
            full.reveal();let calls=App.lyrics.reloadCalls
            App.music.busy=false;mouseClick(refresh);compare(App.lyrics.reloadCalls,calls+1)
            App.music.busy=true;verify(!refresh.enabled);App.music.busy=false
            controls.visible=false
            const offset=App.music.syncOffset
            const verse=full.verseItem(0)
            verify(verse!==null)
            mouseClick(verse,verse.width/2,verse.height/2) // hidden: reveal only
            compare(controls.visible,true)
            compare(App.music.syncOffset,offset)
            mouseClick(verse,verse.width/2,verse.height/2) // visible: align, then hide
            compare(App.music.syncOffset,-full.position)
            compare(controls.visible,false)
            mouseClick(verse,verse.width/2,verse.height/2) // hidden again: reveal without changing alignment
            compare(controls.visible,true)
            compare(App.music.syncOffset,-full.position)
            grabImage(full.contentItem).save("fullscreen-refresh-0151.png")
            full.close()
            tryCompare(full,"visible",false)
            App.music.busy=savedBusy
        }
        // 0.25.0: nenhuma chave; fontes com estado real do teste, links externos e importação.
        function test_translation_sources_dialog(){
            sources.open();tryCompare(sources,"opened",true)
            compare(findChild(sources.contentItem,"translationKey_openai"),null)
            compare(findChild(sources.contentItem,"translationModel_openai"),null)
            verify(findChild(sources.contentItem,"lyricSource_unison")!==null)
            compare(findChild(sources.contentItem,"lyricSource_utanet"),null) // externa: só link, sem interruptor
            compare(findChild(sources.contentItem,"sourceStatus_lrclib").text,"Ligada")
            const test=findChild(sources.footer,"testLyricSources");verify(test!==null);test.clicked()
            tryCompare(findChild(sources.contentItem,"sourceStatus_lrclib"),"text","Encontrou a letra • 0,6 s")
            compare(findChild(sources.contentItem,"sourceStatus_unison").text,"Sem esta letra • 0,4 s")
            compare(findChild(sources.contentItem,"sourceStatus_mymemory").text,"Cota do dia esgotada")
            verify(findChild(sources.contentItem,"referenceLink_utanet")!==null)
            const mm=findChild(sources.contentItem,"translationEnabled_mymemory");verify(mm!==null);mm.toggle();mm.toggled()
            tryCompare(App.music.translationProviders[0],"enabled",false)
            verify(findChild(sources.footer,"importLyricsFile")!==null&&findChild(sources.footer,"closeLyricSources")!==null)
            grabImage(sources.contentItem).save("translation-sources-0250.png")
            App.music.setTranslationProvider("mymemory",true);App.music.sourceTestResults=[]
            sources.close();tryCompare(sources,"visible",false)
        }
        // 0.24.0: três modos no próprio painel. Trocar o modo não refaz a busca nem a tradução já pronta.
        function test_translation_modes_and_track_change() {
            const original = findChild(page, "lyricModeOriginal")
            const bilingual = findChild(page, "lyricModeBilingual")
            const only = findChild(page, "lyricModeTranslation")
            verify(original !== null && bilingual !== null && only !== null)
            compare(App.music.lyricViewMode, "bilingual")
            tryCompare(App.music, "lastLanguage", "auto")
            compare(App.music.translateCalls, 1)
            compare(App.music.displayedProvider, "lrclib") // a fonte da letra vai junto para a política de direitos
            compare(App.music.lines[0].text, "Hello world")
            compare(App.music.lines.length, 3) // blank verse must not shift the translation
            verify(page.translationMatches)
            verify(bilingual.active)
            App.music.lines = [{time:-1,text:"Hello world",translation:"Olá mundo",only:"Olá mundo",block:0},
                               {time:-1,text:"",block:1}, {time:-1,text:"A synthetic verse",translation:"Um verso sintético",only:"Um verso sintético",block:2}]
            // 0.25.0: cota do MyMemory esgotada -> Google Tradutor, com aviso no painel.
            App.music.translationInfo = ({status:"ready",kind:"google",kindLabel:"Tradução automática (Google Tradutor)",providerLabel:"Google Tradutor",completeness:1,
                                          notice:"Cota diária gratuita do MyMemory esgotada: tradução feita pelo Google Tradutor até a cota renovar."})
            App.music.busy = false
            tryCompare(page, "hasTranslation", true)
            const translated = findChild(page, "lyricTranslationLine")
            const main = findChild(page, "lyricMainLine")
            verify(translated !== null && main !== null)
            tryCompare(translated, "text", "Olá mundo")
            verify(translated.visible)
            const source = findChild(page, "translationSourceLabel")
            const sourcesToggle = findChild(page, "lyricSourcesToggle")
            verify(source !== null && sourcesToggle !== null)
            verify(!source.visible)
            mouseClick(sourcesToggle)
            verify(source.visible)
            verify(source.text.indexOf("Google Tradutor") >= 0)
            verify(source.text.indexOf("Cota diária gratuita do MyMemory esgotada") >= 0)
            grabImage(page).save("mode-bilingual-0250.png")
            mouseClick(sourcesToggle)
            verify(!source.visible)
            const callsBefore = App.music.translateCalls, fetchBefore = App.music.fetchCalls, reloadBefore = App.lyrics.reloadCalls
            const playing = App.player.isPlaying, position = App.player.positionMs
            mouseClick(original)
            compare(App.music.lyricViewMode, "original")
            tryCompare(translated, "visible", false)
            compare(main.text, "Hello world")
            grabImage(page).save("mode-original-0240.png")
            mouseClick(only)
            compare(App.music.lyricViewMode, "translation_only")
            tryCompare(main, "text", "Olá mundo")
            compare(translated.visible, false)
            grabImage(page).save("mode-translation-0240.png")
            mouseClick(bilingual)
            tryCompare(translated, "visible", true)
            compare(main.text, "Hello world")
            // Trocar o modo só muda a exibição.
            compare(App.music.translateCalls, callsBefore)
            compare(App.music.fetchCalls, fetchBefore)
            compare(App.lyrics.reloadCalls, reloadBefore)
            compare(App.player.isPlaying, playing)
            compare(App.player.positionMs, position)
            // Bloco N:1: no só tradução a linha interna some e o destaque fica no início do bloco.
            App.lyrics.lines = [{time:0,text:"one"},{time:1000,text:"two"},{time:2000,text:"three"}]
            App.music.lines = [{time:0,text:"one",only:"um dois",block:0},{time:1000,text:"two",translation:"um dois",continuation:true,block:0},{time:2000,text:"three",translation:"três",only:"três",block:2}]
            tryCompare(page, "translationMatches", true)
            App.music.lyricViewMode = "translation_only"
            page.current = 1
            compare(page.shownCurrent, 0)
            App.music.lyricViewMode = "bilingual"
            compare(page.shownCurrent, 1)
            // Escolher a fonte da tradução refaz só a tradução.
            const picker = findChild(page, "translationSourcePicker")
            verify(picker !== null && picker.visible)
            compare(picker.count, 3) // automática (MyMemory -> Google) + MyMemory + Google
            picker.currentIndex = 2; picker.activated(2)
            compare(App.music.manualTranslationProvider, "google_web")
            compare(App.music.translateWithCalls[App.music.translateWithCalls.length-1], "google_web")
            App.music.manualTranslationProvider = ""
            // Replacing the original version or changing tracks must hide stale translations.
            App.lyrics.lines = [{time:-1,text:"Another recording"}]
            tryCompare(page, "hasTranslation", false)
            App.lyrics.lines = [{time:-1,text:"Hello world"},{time:-1,text:""},{time:-1,text:"A synthetic verse"}]
            App.music.lines = [{time:-1,text:"Hello world",translation:"Olá mundo"},{time:-1,text:""},{time:-1,text:"A synthetic verse",translation:"Um verso sintético"}]
            tryCompare(page, "hasTranslation", true)
            App.player.trackUri = "spotify:track:next"
            App.player.trackChanged()
            tryCompare(page, "hasTranslation", false)
            App.lyrics.status = Lyrics.Loading
            App.lyrics.lines = []
            App.lyrics.changed()
            App.music.current = ({uri:"spotify:track:next"})
            const callsNext = App.music.translateCalls
            App.lyrics.lines = [{time:0,text:"Next synthetic song"}]
            App.lyrics.status = Lyrics.Synced
            App.lyrics.changed()
            tryCompare(App.music, "translateCalls", callsNext + 1)
            compare(App.music.lines[0].text, "Next synthetic song")
            // No modo original nada é enviado para tradução.
            App.music.lyricViewMode = "original"
            App.player.trackUri = "spotify:track:third"; App.music.current = ({uri:"spotify:track:third"})
            const callsOriginal = App.music.translateCalls
            App.lyrics.lines = [{time:0,text:"Third synthetic song"}]
            App.lyrics.changed()
            wait(100)
            compare(App.music.translateCalls, callsOriginal)
            App.music.lyricViewMode = "bilingual"
        }
    }
}
