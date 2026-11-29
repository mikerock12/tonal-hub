package app.tonal.android;

import android.app.Activity;
import android.app.Instrumentation;
import android.app.UiAutomation;
import android.content.Intent;
import android.os.SystemClock;
import android.view.accessibility.AccessibilityNodeInfo;
import java.util.Locale;
import org.json.JSONArray;
import org.json.JSONObject;

final class RepertoireUiTests {
    static AccessibilityNodeInfo find(UiAutomation automation,String text,long timeout){
        long end=SystemClock.uptimeMillis()+timeout;
        while(SystemClock.uptimeMillis()<end){
            AccessibilityNodeInfo root=automation.getRootInActiveWindow();
            if(root!=null){
                for(AccessibilityNodeInfo node:root.findAccessibilityNodeInfosByText(text)){
                    if(node.getText()!=null&&node.getText().toString().toLowerCase(Locale.ROOT)
                            .contains(text.toLowerCase(Locale.ROOT)))return node;
                }
            }
            SystemClock.sleep(100);
        }
        throw new AssertionError("Missing UI label: "+text);
    }

    static String run(Instrumentation test)throws Exception{
        Activity activity=test.startActivitySync(new Intent(test.getTargetContext(),MainActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        UiAutomation automation=test.getUiAutomation();
        test.runOnMainSync(()->{
            try{
                MusicStore store=MusicStore.get(activity);
                JSONObject song=new JSONObject().put("provider","Fixture").put("id","repertoire-ui-v4")
                        .put("title","Faixa de validação do resumo").put("artist","Artista sintético")
                        .put("album","Álbum sintético").put("genre","Grunge");
                store.remember(song);
                JSONArray events=MusicStore.array(store.data,"events");
                events.put(new JSONObject().put("session","repertoire-ui-v4").put("key",MusicStore.key(song))
                        .put("at",System.currentTimeMillis()).put("ms",3600000).put("play",true));
                MusicStore.put(store.data,"events",events);
                store.stories().resetSummary();
                MusicPanel screen=new MusicPanel(activity,null,rows->{},artist->{});
                var open=MusicPanel.class.getDeclaredMethod("climateDetails");
                open.setAccessible(true);
                open.invoke(screen);
            }catch(Exception e){throw new IllegalStateException(e);}
        });
        try{
            if(!find(automation,"Resumir repertório",15000).performAction(AccessibilityNodeInfo.ACTION_CLICK))
                throw new AssertionError("Summary button did not accept the click");
            find(automation,"Atualizar resumo",15000);
            find(automation,"Faixa de validação do resumo",10000);
            return "REPERTOIRE_UI_PASS click delivered a summary and its source";
        }finally{test.runOnMainSync(activity::finish);}
    }
}
