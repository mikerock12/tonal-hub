"""0.29.0: closing and reopening Tonalify keeps the saved queue and position; a crash reaches Logs dev. Synthetic AVD only."""
from pathlib import Path
import json,sys,time
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tests/playlist'))
import android_ui as ui
OUT=ROOT/'out/android/resume-0290';OUT.mkdir(parents=True,exist_ok=True)
FILE='files/playback-memory-tonalify.json'
def track(n):
    uri='spotify:track:'+str(n).zfill(22)
    return {'provider':'Spotify','id':uri,'uri':uri,'title':f'Synthetic {n}','artist':'Synthetic Band','album':'Synthetic Album','durationMs':200000}
def own(command):return ui.adb('shell','run-as '+ui.PKG+' sh -c '+"'"+command+"'")
def saved():return json.loads(own('cat '+FILE))
def start():ui.adb('shell','am','start','-W','-n',ui.PKG+'/app.tonal.android.MainActivity','--ez','resumeFixture','true');time.sleep(5)
def main():
    assert ui.adb('shell','getprop','ro.kernel.qemu').strip()=='1' and 'Tonal_Local_20261015' in ui.adb('emu','avd','name')
    checks=[];ui.adb('shell','am','force-stop',ui.PKG)
    queue=[track(n) for n in range(1,41)]
    memory={'schemaVersion':1,'app':'tonalify','mode':'spotify','savedAtMs':int(time.time()*1000),'positionMs':91000,'queueIndex':12,'queueOrdered':True,'current':queue[12],'queue':queue}
    local=OUT/'memory.json';local.write_text(json.dumps(memory),encoding='utf-8')
    ui.adb('push',str(local),'/data/local/tmp/tonal-memory.json')
    ui.adb('shell','chmod','644','/data/local/tmp/tonal-memory.json');own('cp /data/local/tmp/tonal-memory.json '+FILE)
    try:
        for cycle in range(3):
            start();text=' '.join(n.get('text','') for n in ui.dump());assert 'Synthetic 13' in text,text[:600]
            if cycle==0:(OUT/'restored.png').write_bytes(ui.adb('exec-out','screencap','-p',binary=True))
            ui.adb('shell','input','keyevent','3');time.sleep(2)
            now=saved();assert len(now['queue'])==40 and now['queueIndex']==12 and now['positionMs']==91000 and now['current']['uri']==queue[12]['uri'],{k:v for k,v in now.items() if k!='queue'}
            ui.adb('shell','am','force-stop',ui.PKG)
        checks.append('three_reopens_keep_40_songs_index_and_position')
        start();ui.adb('shell','am','crash',ui.PKG);time.sleep(3)
        ui.adb('shell','am','force-stop',ui.PKG);start()
        log=own('cat files/logs-dev/tonalify/system.log');assert 'QUEDA [queda] O app caiu em main' in log,log[-1500:]
        now=saved();assert len(now['queue'])==40 and now['positionMs']==91000
        checks.append('crash_logged_and_queue_kept')
        report={'passed':True,'checks':checks,'synthetic':True,'spotifyPlayback':False,'physicalPhone':False}
        (OUT/'result.json').write_text(json.dumps(report,indent=2),encoding='utf-8');print(json.dumps(report))
    finally:ui.adb('shell','am','force-stop',ui.PKG);own('rm -f '+FILE);ui.adb('shell','rm','-f','/data/local/tmp/tonal-memory.json')
if __name__=='__main__':main()
