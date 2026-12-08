"""Render the real Christmas components and check how they follow playback.

Run tests/mix/run_ui.py first to prepare the account-free QML module. Art is synthetic
and nothing here exercises Spotify or a physical audio device.
"""
import os
import subprocess
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'out/christmas-ui'
OUT.mkdir(parents=True, exist_ok=True)

art = Image.new('RGB', (600, 600))
draw = ImageDraw.Draw(art)
for y in range(600):
    draw.line((0, y, 600, y), fill=(30 + y // 5, 60 + y // 12, 130 - y // 8))
draw.ellipse((90, 90, 330, 330), fill='#e5bb48')
draw.ellipse((330, 170, 520, 360), fill='#c8483f')
draw.ellipse((150, 320, 430, 590), fill='#4a9f97')
draw.text((30, 20), 'SYNTHETIC ART', fill='#fff4e9')
art.save(OUT / 'cover.png')

(OUT / 'tst_christmas.qml').write_text('''import QtQuick
import QtQuick.Controls
import QtTest
import MixHarness 1.0
import "../mix-ui"
Pane {
 id:root;width:1110;height:900;padding:0
 background:Rectangle{color:"#0c1f18"}
 property bool playing:false
 RightPanel{id:nowPanel;x:760;y:0;width:340;height:640}
 Rectangle{id:card;x:40;y:30;width:680;height:840;radius:24;color:"#11291f"
  Item{id:box;x:40;y:40;width:600;height:600
   ChristmasGarland{id:back;plane:"back";anchors.centerIn:parent;coverWidth:600;coverHeight:600;playing:root.playing}
   Image{id:art;anchors.fill:parent;source:"cover.png"}
   ChristmasGarland{id:front;plane:"front";anchors.centerIn:parent;coverWidth:600;coverHeight:600;playing:root.playing}
   ChristmasSanta{id:santa;width:600*.46;height:width;x:600-width+5;y:600-height+4;musicPlaying:root.playing}
  }
  Cover{id:album;x:0;y:0;width:180;height:180;opacity:.01;source:"cover.png"}
  SeekBar{id:seek;x:40;y:680;width:600;value:.25;showThumb:true;playing:root.playing}
  Label{x:40;y:760;text:"Natal 0.15.9 · dados sintéticos";color:"#efe6c8";font.pixelSize:20}
 }
 QtObject{
  id:fakeLiving
  property var director:({santaPose:"dance-a",poked:false,santaTempo:1.0})
  property var settings:({santaEnabled:true})
  property string effectiveProfile:"balanced"
  property var calls:[]
  function pokeSanta(pose,ms){calls.push({pose:pose,ms:ms});director={santaPose:pose,poked:true,santaTempo:director.santaTempo}}
 }
 ChristmasSanta{id:touchSanta;objectName:"touchSanta";x:800;y:660;width:220;height:220;musicPlaying:root.playing;living:fakeLiving}
 TestCase{
  name:"ChristmasVisual";when:windowShown
  function lamps(surface){let found=[];for(let i=0;i<surface.children.length;i++)if(surface.children[i].hasOwnProperty("lit"))found.push(surface.children[i]);return found}
  function test_lights_follow_the_star(){
   Theme.setTheme("natal");wait(150)
   const surface=findChild(seek,"christmasSurface");verify(surface!==null&&surface.visible)
   const all=lamps(surface);verify(all.length>=12)
   const lit=()=>all.filter(l=>l.lit).length
   seek.value=0;wait(30);compare(lit(),0)
   seek.value=.5;wait(30);const half=lit();verify(half>=Math.floor(all.length/2)-1&&half<=Math.ceil(all.length/2)+1)
   seek.value=1;wait(30);compare(lit(),all.length)
   seek.value=.25;wait(450);verify(lit()<all.length/2+1);verify(all[all.length-1].level<.02,"seeking back switches bulbs off")
   wait(800);grabImage(root).save("stage-seek-25.png")
   seek.value=.75;wait(100);grabImage(seek).save("seek-igniting.png");wait(800);grabImage(root).save("stage-seek-75.png")
  }
  function test_santa_runs_only_with_music(){
   tryVerify(()=>santa.status===AnimatedImage.Ready,6000);compare(santa.frameCount,81)
   root.playing=false;wait(120);const held=santa.currentFrame;wait(300);compare(santa.currentFrame,held)
   root.playing=true;tryVerify(()=>santa.currentFrame!==held,2000)
   verify(front.animationRunning&&back.animationRunning)
   const before=front.phase;wait(300);verify(front.phase>before)
   let wrapped=false,last=santa.currentFrame
   for(let i=0;i<90&&!wrapped;i++){wait(50);if(santa.currentFrame<last)wrapped=true;last=santa.currentFrame}
   verify(wrapped,"loop must return to its first frame")
   root.playing=false;wait(120);const paused=santa.currentFrame;const phase=front.phase;wait(300);compare(santa.currentFrame,paused);compare(front.phase,phase);verify(!front.animationRunning)
  }
  function test_now_playing_panel_has_the_scene(){
   Theme.setTheme("natal");Nav.rightPanel="nowplaying";App.player.hasTrack=true;App.player.isPlaying=true;App.player.coverUrlLarge=Qt.resolvedUrl("cover.png");wait(400)
   const santa=findChild(nowPanel,"nowSanta");verify(santa!==null,"Tocando agora needs Santa");tryVerify(()=>santa.visible&&santa.status===AnimatedImage.Ready,5000);compare(santa.frameCount,81)
   const baked=findChild(findChild(nowPanel,"nowGarlandFront"),"garlandImage");tryVerify(()=>baked.status===Image.Ready,5000)
   const first=santa.currentFrame;tryVerify(()=>santa.currentFrame!==first,2000)
   grabImage(nowPanel).save("now-playing.png")
   App.player.isPlaying=false;wait(150);const held=santa.currentFrame;wait(300);compare(santa.currentFrame,held)
   Nav.rightPanel=""
  }
  function test_star_spins_and_shifts_gold_to_silver(){
   Theme.setTheme("natal");seek.value=.4;wait(120)
   const surface=findChild(seek,"christmasSurface");const star=findChild(surface,"seekStar");verify(star!==null&&star.visible)
   root.playing=false;wait(80);surface.phase=0;compare(star.silver,0);compare(star.spin,0)
   wait(120);grabImage(seek).save("seek-star-gold.png")
   surface.phase=3.5;fuzzyCompare(star.silver,1,.001);verify(star.spin>60);wait(120);grabImage(seek).save("seek-star-silver.png")
   const held=surface.phase;wait(350);compare(surface.phase,held,"paused: no clock, star keeps colour and angle")
   surface.phase=0;root.playing=true;tryVerify(()=>star.spin>4&&star.silver>0,3000,"playing: the star turns and starts to change colour")
   root.playing=false;wait(120);const still=star.spin;wait(300);compare(star.spin,still)
  }
  function test_album_covers_stay_still(){
   Theme.setTheme("natal");wait(100)
   const effects=findChild(album,"coverEffects");verify(effects.visible);verify(!effects.animationRunning,"album covers run no clock")
   const before=effects.phase;wait(250);compare(effects.phase,before)
   verify(findChild(album,"christmasSanta")===null,"Santa belongs to the song page only")
   grabImage(album).save("album-cover.png")
  }
  function test_cover_layers_are_on_both_sides(){
   for(const side of [front,back]){const baked=findChild(side,"garlandImage");tryVerify(()=>baked.status===Image.Ready,5000);verify(baked.sourceSize.width>=1024)}
   front.phase=.4;back.phase=.4;wait(120);grabImage(box).save("layers.png")
   art.visible=false;wait(80);grabImage(box).save("without-cover.png");art.visible=true
   front.visible=false;santa.visible=false;wait(80);grabImage(box).save("back-only.png");front.visible=true;santa.visible=true
  }
  function test_santa_multi_clip_poses(){
   Theme.setTheme("natal");wait(80)
   const poses=["idle","sway","dance-b","accent","handoff","skip-turn","farewell","beer","guitar","sing","tickle"]
   for(const pose of poses){
    santa.poseOverride=pose
    tryVerify(()=>santa.status===AnimatedImage.Ready&&santa.frameCount>=16&&santa.frameCount<81,6000)
    if(pose==="idle"){wait(60);grabImage(santa).save("santa-idle.png")}
    if(pose==="accent"){wait(60);grabImage(santa).save("santa-accent.png")}
   }
   santa.poseOverride=""
   tryVerify(()=>santa.status===AnimatedImage.Ready&&santa.frameCount===81,6000)
   compare(santa.frameCount,81)
  }
  function test_santa_touch_tempo_and_tickle(){
   Theme.setTheme("natal");root.playing=true;wait(80)
   tryVerify(()=>touchSanta.status===AnimatedImage.Ready&&touchSanta.frameCount===81,6000)
   // Dance clips follow the tempo the engine measured.
   fakeLiving.director={santaPose:"dance-b",poked:false,santaTempo:1.3}
   tryVerify(()=>touchSanta.status===AnimatedImage.Ready&&touchSanta.frameCount===20,6000)
   compare(touchSanta.front.speed,1.3);compare(String(touchSanta.back.source),"")
   fakeLiving.director={santaPose:"beer",poked:false,santaTempo:1.3}
   tryVerify(()=>touchSanta.status===AnimatedImage.Ready&&touchSanta.frameCount===20&&String(touchSanta.front.source).indexOf("santa_beer")>=0,6000)
   compare(touchSanta.front.speed,1.0)
   // Taps pick reactions with the length of their clip; quick repeats end in a tickle.
   const allowed={"farewell":1710,"beer":1700,"guitar":1600,"sing":1700,"accent":1440,"tickle":2520}
   fakeLiving.calls=[]
   for(let i=0;i<14;i++){mouseClick(touchSanta,110,120);wait(60)}
   compare(fakeLiving.calls.length,14)
   let tickles=0
   for(const c of fakeLiving.calls){verify(allowed.hasOwnProperty(c.pose),"unexpected reaction "+c.pose);compare(c.ms,allowed[c.pose]);if(c.pose==="tickle")tickles++}
   verify(tickles>=1,"repeated taps tickle Santa")
   fakeLiving.calls=[];touchSanta.lastTapMs=0;touchSanta.react("tickle");fakeLiving.director={santaPose:"tickle",poked:true,santaTempo:1.0}
   const balloon=findChild(touchSanta,"santaBalloon");tryVerify(()=>balloon.opacity>.95,2000)
   tryVerify(()=>touchSanta.status===AnimatedImage.Ready&&touchSanta.frameCount===18,6000)
   wait(120);grabImage(root).save("santa-tickle-stage.png")
   tryVerify(()=>balloon.opacity<.01,4000)
   fakeLiving.director={santaPose:"dance-a",poked:false,santaTempo:1.0};root.playing=false
  }
 }
}
''', encoding='utf-8')

qt = Path(os.environ.get('QTDIR', ROOT / 'out/tools/Qt/6.8.3/msvc2022_64'))
env = dict(os.environ, PATH=str(qt / 'bin') + os.pathsep + os.environ.get('PATH', ''), QT_QPA_PLATFORM='offscreen',
           QT_PLUGIN_PATH=str(qt / 'plugins'), QML_IMPORT_PATH=str(ROOT / 'out/mix-ui'),
           QT_QPA_FONTDIR=str(Path(os.environ['WINDIR']) / 'Fonts'))
result = subprocess.run([str(qt / 'bin/qmltestrunner.exe'), '-input', str(OUT / 'tst_christmas.qml'),
                         '-o', str(OUT / 'results.txt') + ',txt'], cwd=OUT, env=env, capture_output=True, text=True,
                        timeout=90, creationflags=subprocess.CREATE_NO_WINDOW)
print((OUT / 'results.txt').read_text(encoding='utf-8'))
if result.returncode:
    print(result.stderr[-3000:])
    raise SystemExit(result.returncode)

early = Image.open(OUT / 'stage-seek-25.png').convert('RGB')
late = Image.open(OUT / 'stage-seek-75.png').convert('RGB')
assert ImageChops.difference(early, late).getbbox(), 'Moving the star must change the string'
back = Image.open(OUT / 'back-only.png').convert('RGB')
layers = Image.open(OUT / 'layers.png').convert('RGB')
assert ImageChops.difference(back, layers).getbbox(), 'The front garland must cross the cover'
santa_idle = Image.open(OUT / 'santa-idle.png').convert('RGB')
santa_accent = Image.open(OUT / 'santa-accent.png').convert('RGB')
assert ImageChops.difference(santa_idle, santa_accent).getbbox(), 'Distinct Santa pose clips must render differently'
gold = Image.open(OUT / 'seek-star-gold.png').convert('RGB')
silver = Image.open(OUT / 'seek-star-silver.png').convert('RGB')
assert ImageChops.difference(gold, silver).getbbox(), 'The seek star must change between gold and silver'
print('CHRISTMAS_VISUAL_PASS: lights follow the star, the star turns gold/silver, Santa follows playback, multi-pose clips switch, layers on both sides of the cover')
