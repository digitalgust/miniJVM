/* SPDX-License-Identifier: MIT */

package org.mini.gui;

import org.mini.glfm.Glfm;
import org.mini.glfw.Glfw;
import org.mini.gui.callback.GCallBack;
import org.mini.gui.callback.GCmd;
import org.mini.util.SysLog;

import java.util.ArrayList;
import java.util.List;

/**
 * Privide multi slots of view, can swap it by auto or manul drag
 * <p>
 * scrollMode decide to these views scroll direction
 * move decide to the view can move to direction
 */
public class GViewSlot extends GViewPort {
    public static final int SCROLL_MODE_HORIZONTAL = 0, SCROLL_MODE_VERTICAL = 1;
    public static final int MOVE_FIXED = 0, MOVE_LEFT = 1, MOVE_RIGHT = 2, MOVE_UP = 4, MOVE_DOWN = 8;

    class SlotProp {
        int move = MOVE_FIXED;

        boolean canMoveToLeft() {
            return (move & MOVE_LEFT) != 0;
        }

        boolean canMoveToRight() {
            return (move & MOVE_RIGHT) != 0;
        }

        boolean canMoveToUp() {
            return (move & MOVE_UP) != 0;
        }

        boolean canMoveToDown() {
            return (move & MOVE_DOWN) != 0;
        }
    }

    protected List<SlotProp> props = new ArrayList<>();
    protected int scrollMode;
    protected int active = 0;

    protected float dragBeginX, dragBeginY;

    static final int SWAP_PERIOD = 20;
    GCmd swapTask;

    public GViewSlot(GForm form, float w, float h, int scrollMod) {
        this(form, 0, 0, w, h, scrollMod);
    }

    public GViewSlot(GForm form, float x, float y, float w, float h, int scrollMod) {
        super(form);
        setSize(w, h);
        scrollMode = scrollMod;
    }

    public void add(GObject go) {
        add(props.size(), go, MOVE_FIXED);
    }

    public void add(GObject go, int moveMode) {
        add(props.size(), go, moveMode);
    }

    public void add(int index, GObject go, int moveMode) {
        if (getElements().contains(go)) {
            return;
        }
        super.addImpl(index, go);
        if (scrollMode == SCROLL_MODE_HORIZONTAL) {
            go.setLocation(index * getW(), 0);
        } else {
            go.setLocation(0, index * getH());
        }
        go.setSize(getW(), getH());
        SlotProp prop = new SlotProp();
        prop.move = scrollMode == SCROLL_MODE_HORIZONTAL ?
                moveMode & (MOVE_LEFT | MOVE_RIGHT) :
                moveMode & (MOVE_UP | MOVE_DOWN);
        props.add(index, prop);
        reAlign();
    }

    /**
     * WARNING:  multithread will fail
     */
    public void reSizeChildren() {
        int currentSlot = active;
        for (int i = 0; i < props.size(); i++) {
            GObject go = getElements().get(i);
            go.setSize(getW(), getH());
            if (scrollMode == SCROLL_MODE_HORIZONTAL) {
                go.setLocation(i * getW(), 0);
            } else {
                go.setLocation(0, i * getH());
            }
        }
        super.reAlign();
        // reAlign preserves the old pixel offset. If the slot size changed,
        // that offset may land between pages; restore the active page using
        // its index and the new slot dimensions.
        if (props.isEmpty()) {
            active = 0;
        } else {
            if (currentSlot < 0) currentSlot = 0;
            if (currentSlot >= props.size()) currentSlot = props.size() - 1;
            showSlot(currentSlot);
        }
    }

    public void remove(int index) {
        props.remove(index);
        super.removeImpl(index);
        reSizeChildren();
        if (props.size() > 0) {
            showSlot(index > 0 ? index - 1 : 0);
        }
    }

    public void remove(GObject go) {
        {
            int index = getElements().indexOf(go);
            remove(index);
        }
    }

    public void clear() {
        super.clear();
        props.clear();
    }

    private SlotProp getProp(GObject go) {
        int slot = getElementsImpl().indexOf(go);
        return props.get(slot);
    }

    private SlotProp getProp(int slot) {
        return props.get(slot);
    }

    public void setSlotMoveMode(GObject go, int moveMode) {
        int i = getElementsImpl().indexOf(go);
        if (i >= 0) props.get(i).move = moveMode;
    }

    public void setSlotMoveMode(int slot, int moveMode) {
        if (slot >= 0 && slot < props.size()) props.get(slot).move = moveMode;
    }

    public int getCurrentSlot() {
        return active;
    }

    public void showSlot(int slot) {
        GObject go = getElementsImpl().get(slot);
        if (go != null) {
            float x = scrollMode == SCROLL_MODE_HORIZONTAL ? -slot * getW() : 0;
            float y = scrollMode == SCROLL_MODE_VERTICAL ? -slot * getH() : 0;
            setInnerLocation(x, y);
            this.active = slot;
        }
    }

    public void moveTo(int slot, long timeInMils) {
        if (slot >= 0 && slot < getElementSizeImpl()) {
            GObject go = getElementsImpl().get(slot);
            if (go != null) {
                moveTo(go, timeInMils);
            }
        }
    }


    /**
     * @param go
     */
    public void moveTo(GObject go, long timeInMils) {
        if (containsImpl(go)) {
            GObject curGo = getElementsImpl().get(active);
            if (curGo != null && go != null && swapTask == null) {
                SlotSwaper swaper = new SlotSwaper(this, curGo, go, timeInMils);
                swapTask = new GCmd(swaper);
                GForm.addCmd(swapTask);
                GForm.flush();
                this.active = getElementsImpl().indexOf(go);
                //notify
                doStateChanged(this);
            }
        }
    }

    class SlotSwaper implements Runnable {

        int counter = 0, maxCounter;
        long timeInMils;

        float distX, distY;
        float slotOrignalX, slotOrignalY;
        GObject from, to;
        GViewSlot slots;


        public SlotSwaper(GViewSlot slots, GObject from, GObject to, long timeInMils) {
            this.slots = slots;
            this.from = from;
            this.to = to;
            slotOrignalX = slots.getInnerBoundle()[LEFT];
            slotOrignalY = slots.getInnerBoundle()[TOP];
            if (from != null && to != null) {
                distX = to.getLocationLeft() + slotOrignalX;
                distY = to.getLocationTop() + slotOrignalY;
            }
            if (timeInMils == 0) {
                timeInMils = 1;
            }
            this.timeInMils = timeInMils;
            //每多长时间进行一次惯性动作
            //getFps()在启动首秒/严重卡顿时可能返回0,会导致 inertiaPeriod=Infinity -> maxCounter=0 -> run()里 distX*counter/maxCounter 除零
            float rawFps = GCallBack.getInstance().getFps();
            if (!(rawFps > 0) || rawFps < 1) {   // rawFps<=0 或 NaN
                rawFps = GCallBack.FPS_DEFAULT;
            }
            float inertiaPeriod = 1000 / rawFps;
            maxCounter = (int) (timeInMils / inertiaPeriod);
            //maxCounter 至少为 1 (避免下面 distX*counter/maxCounter 除零), 且封顶避免低 fps 下动画拖得太久
            if (maxCounter < 1) maxCounter = 1;
            else if (maxCounter > 600) maxCounter = 600;

        }

        public void run() {
            try {

                if ((distX == 0 && scrollMode == SCROLL_MODE_HORIZONTAL)
                        || (distY == 0 && scrollMode == SCROLL_MODE_VERTICAL)) {
                    swapTask = null;
                    return;
                }
                counter++;
                float curX, curY;
                if (counter <= maxCounter) {
                    //maxCounter 已在构造函数里保证 >=1,这里不会除零
                    curX = slotOrignalX - distX * counter / maxCounter;
                    curY = slotOrignalY - distY * counter / maxCounter;
                } else {
                    curX = slotOrignalX - distX;
                    curY = slotOrignalY - distY;
                    swapTask = null;
                }
                slots.setInnerLocation(curX, curY);
                GForm.addCmd(swapTask);
                GForm.flush();
            } catch (Exception e) {
                e.printStackTrace();
            }
        }
    }


    public void touchedOrMouseClicked(int touchid, int phase, int x, int y) {
        if (touchid != Glfw.GLFW_MOUSE_BUTTON_1) return;//

        switch (phase) {
            case Glfm.GLFMTouchPhaseBegan: {
                touched = true;
                dragBeginX = x;
                dragBeginY = y;
                break;
            }
            case Glfm.GLFMTouchPhaseEnded: {
                if (dragDirection != DIR_NODEF) {
                    float dx = x - dragBeginX;
                    float dy = y - dragBeginY;
                    SlotProp p = getProp(active);
                    if (p != null) {
                        if (scrollMode == SCROLL_MODE_HORIZONTAL) {
                            if (dx > getW() / 5 && p.canMoveToLeft()) {
                                moveTo(active - 1, 200);
                            } else if (dx < -getW() / 5 && p.canMoveToRight()) {
                                moveTo(active + 1, 200);
                            } else if (dx != 0) {
                                moveTo(active, 0);
                            }
                        } else {
                            if (dy > getH() / 5 && p.canMoveToUp()) {
                                moveTo(active - 1, 200);
                            } else if (dy < -getH() / 5 && p.canMoveToDown()) {
                                moveTo(active + 1, 200);
                            } else if (dy != 0) {
                                moveTo(active, 0);
                            }
                        }
                    } else {
                        moveTo(active, 200);
                    }
                }
                dragDirection = DIR_NODEF;
                touched = false;
                break;
            }
        }
    }


    @Override
    public void mouseButtonEvent(int button, boolean pressed, int x, int y) {
        if (button == Glfw.GLFW_MOUSE_BUTTON_1) {
            int phase = pressed ? Glfm.GLFMTouchPhaseBegan : Glfm.GLFMTouchPhaseEnded;
            touchedOrMouseClicked(Glfw.GLFW_MOUSE_BUTTON_1, phase, x, y);
        }

        super.mouseButtonEvent(button, pressed, x, y);
    }

    public void touchEvent(int touchid, int phase, int x, int y) {
        touchedOrMouseClicked(touchid, phase, x, y);
        super.touchEvent(touchid, phase, x, y);
    }

    @Override
    public void setFlyable(boolean flyable) {
        if (flyable) SysLog.warn(this.getClass() + " " + getName() + ", can't dragfly, setting ignored ");
    }

    public boolean dragEvent(int button, float dx, float dy, float x, float y) {

        GObject found = findSonByXY(x, y);
        if (found instanceof GMenu) {
            return found.dragEvent(button, dx, dy, x, y);
        }

        if (current == null) {
            setCurrent(found);
        }
        if (current != null && current.dragEvent(button, dx, dy, x, y)) {
            return true;
        }
        if (button != Glfw.GLFW_MOUSE_BUTTON_1) return false;//only response to left button or the first button
        //System.out.println("drag " + x + "," + y + "," + dx + "," + dy);
        reAlign();
        float dw = getOutOfViewWidth();
        float dh = getOutOfViewHeight();
        if (dw == 0 && dh == 0) {
            return false;
        }
        if (dragDirection == DIR_NODEF) {
            if (SCROLL_MODE_HORIZONTAL == scrollMode) {
                dragDirection = DIR_X;
            } else {
                dragDirection = DIR_Y;
            }
        }
        float ddx = x - dragBeginX;
        float ddy = y - dragBeginY;
        SlotProp p = getProp(active);
        float odx = (dw == 0) ? 0.f : (float) dx / dw;
        float ody = (dh == 0) ? 0.f : (float) dy / dh;
        if (dragDirection == DIR_X) {
            if (ddx > 0 && p != null && p.canMoveToLeft()) {
                return movePercentX(odx);
            } else if (ddx < 0 && p != null && p.canMoveToRight()) {
                return movePercentX(odx);
            } else {
                return false;
            }
        } else if (dragDirection == DIR_Y) {
            if (ddy > 0 && p != null && p.canMoveToUp()) {
                return movePercentY(ody);
            } else if (ddy < 0 && p != null && p.canMoveToDown()) {
                return movePercentY(ody);
            } else {
                return false;
            }
        } else {
            return false;
        }
    }

    @Override
    public boolean inertiaEvent(float x1, float y1, float x2, float y2, final long moveTime) {

        GObject go = findSonByXY(x1, y1);
        if (go != null) {
            if (go.inertiaEvent(x1, y1, x2, y2, moveTime)) {
                return true;
            }
        }
        return false;
    }

}
