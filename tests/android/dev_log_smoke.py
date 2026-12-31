"""0.29.0: Logs dev on both apps, saved through the real system picker. Synthetic AVD only."""
from pathlib import Path
import json,re,sys,time
ROOT=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(ROOT/'tests/playlist'),str(ROOT/'tests/android')]
import android_ui as ui
from text_log_smoke import nodes,save_button
OUT=ROOT/'out/android/dev-log-0290';OUT.mkdir(parents=True,exist_ok=True)

def find(text,exact=False):
    for _ in range(10):
        for node in nodes():
            if (node.get('text','')==text if exact else text in node.get('text','')) and node.get('enabled')=='true':return node
        ui.adb('shell','input','swipe','400','1000','400','700','350');time.sleep(.35)
    raise AssertionError('Missing: '+text)
def files():
    out=ui.adb('shell','find','/sdcard/Download','/sdcard/Documents','-name','log-dev*')
    return [line.strip() for line in out.splitlines() if line.strip()]
def shot(name):(OUT/name).write_bytes(ui.adb('exec-out','screencap','-p',binary=True))
def open_log(app):
    if app=='indie':
        settings=[n for n in nodes() if 'onfigura' in (n.get('text','')+n.get('content-desc',''))]
        assert settings,'settings button';ui.tap(settings[0])
    else:
        account=[n for n in nodes() if n.get('content-desc','') in ('Conta e configurações','Conta','Menu') or n.get('content-desc','').startswith('Conta')]
        assert account,'account button';ui.tap(account[0])
    time.sleep(1);ui.tap(find('Logs dev',True));time.sleep(1.5)
def main():
    assert ui.adb('shell','getprop','ro.kernel.qemu').strip()=='1' and 'Tonal_Local_20261015' in ui.adb('emu','avd','name')
    package=ui.PKG;checks=[]
    for old in files():ui.adb('shell',"rm -f '"+old+"'")
    ui.adb('logcat','-c')
    try:
        for app,activity in (('tonalify','MainActivity'),('indie','IndieActivity')):
            ui.adb('shell','am','force-stop',package);ui.adb('shell','am','force-stop','com.google.android.documentsui')
            ui.adb('shell','am','start','-W','-n',package+'/app.tonal.android.'+activity);time.sleep(5)
            open_log(app)
            head=[n.get('text','') for n in nodes()]
            assert any(t.startswith('Tudo bem') or 'erro' in t or 'aviso' in t for t in head),head
            shot(app+'.png');checks.append(app+'_headline_and_events')
            before=set(files());ui.tap(find('Exportar log…'));ui.tap(save_button());time.sleep(3)
            new=[f for f in files() if f not in before];assert len(new)==1,new
            raw=ui.adb('exec-out',"cat '"+new[0]+"'",binary=True);text=raw.decode('utf-8-sig');(OUT/(app+'.txt')).write_bytes(raw)
            assert 'TODOS OS EVENTOS\r\n' in text and 'Android' in text and 'Tela aberta' in text,text[:1500]
            assert not re.search(r'[\w.]+@[\w.]+|https?://|Bearer ',text) and package not in text
            checks.append(app+'_file_written_by_system_picker')
        own=ui.adb('shell','run-as',package,'ls','files/logs-dev/tonalify','files/logs-dev/indie')
        assert own.count('system.log')>=2,own;checks.append('one_journal_per_process')
        assert 'FATAL EXCEPTION' not in ui.adb('logcat','-d','-s','AndroidRuntime:E');checks.append('no_fatal_exception')
        report={'passed':True,'checks':checks,'synthetic':True,'physicalPhone':False}
        (OUT/'result.json').write_text(json.dumps(report,indent=2),encoding='utf-8');print(json.dumps(report))
    except Exception as error:
        shot('failure.png')
        (OUT/'result.json').write_text(json.dumps({'passed':False,'checks':checks,'error':str(error)},indent=2),encoding='utf-8');raise
    finally:ui.adb('shell','am','force-stop',package)
if __name__=='__main__':main()
