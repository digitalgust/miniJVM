/* SPDX-License-Identifier: MIT */

/*
 * To change this license header, choose License Headers in Project Properties.
 * To change this template file, choose Tools | Templates
 * and open the template in the editor.
 */
package org.mini.glfm;

import org.mini.apploader.AppLoader;
import org.mini.glfw.Glfw;
import org.mini.gui.GForm;
import org.mini.gui.GObject;
import org.mini.gui.GToolkit;
import org.mini.gui.callback.GCallBack;
import org.mini.gui.callback.GDesktop;
import org.mini.nanovg.Nanovg;
import org.mini.util.SysLog;

import static org.mini.nanovg.Nanovg.*;

/**
 * @author Gust
 */
public class GlfmCallBackImpl extends GCallBack {

    long display;
    int winWidth, winHeight;
    int fbWidth, fbHeight;
    double[] insetsDouble = {0, 0, 0, 0};
    float keyboardX, keyboardY, keyboardW, keyboardH;
    float pxRatio;

    public int[] mouseX = new int[Glfm.MAX_SIMULTANEOUS_TOUCHES],
            mouseY = new int[Glfm.MAX_SIMULTANEOUS_TOUCHES],
            lastX = new int[Glfm.MAX_SIMULTANEOUS_TOUCHES],
            lastY = new int[Glfm.MAX_SIMULTANEOUS_TOUCHES];
    long mouseLastPressed;
    int LONG_TOUCH_TIME = 350;
    int LONG_TOUCH_MAX_DISTANCE = 5;//

    int INERTIA_MIN_DISTANCE = 10;//移动距离超过xx单位时可以产生惯性
    int INERTIA_MAX_MILLS = 200;//在300毫秒内的滑动可以产生惯性

    //
    double moveStartX;
    double moveStartY;
    double longStartX;
    double longStartY;
    long moveStartAt;


    long vg;

    float fps = FPS_DEFAULT;   //初值给默认值,避免启动首秒/严重卡顿秒窗口返回0导致 GViewPort 惯性除零
    private volatile float fpsExpect = FPS_DEFAULT;
    private float appliedFps;
    private boolean nativeFramePacing;
    private long last;
    int count = 0;


    /**
     * the glinit method call by native function, glfmapp/main.c
     *
     * @param winContext
     */
    static public void glinit(long winContext) {

        Glfm.glfmSetDisplayConfig(winContext,
                Glfm.GLFMRenderingAPIOpenGLES3,
                Glfm.GLFMColorFormatRGBA8888,
                Glfm.GLFMDepthFormat16,
                Glfm.GLFMStencilFormat8,
                Glfm.GLFMMultisampleNone);

        GCallBack.getInstance().setDisplay(winContext);
        Glfm.glfmSetCallBack(winContext, GCallBack.getInstance());

    }

//    public static GlfmCallBackImpl getInstance() {
//        return instance;
//    }

    @Override
    protected void onFormSet(GForm form) {
        onSurfaceResize(display, getDeviceWidth(), getDeviceHeight());
    }

    private GlfmCallBackImpl() {
    }

    public void setDisplay(long display) {
        this.display = display;
    }

    /**
     * @return the fps
     */
    public float getFps() {
        //唯一出口兜底:帧率物理上不可能<=0,NaN与任何数比较恒false会使消费端防护失效
        //此处拦住后,惯性/动画计算的除法永远不会得到Infinity/NaN
        if (!(fps > 0) || Float.isInfinite(fps)) {
            return FPS_DEFAULT;
        }
        return fps;
    }

    public void setFps(float fps) {
        //非法期望帧率一律忽略:fpsExpect为0时1000/fpsExpect=Infinity,会令帧循环sleep近乎永久
        if (!(fps > 0) || Float.isInfinite(fps)) {
            return;
        }
        fpsExpect = fps;
    }


    public long getDisplay() {
        return display;
    }

    public long getNvContext() {
        return vg;
    }

    public int getDeviceWidth() {
        return (int) winWidth;
    }

    public int getDeviceHeight() {
        return (int) winHeight;
    }

    public int getFrameBufferWidth() {
        return (int) fbWidth;
    }

    public int getFrameBufferHeight() {
        return (int) fbHeight;
    }

    public float getDeviceRatio() {
        return pxRatio;
    }

    public String getResRoot() {
        return Glfm.glfmGetResRoot();
    }

    public void setDisplayTitle(String title) {
        ;
    }


    void init() {
        fbWidth = Glfm.glfmGetDisplayWidth(display);
        fbHeight = Glfm.glfmGetDisplayHeight(display);
        // Calculate pixel ration for hi-dpi devices.
        pxRatio = (float) Glfm.glfmGetDisplayScale(display);
        winWidth = (int) (fbWidth / pxRatio);
        winHeight = (int) (fbHeight / pxRatio);

        vg = Nanovg.nvgCreateGLES3(NVG_ANTIALIAS | NVG_STENCIL_STROKES | NVG_DEBUG);
        if (vg == 0) {
            SysLog.error("Could not init nanovg.\n");
        } else {
            SysLog.info("nanovg success.");
        }
        GToolkit.FontHolder.loadFont(vg);
        AppLoader.cb_init();

    }

    @Override
    public void onRender(long display) {
        try {
            // setFps may be called from a worker. Only touch the display on its render thread.
            float target = fpsExpect;
            if (target != appliedFps) {
                nativeFramePacing = Glfm.glfmSetFrameRate(display, target);
                appliedFps = target;
                last = 0;
            }
            long startAt = nativeFramePacing ? 0 : System.currentTimeMillis();
            if (gapp == null) {
                return;
            }
            try {
                setOpenglThread(gapp.getClass().getClassLoader());
                desktop.checkAppRun(gapp);
                if (gapp instanceof org.mini.apploader.AppManager) {
                    ((org.mini.apploader.AppManager) gapp).pollSharedFiles();
                }
            } catch (Exception e) {
                gapp.closeApp();
                GDesktop.addMessage("Init error : " + e.getMessage());
                e.printStackTrace();
            }
            if (desktop.flushReq()) {
                if (desktop != null) {
                    desktop.display(vg);
                }
            }
            long now = System.currentTimeMillis();
            if (last == 0 || now < last) {
                last = now;
                count = 0;
            } else {
                count++;
                if (now - last >= 1000) {
                    fps = Math.round(count * 10000f / (now - last)) / 10f;
                    last = now;
                    count = 0;
                }
            }
            Glfm.glfmSwapBuffers(display);
            if (!nativeFramePacing) {
                long cost = Math.max(0L, now - startAt);
                if (cost < 1000 / target) {
                    Thread.sleep((long) (1000 / target - cost));
                }
            }
        } catch (Exception e) {
            e.printStackTrace();
        }
    }

    @Override
    public void onSurfaceCreated(long display, int width, int height) {
        appliedFps = 0;
        init();
        SysLog.info("onSurfaceCreated " + width + "," + height + "," + pxRatio);
        Glfm.glfmSetMultitouchEnabled(display, true);
        Glfm.glfmGetDisplayChromeInsets(display, insetsDouble);

    }

    @Override
    public boolean onKey(long display, int keyCode, int action, int modifiers) {
        if (desktop == null || desktop.isSplash()) {
            return true;
        }
        GObject focus = desktop.getCurrent();
        //System.out.println("keyCode  :" + keyCode + "   action=" + action + "   modifiers=" + modifiers);
        if (focus != null) {
            focus.keyEventGlfm(keyCode, action, modifiers);
        } else {
            desktop.keyEventGlfm(keyCode, action, modifiers);
        }
        desktop.flush();
        return true;
    }

    @Override
    public void onCharacter(long window, String str, int modifiers) {
        if (desktop == null || desktop.isSplash()) {
            return;
        }
        GObject focus = desktop.getCurrent();
        //System.out.println("onCharacter  :" + str + "   mod=" + modifiers);
        if (focus != null) {
            focus.characterEvent(str, modifiers);
        } else {
            desktop.characterEvent(str, modifiers);
        }

        desktop.flush();
    }

    public int getTouchOrMouseX() {
        return mouseX[0];
    }

    public int getTouchOrMouseY() {
        return mouseY[0];
    }

    @Override
    public boolean onTouch(long display, int touch, int phase, double x, double y) {
        if (desktop == null || desktop.isSplash()) {
            return true;
        }
        touch += Glfw.GLFW_MOUSE_BUTTON_1; //convert touchid to mouse button

        x /= Glfm.glfmGetDisplayScale(display);
        y /= Glfm.glfmGetDisplayScale(display);

        //form maybe translate when keyboard popup
//        x += gform.getX();
//        y += gform.getY();

        lastX[touch] = mouseX[touch];
        lastY[touch] = mouseY[touch];
        mouseX[touch] = (int) x;
        mouseY[touch] = (int) y;

        long cur = System.currentTimeMillis();
        //
        boolean long_touched = false;
        //System.out.println("   touch=" + touch + "   phase=" + phase + "   x=" + x + "   y=" + y + "display=" + display + "   win=" + form);
        if (this.display == display) {

            switch (phase) {
                case Glfm.GLFMTouchPhaseBegan: {//
                    mouseLastPressed = cur;

                    //处理惯性
                    longStartX = moveStartX = x;
                    longStartY = moveStartY = y;
                    moveStartAt = System.currentTimeMillis();
                    break;
                }
                case Glfm.GLFMTouchPhaseEnded: {//

                    long cost = System.currentTimeMillis() - moveStartAt;
                    if (cost < 1) cost = 1;   //触屏事件批量/延迟投递时 cost 可能为0,会导致 GViewPort 惯性除零
                    if ((Math.abs(x - moveStartX) > INERTIA_MIN_DISTANCE || Math.abs(y - moveStartY) > INERTIA_MIN_DISTANCE)
                            && cost < INERTIA_MAX_MILLS) {//在短时间内进行了滑动操作
                        desktop.inertiaEvent((float) moveStartX, (float) moveStartY, (float) x, (float) y, cost);
                    }
                    //检测长按
                    long_touched = cur - mouseLastPressed > LONG_TOUCH_TIME && Math.abs(x - longStartX) < LONG_TOUCH_MAX_DISTANCE && Math.abs(y - longStartY) < LONG_TOUCH_MAX_DISTANCE;

                    //处理惯性
                    moveStartX = 0;
                    moveStartY = 0;
                    moveStartAt = 0;
                    break;
                }
                case Glfm.GLFMTouchPhaseMoved: {//
                    desktop.dragEvent(touch, mouseX[touch] - lastX[touch], mouseY[touch] - lastY[touch], mouseX[touch], mouseY[touch]);
                    long cost = System.currentTimeMillis() - moveStartAt;
                    if (cost > INERTIA_MAX_MILLS) {//reset
                        moveStartX = x;
                        moveStartY = y;
                        moveStartAt = System.currentTimeMillis();
                    }
                    break;
                }
                case Glfm.GLFMTouchPhaseHover: {//
                    break;
                }
            }

            //click event
            if (long_touched) {
                desktop.longTouchedEvent(mouseX[touch], mouseY[touch]);
                long_touched = false;
            }
            if (mouseX[touch] > keyboardX && mouseY[touch] > keyboardY && mouseX[touch] < keyboardX + keyboardW && mouseY[touch] < keyboardY + keyboardH) {
                //if touch keyboard, ignore touch event
            } else {
                desktop.touchEvent(touch, phase, mouseX[touch], mouseY[touch]);
            }
        }
        GForm.flush();
        return true;
    }

    @Override
    public void onSurfaceDestroyed(long window) {

    }

    @Override
    public void onSurfaceResize(long window, int width, int height) {
        fbWidth = Glfm.glfmGetDisplayWidth(display);
        fbHeight = Glfm.glfmGetDisplayHeight(display);
        // Calculate pixel ration for hi-dpi devices.
        pxRatio = (float) Glfm.glfmGetDisplayScale(display);
        winWidth = (int) (fbWidth / pxRatio);
        winHeight = (int) (fbHeight / pxRatio);

        //float[] inset = new float[4];
        //GCallBack.getInstance().getInsets(inset);
        //System.out.println("glfm INSET:" + inset[0] + " , " + inset[1] + " , " + inset[2] + " , " + inset[3]);

        if (desktop == null) {
            return;
        }
        //System.out.println(width + "," + height + "," + pxRatio);
        //System.out.println(winWidth + "," + winHeight);
        desktop.setSize(winWidth, winHeight);
        desktop.onDeviceSizeChanged(winWidth, winHeight);
        desktop.flush();
    }

    public void onSurfaceError(long display, String description) {
        if (desktop == null) {
            return;
        }
        desktop.flush();
    }

    @Override
    public void onKeyboardVisible(long display, boolean visible, double x, double y, double w, double h) {
        //System.out.println("keyboardVisableEvent:" + display + "," + visible + "," + x + "," + y + "," + w + "," + h);
        if (desktop == null) {
            return;
        }
        x /= Glfm.glfmGetDisplayScale(display);
        y /= Glfm.glfmGetDisplayScale(display);
        w /= Glfm.glfmGetDisplayScale(display);
        h /= Glfm.glfmGetDisplayScale(display);
        keyboardX = (float) x;
        keyboardY = (float) y;
        keyboardW = (float) w;
        keyboardH = (float) h;
        desktop.KeyboardPopEvent(visible, (float) x, (float) y, (float) w, (float) h);
    }

    @Override
    public void onPhotoPicked(long display, int uid, String url, byte[] data) {
        if (desktop == null) {
            return;
        }
        desktop.onPhotoPicked(uid, url, data);
    }

    @Override
    public void onAppFocus(long display, boolean focused) {
        last = 0;
        if (desktop == null) {
            return;
        }
        desktop.onAppFocus(focused);
    }

    @Override
    public void onNotify(long display, String key, String val) {
        if (desktop == null) {
            return;
        }
        desktop.onDeviceNotify(key, val);
    }

    @Override
    public void onOrientationChanged(long display, int orientation) {
    }

    public void getInsets(float[] top_right_bottom_left) {
        if (display == 0 || vg == 0) return;
        Glfm.glfmGetDisplayChromeInsets(display, insetsDouble);
        if (top_right_bottom_left != null) {
            top_right_bottom_left[0] = (float) (insetsDouble[0] / pxRatio);
            top_right_bottom_left[1] = (float) (insetsDouble[1] / pxRatio);
            top_right_bottom_left[2] = (float) (insetsDouble[2] / pxRatio);
            top_right_bottom_left[3] = (float) (insetsDouble[3] / pxRatio);
        }
    }

    public String getAppSaveRoot() {
        return Glfm.glfmGetSaveRoot();
    }

    public String getAppResRoot() {
        return Glfm.glfmGetResRoot();
    }

    @Override
    public String getBundleId() {
        return Glfm.getBundleId();
    }

    @Override
    public void init(int w, int h) {
        init();
    }

    @Override
    public void destroy() {
        if (vg != 0) {
            Nanovg.nvgDeleteGL3(vg);
        }
    }

    public void pickPhoto(int uid, int deviceAndType) {
        if ((deviceAndType & PICK_PHOTO_TYPE_IMAGE) == 0 && (deviceAndType & PICK_PHOTO_TYPE_MOIVE) == 0) {
            deviceAndType = PICK_PHOTO_TYPE_IMAGE | PICK_PHOTO_TYPE_MOIVE;
        }
        if ((deviceAndType & PICK_PHOTO_DEVICE_ALBUM) != 0) {
            Glfm.glfmPickPhotoAlbum(display, uid, deviceAndType);
        } else if ((deviceAndType & PICK_PHOTO_DEVICE_CAMERA) != 0) {
            Glfm.glfmPickPhotoCamera(display, uid, deviceAndType);
        } else {
            SysLog.error(String.format("pickPhoto device not support ,only album(0x%x) or camera(0x%x)", PICK_PHOTO_DEVICE_ALBUM, PICK_PHOTO_DEVICE_CAMERA));
        }
    }

    public void playeVideo(String url, String mimeType) {
        Glfm.glfmPlayVideo(display, url, mimeType);
    }
}
