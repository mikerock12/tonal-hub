"""0.27.0: Text to Tonalify search log saved through the real system picker, synthetic AVD only."""
from pathlib import Path
import json,sys,time
import xml.etree.ElementTree as ET
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tests/playlist'))
import android_ui as ui
OUT=ROOT/'out/android/text-log-0270';OUT.mkdir(parents=True,exist_ok=True)

def find(text):
    """Scroll the review until the control is visible."""
    for _ in range(8):
        for node in nodes():
            if text in node.get('text','') and node.get('enabled')=='true':return node
        ui.adb('shell','input','swipe','400','1000','400','600','350');time.sleep(.35)
    raise AssertionError('Missing: '+text)
def nodes():
    """The picker can keep UIAutomator busy for a moment; a missing dump is retried, not a failure."""
    for _ in range(15):
        try:return ui.dump()
        except (RuntimeError,ET.ParseError):time.sleep(1)
    raise AssertionError('UI hierarchy unavailable')
def save_button():
    for _ in range(12):
        found=[n for n in nodes() if n.get('text','').upper() in ('SAVE','SALVAR') and n.get('enabled')=='true']
        if found:return found[-1]
        time.sleep(1)
    raise AssertionError('system picker without Save')
def logs():
    # The picker opens in the last used folder; look in both usual places.
    out=ui.adb('shell','find','/sdcard/Download','/sdcard/Documents','-name','log-busca*')
    return [line.strip() for line in out.splitlines() if line.strip()]
def main():
    assert ui.adb('shell','getprop','ro.kernel.qemu').strip()=='1' and 'Tonal_Local_20261015' in ui.adb('emu','avd','name')
    package=ui.PKG;checks=[]
    for old in logs():ui.adb('shell',"rm -f '"+old+"'")
    ui.adb('logcat','-c')
    try:
        for app in (package,'com.google.android.documentsui'):ui.adb('shell','am','force-stop',app)
        ui.adb('shell','am','start','-W','-n',package+'/app.tonal.android.MainActivity','--ez','openTextPlaylist','true','--ez','textPlaylistFixture','true','--ez','textPlaylistMissing','true','--ez','textPlaylistMany','true','--ez','textPlaylistUncertain','true')
        ui.wait_for('Interpretar e buscar');ui.click('Interpretar e buscar');ui.wait_for('Revisão pronta',timeout=45)
        # Cancelling the picker leaves the review as it was and writes nothing.
        ui.tap(find('Baixar log da busca'));save_button();(OUT/'picker.png').write_bytes(ui.adb('exec-out','screencap','-p',binary=True))
        ui.adb('shell','input','keyevent','4');time.sleep(1)
        if not any('Baixar log da busca' in n.get('text','') for n in nodes()):ui.adb('shell','input','keyevent','4');time.sleep(1)
        find('Baixar log da busca');assert not logs(),logs();checks.append('cancel_keeps_review_and_writes_nothing')
        ui.tap(find('Baixar log da busca'));ui.tap(save_button());time.sleep(2.5)
        saved=logs();assert len(saved)==1,saved
        raw=ui.adb('exec-out','cat',saved[0],binary=True);text=raw.decode('utf-8');(OUT/'log.txt').write_bytes(raw)
        assert saved[0].endswith('.txt') and text.startswith('TEXT TO TONALIFY - LOG DA BUSCA\r\n'),saved
        checks.append('file_written_by_system_picker')
        assert '(Android)' in text and '=== PARA TROCAR OU REVISAR (2) ===' in text and 'L7 - Shove' in text and '   Motivo: ' in text and 'O que foi consultado:' in text and 'sem registro' not in text,text[:3000]
        checks.append('missing_songs_reasons_and_queries')
        assert '=== ENCONTRADAS E SELECIONADAS (' in text and package not in text and 'token' not in text.lower()
        find('Baixar log da busca');checks.append('review_still_open')
        (OUT/'review.png').write_bytes(ui.adb('exec-out','screencap','-p',binary=True))
        assert 'FATAL EXCEPTION' not in ui.adb('logcat','-d','-s','AndroidRuntime:E');checks.append('no_fatal_exception')
        report={'passed':True,'checks':checks,'file':saved[0],'bytes':len(raw),'synthetic':True,'realSpotifyWrites':0,'physicalPhone':False}
        (OUT/'result.json').write_text(json.dumps(report,indent=2,ensure_ascii=False),encoding='utf-8');print(json.dumps(report,ensure_ascii=False))
    except Exception as error:
        (OUT/'result.json').write_text(json.dumps({'passed':False,'checks':checks,'error':str(error)},indent=2),encoding='utf-8');raise
    finally:ui.adb('shell','am','force-stop',package)
if __name__=='__main__':main()
