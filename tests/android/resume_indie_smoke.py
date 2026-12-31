"""0.29.0: IndieTonal reopened after being closed continues a public recording at the saved point with its queue. Synthetic AVD, public audio."""
import json,re,sys,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tests/playlist'))
import android_ui as ui
OUT=ROOT/'out/android/resume-indie-0290';OUT.mkdir(parents=True,exist_ok=True)
FILE='files/playback-memory-indie.json';SHOW='ajc02607_l7-1989-09-14'
def own(command):return ui.adb('shell','run-as '+ui.PKG+" sh -c '"+command+"'")
def saved():return json.loads(own('cat '+FILE))
def start():ui.adb('shell','am','start','-W','-n',ui.PKG+'/app.tonal.android.IndieActivity');time.sleep(5)
def control(*names):
    for n in ui.dump():
        if n.get('content-desc','') in names:return n
def position():
    """Clock shown by the player: "Reproduzindo • 1:05 • reserva …"."""
    text=' '.join(n.get('text','') for n in ui.dump() if 'reserva' in n.get('text',''))
    found=re.search(r'• (\d+):(\d\d) •',text);return (int(found[1])*60+int(found[2]))*1000 if found and 'Reproduzindo' in text else -1
def play_until(minimum):
    ui.tap(control('Reproduzir'))
    for _ in range(60):
        time.sleep(1.5);now=position()
        if now>=minimum+3000:return now  # advancing, not just buffering
    raise AssertionError(position())
def main():
    assert ui.adb('shell','getprop','ro.kernel.qemu').strip()=='1' and 'Tonal_Local_20261015' in ui.adb('emu','avd','name')
    ui.adb('shell','am','force-stop',ui.PKG)
    ui.adb('shell','pm','grant',ui.PKG,'android.permission.POST_NOTIFICATIONS')
    queue=[{'provider':'Aadam Jacobs','id':f'{SHOW}/{n}','title':f'Public {n}','artist':'L7','playable':True,'durationMs':180000,
        'stream':f'https://archive.org/download/{SHOW}/L7_1989-09-14t0{n}.mp3'} for n in range(1,5)]
    memory={'schemaVersion':1,'app':'indie','mode':'indie','savedAtMs':int(time.time()*1000),'positionMs':60000,'queueIndex':1,'current':queue[1],'queue':queue}
    local=OUT/'memory.json';local.write_text(json.dumps(memory),encoding='utf-8')
    ui.adb('push',str(local),'/data/local/tmp/tonal-indie.json');ui.adb('shell','chmod','644','/data/local/tmp/tonal-indie.json');own('cp /data/local/tmp/tonal-indie.json '+FILE)
    checks={}
    try:
        start();ui.wait_for('Pronto para continuar • 1:00');assert control('Reproduzir') is not None,'the app opens paused';first=play_until(60000);assert first<100000,first
        checks['first_play_position_ms']=first;time.sleep(12)
        ui.adb('shell','input','keyevent','3');time.sleep(2);ui.adb('shell','am','force-stop',ui.PKG);kept=saved()
        assert len(kept['queue'])==4 and kept['queueIndex']==1 and kept['positionMs']>62000,{k:v for k,v in kept.items() if k!='queue'}
        checks['saved_after_kill_ms']=kept['positionMs'];start();again=play_until(kept['positionMs']);assert again<kept['positionMs']+40000,again
        checks['second_play_position_ms']=again
        report={'passed':True,'checks':checks,'queue':4,'public_audio':True,'physicalPhone':False}
        (OUT/'result.json').write_text(json.dumps(report,indent=2),encoding='utf-8');print(json.dumps(report))
    finally:ui.adb('shell','am','force-stop',ui.PKG);own('rm -f '+FILE);ui.adb('shell','rm','-f','/data/local/tmp/tonal-indie.json')
if __name__=='__main__':main()
