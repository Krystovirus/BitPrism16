// Run after :app:compileDebugKotlin using Java source-file mode and Kotlin stdlib.
import com.bitprism16.ui.overlay.*;
import java.util.*;

class Stage3BInputOverlaySmoke {
    static int checks;
    static void expect(boolean v, String msg) { if (!v) throw new AssertionError(msg); checks++; }
    public static void main(String[] args) {
        expect(GameplayInputState.Companion.isController(0x401,false),"gamepad");
        expect(GameplayInputState.Companion.isController(0x1000010,false),"joystick");
        expect(GameplayInputState.Companion.isController(0x401|0x101,false),"combo pad + keyboard");
        expect(!GameplayInputState.Companion.isController(0x401,true),"virtual");
        for (int sources : new int[]{0x101,0x1002,0x201,0x2002,0})
            expect(!GameplayInputState.Companion.isController(sources,false),"non-pad");
        var state = new GameplayInputState();
        expect(state.wantsTouch(true,false),"no pad");
        expect(!state.wantsTouch(false,false),"manual off");
        expect(!state.wantsTouch(true,true),"menu open");
        state.setTouchMask(0x1);
        state.reconcileControllers(Set.of(1));
        expect(state.getControllerConnected() && state.getTouchMask()==0,"already/hot connected clears touch");
        expect(!state.wantsTouch(true,false),"pad hides touch");
        state.key(1,0x2,true);
        state.stick(1,(short)123,(short)-321);
        state.reconcileControllers(Set.of(1,2));
        state.key(2,0x2,true); state.key(2,0x8,true);
        expect(state.getHardwareMask()==0xA,"controllers merge");
        state.removeDevice(1); state.reconcileControllers(Set.of(2));
        expect(state.getHardwareMask()==0xA && state.getStickX()==0 && state.getStickY()==0,"one device disconnected");
        expect(!state.wantsTouch(true,false),"second pad stays");
        state.reconcileControllers(Set.of());
        expect(state.getHardwareMask()==0 && state.wantsTouch(true,false),"last pad disconnected");
        expect(!state.wantsTouch(false,false),"manual off restored");
        state.key(9,0x2,true); state.setTouchMask(0x4);
        state.releaseAll();
        expect(state.getTouchMask()==0 && state.getHardwareMask()==0,"release menu/lifecycle");

        float[][] screens={{296,600},{336,740},{440,260},{616,320},{800,344},{1256,660},{336,272}};
        for (float[] screen : screens) {
            float w=screen[0],h=screen[1];
            var layout = TouchControlLayout.Companion.fit(w,h);
            expect(layout.getShoulderWidth() >= 116 && layout.getShoulderWidth() * 2 < w,"long horizontal shoulders");
            float clusterW=layout.getKeySize()*2+layout.getDiamondGap();
            float clusterH=layout.getKeySize()*3+8;
            expect(clusterH+layout.getClusterBottom()+84 <= h,"shoulder/cluster fit "+w+"x"+h);
            if (layout.getClusterBottom() > 0) {
                expect(layout.getClusterBottom() >= 52 && clusterW*2 < w,"stacked controls");
            } else {
                expect(clusterW*2 + 152 < w,"wide non-overlap");
            }
        }
        System.out.println("Stage 3B controller/overlay: "+checks+" checks passed");
    }
}
