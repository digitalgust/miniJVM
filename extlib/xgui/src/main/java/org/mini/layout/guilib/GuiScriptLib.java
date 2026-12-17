/* SPDX-License-Identifier: MIT */

/*
 * To change this template, choose Tools | Templates
 * and open the template in the editor.
 */
package org.mini.layout.guilib;

import org.mini.apploader.AppLoader;
import org.mini.apploader.AppManager;
import org.mini.glfm.Glfm;
import org.mini.glfw.Glfw;
import org.mini.gui.*;
import org.mini.gui.callback.GCallBack;
import org.mini.gui.callback.GCmd;
import org.mini.gui.callback.GDesktop;
import org.mini.gui.event.GFlyListener;
import org.mini.gui.gscript.*;
import org.mini.http.MiniHttpClient;
import org.mini.json.JsonParser;
import org.mini.layout.*;
import org.mini.layout.loader.UITemplate;
import org.mini.layout.loader.XmlExtAssist;
import org.mini.nanovg.Nanovg;
import org.mini.util.SysLog;

import java.io.InputStream;
import java.io.File;
import java.net.URL;
import java.net.URLConnection;
import java.util.ArrayList;
import java.util.List;


/**
 * xml ui script libary
 *
 * @author Gust
 */
public class GuiScriptLib extends Lib {
    FormHolder formHolder;

    static float[] inset = new float[4];//top,right,bottom,left

    /**
     *
     */
    public GuiScriptLib(FormHolder formHolder) {
        this.formHolder = formHolder;

        {
            methodNames.put("flushGui".toLowerCase(), this::flushGui);//  set background color
            methodNames.put("setBgColor".toLowerCase(), this::setBgColor);//  set background color
            methodNames.put("setColor".toLowerCase(), this::setColor);//  set background color
            methodNames.put("getDefaultColor".toLowerCase(), this::getDefaultTextColorHexStr);//  set background color
            methodNames.put("setText".toLowerCase(), this::setText);//  set text
            methodNames.put("getText".toLowerCase(), this::getText);//  get text
            methodNames.put("setRedPoint".toLowerCase(), this::setRedPoint);//
            methodNames.put("setCmd".toLowerCase(), this::setCmd);//
            methodNames.put("getCmd".toLowerCase(), this::getCmd);//
            methodNames.put("close".toLowerCase(), this::close);//  close frame
            methodNames.put("closeother".toLowerCase(), this::closeOther);// close other same-name frames, keep self
            methodNames.put("getCurSlot".toLowerCase(), this::getCurSlot);//
            methodNames.put("showSlot".toLowerCase(), this::showSlot);//
            methodNames.put("getImg".toLowerCase(), this::getImg);//
            methodNames.put("setImg".toLowerCase(), this::setImg);//
            methodNames.put("setImgPath".toLowerCase(), this::setImgPath);//
            methodNames.put("setPicIndex".toLowerCase(), this::setPicIndex);//
            methodNames.put("getPicIndex".toLowerCase(), this::getPicIndex);//
            methodNames.put("getBgImg".toLowerCase(), this::getBgImg);//
            methodNames.put("setBgImgPath".toLowerCase(), this::setBgImgPath);//
            methodNames.put("getAttachStr".toLowerCase(), this::getAttachStr);//
            methodNames.put("setAttachStr".toLowerCase(), this::setAttachStr);//
            methodNames.put("getAttachInt".toLowerCase(), this::getAttachInt);//
            methodNames.put("setAttachInt".toLowerCase(), this::setAttachInt);//
            methodNames.put("setBgColorHexStr".toLowerCase(), this::setBgColorHexStr);//  set background color
            methodNames.put("setColorHexStr".toLowerCase(), this::setColorHexStr);//  set color
            methodNames.put("setBlink".toLowerCase(), this::setBlink);//  呼吸边框选中提示
            methodNames.put("setPreIconColor".toLowerCase(), this::setPreIconColor);//  set color
            methodNames.put("clearPreIconColor".toLowerCase(), this::clearPreIconColor);//  set color
            methodNames.put("setImgAlphaStr".toLowerCase(), this::setImgAlphaStr);//
            methodNames.put("setEnable".toLowerCase(), this::setEnable);//
            methodNames.put("getEnable".toLowerCase(), this::getEnable);//
            methodNames.put("getListIdx".toLowerCase(), this::getListIdx);//
            methodNames.put("getListIndex".toLowerCase(), this::getListIdx);//
            methodNames.put("setListIdx".toLowerCase(), this::setListIdx);//
            methodNames.put("setListIndex".toLowerCase(), this::setListIdx);//
            methodNames.put("setCheckBox".toLowerCase(), this::setCheckBox);//
            methodNames.put("getCheckBox".toLowerCase(), this::getCheckBox);//
            methodNames.put("setScrollBar".toLowerCase(), this::setScrollBar);//
            methodNames.put("getScrollBar".toLowerCase(), this::getScrollBar);//
            methodNames.put("setMenuMarkIndex".toLowerCase(), this::setMenuMarkIndex);//
            methodNames.put("getMenuMarkIndex".toLowerCase(), this::getMenuMarkIndex);//
            methodNames.put("setSwitch".toLowerCase(), this::setSwitch);//
            methodNames.put("getSwitch".toLowerCase(), this::getSwitch);//
            methodNames.put("getX".toLowerCase(), this::getX);//
            methodNames.put("getY".toLowerCase(), this::getY);//
            methodNames.put("getW".toLowerCase(), this::getW);//
            methodNames.put("getH".toLowerCase(), this::getH);//
            methodNames.put("setXY".toLowerCase(), this::setXY);//
            methodNames.put("setWH".toLowerCase(), this::setWH);//
            methodNames.put("setDragEnabled".toLowerCase(), this::setDragEnabled);//
            methodNames.put("setDragCallbacks".toLowerCase(), this::setDragCallbacks);//
            methodNames.put("isDragging".toLowerCase(), this::isDragging);//
            methodNames.put("getComponentAt".toLowerCase(), this::getComponentAt);//
            methodNames.put("loadXmlUI".toLowerCase(), this::loadXmlUI);//
            methodNames.put("uiExist".toLowerCase(), this::uiExist);//
            methodNames.put("getListText".toLowerCase(), this::getListText);//
            methodNames.put("showBar".toLowerCase(), this::showBar);//
            methodNames.put("showMsg".toLowerCase(), this::showMsg);//参数：内容，失去焦点关闭，回调函数，回调参数
            methodNames.put("showConfirm".toLowerCase(), this::showConfirm);//
            methodNames.put("showFileChooser".toLowerCase(), this::showFileChooser);//
            methodNames.put("showInput".toLowerCase(), this::showInput);//
            methodNames.put("insertText".toLowerCase(), this::insertText);//
            methodNames.put("deleteText".toLowerCase(), this::deleteText);//
            methodNames.put("getCaretPos".toLowerCase(), this::getCaretPos);//
            methodNames.put("showTitle".toLowerCase(), this::showTitle);//
            methodNames.put("showSubFrame".toLowerCase(), this::showSubFrame);//
            methodNames.put("setBgImg".toLowerCase(), this::setBgImg);//
            methodNames.put("setVisible".toLowerCase(), this::setVisible);//
            methodNames.put("getVisible".toLowerCase(), this::getVisible);//
            methodNames.put("httpGet".toLowerCase(), this::httpGet);//
            methodNames.put("httpGetAsync".toLowerCase(), this::httpGet);//
            methodNames.put("httpGetSync".toLowerCase(), this::httpGetSync);//
            methodNames.put("httpPost".toLowerCase(), this::httpPost);//
            methodNames.put("httpPostAsync".toLowerCase(), this::httpPost);//
            methodNames.put("httpPostSync".toLowerCase(), this::httpPostSync);//
            methodNames.put("remoteMethodCallAsync".toLowerCase(), this::remoteMethodCallAsync);//
            methodNames.put("urlGetAsString".toLowerCase(), this::urlGetAsString);//
            methodNames.put("setClipboard".toLowerCase(), this::setClipboard);//
            methodNames.put("getClipboard".toLowerCase(), this::getClipboard);//
            methodNames.put("getVersion".toLowerCase(), this::getVersion);//
            methodNames.put("compareVersion".toLowerCase(), this::compareVersion);//
            methodNames.put("getMiniPackVersion".toLowerCase(), this::getMiniPackVersion);//
            methodNames.put("getApp".toLowerCase(), this::getApp);//
            methodNames.put("closeApp".toLowerCase(), this::closeApp);//
            methodNames.put("pauseApp".toLowerCase(), this::pauseApp);//
            methodNames.put("getJarConfig".toLowerCase(), this::getJarConfig);
            methodNames.put("getDisplay".toLowerCase(), this::getDisplay);//

            methodNames.put("isScreenSaver".toLowerCase(), this::isScreenSaver);//
            methodNames.put("setScreenSaver".toLowerCase(), this::setScreenSaver);//
            methodNames.put("getScreenBrightness".toLowerCase(), this::getScreenBrightness);//
            methodNames.put("setScreenBrightness".toLowerCase(), this::setScreenBrightness);//

        }
    }

    public Func getFuncByName(String name) {
        return super.getFuncByName(name);
    }


    // -------------------------------------------------------------------------
    // inner method
    // -------------------------------------------------------------------------

    public static Object execScript(String scriptPathAndName) {
        if (scriptPathAndName == null) return null;
        if (scriptPathAndName.contains(".")) {
            int dex = scriptPathAndName.indexOf(".");
            String containerName = scriptPathAndName.substring(0, dex);
            String scriptName = scriptPathAndName.substring(dex + 1);
            GContainer gobj = GToolkit.getComponent(GCallBack.getInstance().getDesktop(), containerName);
            if (gobj != null) {
                Interpreter inp = gobj.getInterpreter();
                return inp.callSub(scriptName);
            }
        }
        return null;
    }

    public static void doCallback(GForm form, String callback, String para) {
        if (callback != null) {
            if (callback.contains(".")) {
                String[] ss = callback.split("\\.");
                GContainer gobj = GToolkit.getComponent(form, ss[0]);
                if (gobj == null) {
                    gobj = GToolkit.getComponent(GCallBack.getInstance().getApplication().getForm(), ss[0]);
                }
                if (gobj != null) {
                    Interpreter inp = gobj.getInterpreter();
                    inp.callSub(ss[1] + "(" + para + ")");//！！！此处不能改全局变量，因为有的地址用字符串拼接了多个参㶼
                }
            }
            //System.out.println("[WARN]httpRequest callback no GContainer specified: " + callback);

        }
    }

    /**
     * @param url
     * @param callback like: CONTAINER_NAME.SCRIPT_NAME
     */
    public static void doHttpCallback(GForm form, String callback, String url, int code, String reply) {
        if (callback != null) {
            if (callback.contains(".")) {
                String[] ss = callback.split("\\.");
                GContainer gobj = GToolkit.getComponent(form, ss[0]);
                if (gobj == null) {
                    gobj = GToolkit.getComponent(GCallBack.getInstance().getApplication().getForm(), ss[0]);
                }
                if (gobj != null) {
                    Interpreter inp = gobj.getInterpreter();
                    inp.putGlobalVar("httpReplyUrl", Interpreter.getCachedStr(url));
                    inp.putGlobalVar("httpReplyCode", Interpreter.getCachedInt(code));
                    inp.putGlobalVar("httpReplyMsg", Interpreter.getCachedStr(reply));
                    inp.callSub(ss[1] + "(httpReplyUrl,httpReplyCode,httpReplyMsg)");
                    return;
                }
            }
            //System.out.println("[WARN]httpRequest callback no GContainer specified: " + callback);

        }
    }

    public static void showProgressBar(GForm form, int progress) {
        GForm.addCmd(new GCmd(() -> {
            int w = GCallBack.getInstance().getDeviceWidth();
            GCallBack.getInstance().getInsets(inset);
            final String panName = "_INNER_PROGRESS_BAR";
            GObject go = GToolkit.getComponent(form, panName);
            if (go == null) {
                go = new GPanel(form, 0, 0, 0, 4) {
                    @Override
                    public void setSize(float w, float h) {
                        super.setSize(w, h);
                        layer = GObject.LAYER_INNER;
                    }
                };
                go.setName(panName);
                go.setBgColor(GColorSelector.GREEN_HALF);
                form.add(go);
            }
            go.setLocation(0, inset[0]);
            go.setSize(progress * w / 100f, go.getH());
            if (AppManager.getInstance().getFloatButton() != null) {
                AppManager.getInstance().getFloatButton().setDrawMarkSecond(60);
                if (progress >= 100) {
                    AppManager.getInstance().getFloatButton().setDrawMarkSecond(0);
                }
            }
            if (progress >= 100) {
                GObject go1 = GToolkit.getComponent(form, panName);
                if (go1 != null) go1.setSize(0, go1.getH());
            }
        }));
    }

    // -------------------------------------------------------------------------
    // implementation
    // -------------------------------------------------------------------------


    public DataType flushGui(ArrayList<DataType> para) {
        GForm.flush();
        return null;
    }

    public DataType setBgColor(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            float[] color;
            int r = Interpreter.popBackInt(para);
            int g = Interpreter.popBackInt(para);
            int b = Interpreter.popBackInt(para);
            int a = Interpreter.popBackInt(para);
            color = Nanovg.nvgRGBA((byte) r, (byte) g, (byte) b, (byte) a);
            gobj.setBgColor(color);
        }
        return null;
    }

    public DataType setColor(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            float[] color;
            int r = Interpreter.popBackInt(para);
            int g = Interpreter.popBackInt(para);
            int b = Interpreter.popBackInt(para);
            int a = Interpreter.popBackInt(para);
            color = Nanovg.nvgRGBA((byte) r, (byte) g, (byte) b, (byte) a);
            gobj.setColor(color);
        }
        return null;
    }

    public DataType getDefaultTextColorHexStr(ArrayList<DataType> para) {
        float[] fcolor = GToolkit.getStyle().getTextFontColor();
        int c = (((int) (fcolor[0] * 0xff)) << 24)
                | (((int) (fcolor[1] * 0xff)) << 16)
                | (((int) (fcolor[2] * 0xff)) << 8)
                | (((int) (fcolor[3] * 0xff)));
        String hex = Integer.toHexString(c);
        return Interpreter.getCachedStr(hex);
    }

    public DataType setBgColorHexStr(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            float[] color;
            String rgbaStr = Interpreter.popBackStr(para);
            try {
                int c = (int) Long.parseLong(rgbaStr, 16);
                color = Nanovg.nvgRGBA((byte) ((c >> 24) & 0xff), (byte) ((c >> 16) & 0xff), (byte) ((c >> 8) & 0xff), (byte) ((c >> 0) & 0xff));
                gobj.setBgColor(color);
            } catch (Exception e) {
            }
        }
        return null;
    }

    public DataType setColorHexStr(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            float[] color;
            String rgbaStr = Interpreter.popBackStr(para);
            try {
                int c = (int) Long.parseLong(rgbaStr, 16);
                color = Nanovg.nvgRGBA((byte) ((c >> 24) & 0xff), (byte) ((c >> 16) & 0xff), (byte) ((c >> 8) & 0xff), (byte) ((c >> 0) & 0xff));
                gobj.setColor(color);
            } catch (Exception e) {
            }
        }
        return null;
    }

    /**
     * setBlink(name, periodMs) 或 setBlink(name, periodMs, "RRGGBBAA")
     * 仅GImageItem有效: 周期ms内边框alpha呼吸起伏, periodMs=0关闭
     */
    public DataType setBlink(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj instanceof GImageItem) {
            GImageItem item = (GImageItem) gobj;
            int period = Interpreter.popBackInt(para);
            if (para.size() > 0) {
                String rgbaStr = Interpreter.popBackStr(para);
                try {
                    int c = (int) Long.parseLong(rgbaStr, 16);
                    float[] color = Nanovg.nvgRGBA((byte) ((c >> 24) & 0xff), (byte) ((c >> 16) & 0xff), (byte) ((c >> 8) & 0xff), (byte) ((c >> 0) & 0xff));
                    item.setBlink(period, color);
                    return null;
                } catch (Exception e) {
                }
            }
            item.setBlink(period);
        }
        return null;
    }

    public DataType setPreIconColor(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            float[] color;
            String rgbaStr = Interpreter.popBackStr(para);
            try {
                int c = (int) Long.parseLong(rgbaStr, 16);
                color = Nanovg.nvgRGBA((byte) ((c >> 24) & 0xff), (byte) ((c >> 16) & 0xff), (byte) ((c >> 8) & 0xff), (byte) ((c >> 0) & 0xff));
                gobj.setPreiconColor(color);
            } catch (Exception e) {
            }
        }
        return null;
    }

    public DataType clearPreIconColor(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            gobj.setPreiconColor(GToolkit.getStyle().getTextFontColor());
        }
        return null;
    }


    public DataType setRedPoint(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        int redPoint = Interpreter.popBackInt(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj instanceof GMenuItem) {
            GMenuItem item = (GMenuItem) gobj;
            item.setRedPoint(redPoint);
        }
        return null;
    }

    public DataType setText(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        DataType dt = Interpreter.popBack(para);
        String text = dt.getString();
        GToolkit.setCompText(formHolder.getForm(), compont, text);
        return null;
    }

    public DataType getText(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        String text = GToolkit.getCompText(formHolder.getForm(), compont);
        return Interpreter.getCachedStr(text == null ? "" : text);
    }

    public DataType setXY(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        int x = Interpreter.popBackInt(para);
        int y = Interpreter.popBackInt(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            gobj.setLocation(x, y);
        }

        return null;
    }

    public DataType setWH(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        int w = Interpreter.popBackInt(para);
        int h = Interpreter.popBackInt(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            gobj.setSize(w, h);
        }
        return null;
    }

    /**
     * setDragEnabled(componentName, enabled): toggle the existing fly drag behavior.
     * GFrame title-bar dragging is handled by GFrame and is intentionally not changed here.
     */
    public DataType setDragEnabled(ArrayList<DataType> para) {
        String componentName = Interpreter.popBackStr(para);
        int enabled = Interpreter.popBackInt(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), componentName);
        if (gobj != null && !(gobj instanceof GFrame)) {
            gobj.setFlyable(enabled != 0);
        }
        return null;
    }

    /**
     * setDragCallbacks(componentName, beginCallback, moveCallback, endCallback).
     * Callback names use the existing CONTAINER.function convention and receive
     * (componentName, pointerX, pointerY).
     */
    public DataType setDragCallbacks(ArrayList<DataType> para) {
        String componentName = Interpreter.popBackStr(para);
        String beginCallback = Interpreter.popBackStr(para);
        String moveCallback = Interpreter.popBackStr(para);
        String endCallback = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), componentName);
        if (gobj == null || gobj instanceof GFrame) {
            return null;
        }

        GFlyListener current = gobj.getFlyListener();
        if (isEmpty(beginCallback) && isEmpty(moveCallback) && isEmpty(endCallback)) {
            if (current instanceof ScriptDragListener) {
                gobj.setFlyListener(((ScriptDragListener) current).delegate);
            }
            return null;
        }

        String actualName = gobj.getName() == null ? componentName : gobj.getName();
        ScriptDragCallback begin = new ScriptDragCallback(gobj.getForm(), actualName, beginCallback);
        ScriptDragCallback move = new ScriptDragCallback(gobj.getForm(), actualName, moveCallback);
        ScriptDragCallback end = new ScriptDragCallback(gobj.getForm(), actualName, endCallback);
        if (current instanceof ScriptDragListener) {
            ((ScriptDragListener) current).setCallbacks(begin, move, end);
        } else {
            gobj.setFlyListener(new ScriptDragListener(current, begin, move, end));
        }
        return null;
    }

    /**
     * isDragging(componentName): returns 1 while xgui is showing this object as
     * the active flying object, otherwise 0.
     */
    public DataType isDragging(ArrayList<DataType> para) {
        String componentName = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), componentName);
        return Interpreter.getCachedInt(gobj != null && gobj.isFlying() ? 1 : 0);
    }

    /**
     * getComponentAt(x, y): returns the name of the topmost visible component
     * under the given pointer position, or an empty string if it has no name.
     */
    public DataType getComponentAt(ArrayList<DataType> para) {
        int x = Interpreter.popBackInt(para);
        int y = Interpreter.popBackInt(para);
        GObject gobj = findVisibleComponentAt(formHolder.getForm(), x, y);
        String name = gobj == null || gobj.getName() == null ? "" : gobj.getName();
        return Interpreter.getCachedStr(name);
    }

    private static boolean isEmpty(String value) {
        return value == null || value.trim().length() == 0;
    }

    private static GObject findVisibleComponentAt(GContainer container, float x, float y) {
        if (container == null) return null;
        List<GObject> elements = container.getElements();
        for (int i = elements.size() - 1; i >= 0; i--) {
            GObject child = elements.get(i);
            if (!child.isVisible() || !child.isInArea(x, y)) continue;
            if (child instanceof GContainer) {
                GObject nested = findVisibleComponentAt((GContainer) child, x, y);
                if (nested != null) return nested;
            }
            return child;
        }
        return null;
    }

    private static GContainer findScriptContainer(GForm form, String name) {
        GObject gobj = GToolkit.getComponent(form, name);
        if (gobj instanceof GContainer) return (GContainer) gobj;

        if (GCallBack.getInstance().getApplication() != null) {
            GForm appForm = GCallBack.getInstance().getApplication().getForm();
            if (appForm != form) {
                gobj = GToolkit.getComponent(appForm, name);
                if (gobj instanceof GContainer) return (GContainer) gobj;
            }
        }
        return null;
    }

    private static String quoteScriptString(String value) {
        StringBuilder quoted = new StringBuilder(value.length() + 2);
        quoted.append('"');
        for (int i = 0; i < value.length(); i++) {
            char ch = value.charAt(i);
            if (ch == '\\' || ch == '"') {
                quoted.append('\\').append(ch);
            } else if (ch == '\n') {
                quoted.append("\\n");
            } else if (ch == '\r') {
                quoted.append("\\r");
            } else if (ch == '\t') {
                quoted.append("\\t");
            } else {
                quoted.append(ch);
            }
        }
        quoted.append('"');
        return quoted.toString();
    }

    private static final class ScriptDragCallback {
        private final GForm form;
        private final String containerName;
        private final String callPrefix;
        private final StringBuilder callBuilder = new StringBuilder(80);
        private Interpreter interpreter;

        ScriptDragCallback(GForm form, String componentName, String callback) {
            this.form = form;
            String value = callback == null ? "" : callback.trim();
            int dot = value.indexOf('.');
            if (dot <= 0 || dot >= value.length() - 1) {
                containerName = null;
                callPrefix = null;
                return;
            }
            containerName = value.substring(0, dot).trim();
            String functionName = value.substring(dot + 1).trim();
            if (containerName.length() == 0 || functionName.length() == 0) {
                callPrefix = null;
            } else {
                callPrefix = functionName + "(" + quoteScriptString(componentName) + ",";
            }
        }

        void invoke(float x, float y) {
            if (callPrefix == null) return;
            if (interpreter == null) {
                GContainer scriptContainer = findScriptContainer(form, containerName);
                if (scriptContainer == null) return;
                interpreter = scriptContainer.getInterpreter();
                if (interpreter == null) return;
            }
            callBuilder.setLength(0);
            callBuilder.append(callPrefix).append((int) x).append(',').append((int) y).append(')');
            interpreter.callSub(callBuilder.toString());
        }
    }

    private static final class ScriptDragListener implements GFlyListener {
        private final GFlyListener delegate;
        private ScriptDragCallback beginCallback;
        private ScriptDragCallback moveCallback;
        private ScriptDragCallback endCallback;

        ScriptDragListener(GFlyListener delegate, ScriptDragCallback beginCallback,
                           ScriptDragCallback moveCallback, ScriptDragCallback endCallback) {
            this.delegate = delegate;
            setCallbacks(beginCallback, moveCallback, endCallback);
        }

        void setCallbacks(ScriptDragCallback beginCallback, ScriptDragCallback moveCallback,
                          ScriptDragCallback endCallback) {
            this.beginCallback = beginCallback;
            this.moveCallback = moveCallback;
            this.endCallback = endCallback;
        }

        @Override
        public void flyBegin(GObject gObject, float x, float y) {
            if (delegate != null) delegate.flyBegin(gObject, x, y);
            if (beginCallback != null) beginCallback.invoke(x, y);
        }

        @Override
        public void flying(GObject gObject, float x, float y) {
            if (delegate != null) delegate.flying(gObject, x, y);
            if (moveCallback != null) moveCallback.invoke(x, y);
        }

        @Override
        public void flyEnd(GObject gObject, float x, float y) {
            if (delegate != null) delegate.flyEnd(gObject, x, y);
            if (endCallback != null) endCallback.invoke(x, y);
        }
    }


    /**
     * if no parameter , return form x
     * else return componet
     *
     * @param para
     * @return
     */
    public DataType getX(ArrayList<DataType> para) {
        int left = (int) formHolder.getForm().getX();
        if (!para.isEmpty()) {
            String compont = Interpreter.popBackStr(para);
            GObject go = GToolkit.getComponent(formHolder.getForm(), compont);
            if (go != null) {
                left = (int) go.getX();
            } else {
                left = -1;
            }
        }
        return Interpreter.getCachedInt(left);
    }

    public DataType getY(ArrayList<DataType> para) {
        int top = (int) formHolder.getForm().getY();
        if (!para.isEmpty()) {
            String compont = Interpreter.popBackStr(para);
            GObject go = GToolkit.getComponent(formHolder.getForm(), compont);
            if (go != null) {
                top = (int) go.getY();
            } else {
                top = -1;
            }
        }
        return Interpreter.getCachedInt(top);
    }

    public DataType getW(ArrayList<DataType> para) {
        int w = (int) formHolder.getForm().getW();
        if (!para.isEmpty()) {
            String compont = Interpreter.popBackStr(para);
            GObject go = GToolkit.getComponent(formHolder.getForm(), compont);
            if (go != null) {
                w = (int) go.getW();
            } else {
                w = -1;
            }
        }
        return Interpreter.getCachedInt(w);
    }

    public DataType getH(ArrayList<DataType> para) {
        int h = (int) formHolder.getForm().getH();
        if (!para.isEmpty()) {
            String compont = Interpreter.popBackStr(para);
            GObject go = GToolkit.getComponent(formHolder.getForm(), compont);
            if (go != null) {
                h = (int) go.getH();
            } else {
                h = -1;
            }
        }
        return Interpreter.getCachedInt(h);
    }

    public DataType setCmd(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        String cmd = Interpreter.popBackStr(para);
        GToolkit.setCompCmd(formHolder.getForm(), compont, cmd);
        return null;
    }

    public DataType getCmd(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        String text = GToolkit.getCompCmd(formHolder.getForm(), compont);
        if (text == null) {
            text = "";
        }
        return Interpreter.getCachedStr(text);
    }

    public DataType close(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GToolkit.closeFrame(formHolder.getForm(), compont);
        return null;
    }


    /**
     * closeOther("FRAME")：关闭桌面上除自己外的所有同名 frame（防叠帧兜底；
     * 与 GameScriptLib 内同名实现功能一致，双份共存互不影响——此处供 xgui
     * 构件升级后直接可用）。参数可省略，默认取自己所在帧名。
     */
    public DataType closeOther(ArrayList<DataType> para) {
        Obj xmlobj = (Obj) inp.getGlobalVar(GObject.INTERPRETER_HOLDER_VAR_NAME);
        GObject gobj = (GObject) xmlobj.getVal();
        String name = gobj != null ? gobj.getName() : null;
        if (para != null && !para.isEmpty()) {
            name = Interpreter.popBackStr(para);
        }
        if (name == null || name.isEmpty() || gobj == null) {
            return null;
        }

        java.util.List<GObject> tops = new java.util.ArrayList<>(formHolder.getForm().getElements());
        for (GObject go : tops) {
            if (go == gobj) {
                continue;
            }
            if (name.equals(go.getName())) {
                GToolkit.closeFrame(go);
            }
        }
        return null;
    }


    public DataType getCurSlot(ArrayList<DataType> para) {
        Int val = Interpreter.getCachedInt(0);
        String compont = Interpreter.popBackStr(para);
        GObject go = GToolkit.getComponent(formHolder.getForm(), compont);
        if (go instanceof GViewSlot) {
            val.setVal(((GViewSlot) go).getCurrentSlot());
        }
        return val;
    }

    public DataType showSlot(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject go = GToolkit.getComponent(formHolder.getForm(), compont);
        int slot = Interpreter.popBackInt(para);
        Int time = Interpreter.popBack(para);
        if (go instanceof GViewSlot) {
            ((GViewSlot) go).moveTo(slot, time == null ? 0 : time.getVal());
        }
        Interpreter.putCachedData(time);
        return null;
    }


    public DataType setImgPath(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        String img = Interpreter.popBackStr(para);
        GToolkit.setCompImage(formHolder.getForm(), compont, img);
        return null;
    }


    public DataType getBgImg(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        GImage img = null;
        if (gobj != null) {
            img = gobj.getBgImg();
        }
        return Interpreter.getCachedObj(img);
    }


    public DataType setBgImgPath(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        String imgPath = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        GImage img = GToolkit.getCachedImageFromJar(imgPath);
        if (gobj != null && img != null) {
            gobj.setBgImg(img);
        }
        return null;
    }

    public DataType setImg(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        Object img = Interpreter.popBackObject(para);
        if (img instanceof GImage) {
            GToolkit.setCompImage(formHolder.getForm(), compont, (GImage) img);
        }
        return null;
    }

    public DataType getImg(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GImage img = GToolkit.getCompImage(formHolder.getForm(), compont);
        return Interpreter.getCachedObj(img);
    }

    /**
     * 切换组件 picpara 子图索引（0起），未用 picpara 的组件无效果。可每帧调用做帧动画。
     * setPicIndex(组件名, 索引)
     */
    public DataType setPicIndex(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        int index = Interpreter.popBackInt(para);
        GToolkit.setCompPicIndex(formHolder.getForm(), compont, index);
        return null;
    }

    public DataType getPicIndex(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        int index = GToolkit.getCompPicIndex(formHolder.getForm(), compont);
        return Interpreter.getCachedInt(index);
    }

    public DataType setAttachStr(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        String str1 = Interpreter.popBackStr(para);
        GToolkit.setCompAttachment(formHolder.getForm(), compont, str1);
        return null;
    }

    public DataType getAttachStr(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        String text = GToolkit.getCompAttachment(formHolder.getForm(), compont);
        return Interpreter.getCachedStr(text);
    }


    public DataType setAttachInt(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        int val = Interpreter.popBackInt(para);
        GToolkit.setCompAttachment(formHolder.getForm(), compont, Integer.valueOf(val));
        return null;
    }

    public DataType getAttachInt(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        Integer val = GToolkit.getCompAttachment(formHolder.getForm(), compont);
        return Interpreter.getCachedInt(val == null ? 0 : val.intValue());
    }


    public DataType getListIdx(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        int selectIndex = -1;
        if (gobj != null && gobj instanceof GList) {
            selectIndex = ((GList) gobj).getSelectedIndex();
        }
        return Interpreter.getCachedInt(selectIndex);
    }


    public DataType getListText(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        String selectText = "";
        if (gobj != null && gobj instanceof GList && ((GList) gobj).getSelectedIndex() >= 0) {
            selectText = ((GList) gobj).getSelectedItem().getText();
        }
        return Interpreter.getCachedStr(selectText);
    }


    public DataType setListIdx(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        DataType idxD = Interpreter.popBack(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        int idx = -1;
        if (idxD instanceof Int) {
            idx = ((Int) idxD).getValAsInt();
        } else if (idxD instanceof Str) {
            try {
                idx = Integer.parseInt(((Str) idxD).getVal());
            } catch (Exception e) {
            }
        }
        if (gobj != null && gobj instanceof GList) {
            GList list = (GList) gobj;
            if (idx >= 0 && idx < list.getElements().size()) {
                list.setSelectedIndex(idx);
            }
        }
        return null;
    }

    private DataType setImgAlphaStr(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            String alphaStr = Interpreter.popBackStr(para);
            try {
                float alpha = Float.parseFloat(alphaStr);
                if (gobj instanceof GImageItem) {
                    ((GImageItem) gobj).setAlpha(alpha);
                }
            } catch (Exception e) {
            }
        }
        return null;
    }

    private DataType setEnable(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        boolean enable = Interpreter.popBackBool(para);
        GToolkit.setCompEnable(formHolder.getForm(), compont, enable);
        return null;
    }

    private DataType getEnable(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            boolean en = gobj.isEnable();
            return Interpreter.getCachedBool(en);
        }
        return Interpreter.getCachedBool(false);
    }

    private DataType setCheckBox(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        boolean checked = Interpreter.popBackBool(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null && gobj instanceof GCheckBox) {
            ((GCheckBox) gobj).setChecked(checked);
        }
        return null;
    }

    private DataType getCheckBox(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        boolean checked = false;
        if (gobj != null && gobj instanceof GCheckBox) {
            checked = ((GCheckBox) gobj).isChecked();
        }
        return Interpreter.getCachedBool(checked);
    }


    private DataType setScrollBar(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        int fv = Interpreter.popBackInt(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj instanceof GScrollBar) {
            ((GScrollBar) gobj).setPos(fv / 100f);
        }
        return null;
    }

    private DataType getScrollBar(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        float fv;
        if (gobj instanceof GScrollBar) {
            fv = ((GScrollBar) gobj).getPos();
        } else {
            fv = 0f;
        }
        int v = (int) (fv * 100);
        return Interpreter.getCachedInt(v);
    }


    private DataType setMenuMarkIndex(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        int fv = Interpreter.popBackInt(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj instanceof GMenu) {
            ((GMenu) gobj).setMarkIndex(fv);
        }
        return null;
    }

    private DataType getMenuMarkIndex(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        int fv;
        if (gobj instanceof GMenu) {
            fv = ((GMenu) gobj).getMarkIndex();
        } else {
            fv = -1;
        }
        return Interpreter.getCachedInt(fv);
    }

    private DataType setSwitch(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        boolean checked = Interpreter.popBackBool(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj instanceof GSwitch) {
            ((GSwitch) gobj).setSwitcher(checked);
        }
        return null;
    }

    private DataType getSwitch(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        boolean checked = false;
        if (gobj instanceof GSwitch) {
            checked = ((GSwitch) gobj).getSwitcher();
        }
        return Interpreter.getCachedBool(checked);
    }

    private DataType loadXmlUI(ArrayList<DataType> para) {
        String uipath = Interpreter.popBackStr(para);
        XmlExtAssist xmlExtAssist = null;
        if (!para.isEmpty()) {
            Object sobj = Interpreter.popBackObject(para);
            if (sobj instanceof XmlExtAssist) {
                xmlExtAssist = (XmlExtAssist) sobj;
            }
        }
        XEventHandler eventHandler = null;
        if (!para.isEmpty()) {
            Object sobj = Interpreter.popBackObject(para);
            if (sobj instanceof XEventHandler) {
                eventHandler = (XEventHandler) sobj;
            }
        }

        String xmlStr = GToolkit.readFileFromJarAsString(uipath, "utf-8");
        UITemplate uit = new UITemplate(xmlStr);
        String s = uit.parse();
        //System.out.println(s);
        XObject xobj = XContainer.parseXml(s, xmlExtAssist);
        if (xobj instanceof XContainer) {
            ((XContainer) xobj).build((int) formHolder.getForm().getW(), (int) formHolder.getForm().getH(), eventHandler);
        }
        GToolkit.showFrame(xobj.getGui());
        return null;
    }

    public DataType uiExist(ArrayList<DataType> para) {
        boolean w = false;
        if (!para.isEmpty()) {
            String compont = Interpreter.popBackStr(para);
            GObject go = GToolkit.getComponent(formHolder.getForm(), compont);
            w = (go != null);
        }
        return Interpreter.getCachedBool(w);
    }


    public DataType showBar(ArrayList<DataType> para) {
        String msg = Interpreter.popBackStr(para);
        GForm.addMessage(msg);
        return null;
    }

    public DataType showMsg(ArrayList<DataType> para) {
        String msg = Interpreter.popBackStr(para);
        boolean focusSensitive = para.isEmpty() ? false : Interpreter.popBackBool(para);
        String callback = para.isEmpty() ? null : Interpreter.popBackStr(para);
        String callbackPara = para.isEmpty() ? "" : Interpreter.popBackStr(para);

        GFrame f = GToolkit.getMsgFrame(formHolder.getForm(), AppManager.getInstance().getString("Message"), msg);
        if (!focusSensitive) {
            f.setFocusListener(null);
        }
        if (callback != null && !callback.isEmpty()) {
            GButton bt = GToolkit.getComponent(f, GToolkit.NAME_MSGFRAME_OK);
            bt.setActionListener((obj) -> {
                doCallback(formHolder.getForm(), callback, callbackPara);
            });
        }
        GToolkit.showFrame(f);
        formHolder.getForm().flush();
        return null;
    }

    /** showFileChooser(title, "CONTAINER.callback"); callback receives a file path or an empty string. */
    public DataType showFileChooser(ArrayList<DataType> para) {
        String title = Interpreter.popBackStr(para);
        String callback = Interpreter.popBackStr(para);
        int dot = callback == null ? -1 : callback.indexOf('.');
        if (dot <= 0 || dot == callback.length() - 1) {
            SysLog.warn("showFileChooser callback must be CONTAINER.function");
            return null;
        }
        String containerName = callback.substring(0, dot);
        String functionName = callback.substring(dot + 1);
        GForm form = formHolder.getForm();
        GFrame chooser = GToolkit.getFileChooser(form, title, null, null,
                form.getW() * 0.8f, form.getH() * 0.8f, selected -> {
                    File file = selected.getAttachment();
                    String path = file != null && file.isFile() ? file.getAbsolutePath() : "";
                    // The chooser closes after its action returns. Deliver the
                    // callback afterwards so a script can open another dialog.
                    GForm.addCmd(new GCmd(() -> {
                        GContainer container = GToolkit.getComponent(form, containerName);
                        if (container == null || container.isDestroyed()) return;
                        Interpreter inp = container.getInterpreter();
                        if (inp == null) return;
                        // Pass the path as a script value, not as script source.
                        inp.putGlobalVar("fileChooserCallbackPath", Interpreter.getCachedStr(path));
                        inp.callSub(functionName + "(fileChooserCallbackPath)");
                    }));
                    GForm.flush();
                }, null);
        GToolkit.showFrame(chooser);
        GForm.flush();
        return null;
    }

    public DataType showConfirm(ArrayList<DataType> para) {
        String msg = Interpreter.popBackStr(para);
        String callback = Interpreter.popBackStr(para);
        GFrame f = GToolkit.getConfirmFrame(
                formHolder.getForm(),
                AppManager.getInstance().getString("Message"),
                msg,
                AppManager.getInstance().getString("Ok"),
                (obj) -> {
                    if (callback != null) {
                        if (callback.contains(".")) {
                            doCallback(formHolder.getForm(), callback, "1");
                        } else {
                            SysLog.info("showConfirm callback format \"PAN.subname\" ,but : " + callback);
                        }
                    }
                    obj.getFrame().close();
                },
                AppManager.getInstance().getString("Cancel"),
                (obj) -> {
                    if (callback != null) {
                        if (callback.contains(".")) {
                            doCallback(formHolder.getForm(), callback, "0");
                        } else {
                            SysLog.info("showConfirm callback format \"PAN.subname\" ,but : " + callback);
                        }
                    }
                    obj.getFrame().close();
                });
        GToolkit.showFrame(f);
        formHolder.getForm().flush();
        return null;
    }

    public DataType showInput(ArrayList<DataType> para) {
        String msg = Interpreter.popBackStr(para);
        String callback = Interpreter.popBackStr(para);
        GFrame f = GToolkit.getInputFrame(
                formHolder.getForm(),
                AppManager.getInstance().getString("Message"),
                msg,
                "",
                "",
                AppManager.getInstance().getString("Ok"),
                (obj) -> {
                    if (callback != null) {
                        if (callback.contains(".")) {
                            doCallback(formHolder.getForm(), callback, "1,\"" + GToolkit.getCompText(formHolder.getForm(), GToolkit.NAME_INPUTFRAME_TEXTFIELD) + "\"");
                        } else {
                            SysLog.info("showInput callback format \"PAN.subname\" ,but : " + callback);
                        }
                    }
                    obj.getFrame().close();
                },
                AppManager.getInstance().getString("Cancel"),
                (obj) -> {
                    if (callback != null) {
                        if (callback.contains(".")) {
                            doCallback(formHolder.getForm(), callback, "0,\"" + GToolkit.getCompText(formHolder.getForm(), GToolkit.NAME_INPUTFRAME_TEXTFIELD) + "\"");
                        } else {
                            SysLog.info("showInput callback format \"PAN.subname\" ,but : " + callback);
                        }
                    }
                    obj.getFrame().close();
                });
        GToolkit.showFrame(f);
        formHolder.getForm().flush();
        return null;
    }


    private DataType insertText(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        int pos = Interpreter.popBackInt(para);
        String str = Interpreter.popBackStr(para);
        if (gobj instanceof GTextObject) {
            ((GTextObject) gobj).insertTextByIndex(pos, str);
        }
        return null;
    }

    private DataType deleteText(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        int pos = Interpreter.popBackInt(para);
        int pos1 = Interpreter.popBackInt(para);
        if (gobj instanceof GTextObject) {
            ((GTextObject) gobj).deleteTextRange(pos, pos1);
        }
        return null;
    }

    private DataType getCaretPos(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        int index = 0;
        if (gobj != null && gobj instanceof GTextObject) {
            index = ((GTextObject) gobj).getCaretIndex();
        }
        return Interpreter.getCachedInt(index);
    }

    private DataType showTitle(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null && gobj instanceof GFrame) {
            boolean show = Interpreter.popBackBool(para);
            ((GFrame) gobj).setTitleShow(show);
        }
        return null;
    }

    private DataType showSubFrame(ArrayList<DataType> para) {
        String framePath = Interpreter.popBackStr(para);
        GToolkit.showSubrame(framePath);
        return null;
    }

    private DataType setBgImg(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            String imgpath = Interpreter.popBackStr(para);
            gobj.setBgImg(GToolkit.getCachedImageFromJar(imgpath));
            if (!para.isEmpty()) {
                String alphaStr = Interpreter.popBackStr(para);
                float f = Float.parseFloat(alphaStr);
                gobj.setBgImgAlpha(f);
            }
        }
        return null;
    }

    private DataType setVisible(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            boolean show = Interpreter.popBackBool(para);
            gobj.setVisible(show);
        }
        return null;
    }

    private DataType getVisible(ArrayList<DataType> para) {
        String compont = Interpreter.popBackStr(para);
        GObject gobj = GToolkit.getComponent(formHolder.getForm(), compont);
        if (gobj != null) {
            boolean show = gobj.isVisible();
            return Interpreter.getCachedBool(show);
        }
        return Interpreter.getCachedBool(false);
    }

    private DataType httpRequestImpl(String href, String postData, String callback, boolean async) {

        if (href != null) {
            try {
                URL url = new URL(href);
            } catch (Exception e) {
                if (async) {//异步要交给主线程执行，因为实践中出现死锁，GContainer 的elements 同步比较多，多线程死锁
                    GCmd cmd = new GCmd(
                            () -> {
                                doHttpCallback(formHolder.getForm(), callback, href, -1, "url format error");
                            });
                    GDesktop.addCmd(cmd);
                } else {
                    doHttpCallback(formHolder.getForm(), callback, href, -1, "url format error");
                }
                return null;
            }

            MiniHttpClient hc = new MiniHttpClient(href, null, new MiniHttpClient.DownloadCompletedHandle() {
                @Override
                public void onCompleted(MiniHttpClient client, String url, byte[] data) {
                    if (data != null) {
                        try {
                            JsonParser<HttpRequestReply> jp = new JsonParser();
                            HttpRequestReply msg = jp.deserial(new String(data, "UTF-8"), HttpRequestReply.class);
                            if (async) {//异步要交给主线程执行，因为实践中出现死锁，GContainer 的elements 同步比较多，多线程死锁
                                GCmd cmd = new GCmd(
                                        () -> {
                                            doHttpCallback(formHolder.getForm(), callback, url, msg.getCode(), msg.getReply());
                                        });
                                GForm.addCmd(cmd);
                                GForm.flush();
                            } else {
                                doHttpCallback(formHolder.getForm(), callback, url, msg.getCode(), msg.getReply());
                            }
                        } catch (Exception e) {
                            e.printStackTrace();
                        }
                    }
                }
            });
            if (postData != null) {
                hc.setPostData(postData);
                hc.setHeader("Content-Type", "application/x-www-form-urlencoded");
            }
            if (async) {
                hc.setProgressListener(new MiniHttpClient.ProgressListener() {
                    @Override
                    public void onProgress(MiniHttpClient client, int progress) {
                        showProgressBar(formHolder.getForm(), progress);
                    }
                });
                hc.start();
            } else {
                hc.run();
            }
        }
        return null;
    }


    public DataType httpGetSync(ArrayList<DataType> para) {
        if (para.size() < 1) {
            SysLog.error("call sub error: httpGetSync(url,callback)");
            return null;
        }
        String href = Interpreter.popBackStr(para);
        String callback = para.isEmpty() ? null : Interpreter.popBackStr(para);
        return httpRequestImpl(href, null, callback, false);
    }

    public DataType httpGet(ArrayList<DataType> para) {
        if (para.size() < 1) {
            SysLog.error("call sub error: httpGet(url,callback)");
            return null;
        }
        String href = Interpreter.popBackStr(para);
        String callback = para.isEmpty() ? null : Interpreter.popBackStr(para);
        return httpRequestImpl(href, null, callback, true);
    }

    public DataType httpPostSync(ArrayList<DataType> para) {
        if (para.size() < 2) {
            SysLog.error("call sub error: httpPostSync(url,postdata,callback)");
            return null;
        }
        String href = Interpreter.popBackStr(para);
        String postData = Interpreter.popBackStr(para);
        String callback = para.isEmpty() ? null : Interpreter.popBackStr(para);
        return httpRequestImpl(href, postData, callback, false);
    }

    public DataType httpPost(ArrayList<DataType> para) {
        if (para.size() < 2) {
            SysLog.error("call sub error: httpPost(url,postdata,callback)");
            return null;
        }
        String href = Interpreter.popBackStr(para);
        String postData = Interpreter.popBackStr(para);
        String callback = para.isEmpty() ? null : Interpreter.popBackStr(para);
        return httpRequestImpl(href, postData, callback, true);
    }

    /**
     * 在工作线程调用原生方法，再把结果排回 GUI 命令队列。
     * 第三方授权会暂停当前应用并等待外部 App 回跳，不能在 GUI 线程同步等待。
     */
    public DataType remoteMethodCallAsync(ArrayList<DataType> para) {
        if (para.size() < 2) {
            SysLog.error("call sub error: remoteMethodCallAsync(json,callback)");
            return null;
        }
        String json = Interpreter.popBackStr(para);
        String callback = Interpreter.popBackStr(para);
        GForm form = formHolder.getForm();
        new Thread(() -> {
            int code = 0;
            String reply;
            try {
                reply = Glfm.glfmRemoteMethodCall(json);
                if (reply == null) {
                    reply = "";
                }
                if (reply.indexOf("nativeAuthPending") >= 0) {
                    String pollJson = "{\"className\":\"org.minijvm.activity.JvmNativeActivity\","
                            + "\"methodDesc\":\"thirdPartyAuthResult()Ljava/util/Map;\","
                            + "\"paraJson\":\"[]\",\"insJson\":null}";
                    long deadline = System.currentTimeMillis() + 180000L;
                    while (reply.indexOf("nativeAuthPending") >= 0
                            && System.currentTimeMillis() < deadline) {
                        Thread.sleep(100L);
                        reply = Glfm.glfmRemoteMethodCall(pollJson);
                        if (reply == null) {
                            reply = "";
                        }
                    }
                    if (reply.indexOf("nativeAuthPending") >= 0) {
                        code = -2;
                        reply = "第三方授权结果等待超时，请重新授权";
                    }
                }
            } catch (Exception e) {
                e.printStackTrace();
                code = -1;
                reply = e.getMessage() == null ? "remote method call failed" : e.getMessage();
            }
            final int callbackCode = code;
            final String callbackReply = reply;
            GForm.addCmd(new GCmd(() ->
                    doHttpCallback(form, callback, "native://remoteMethodCall",
                            callbackCode, callbackReply)));
            GForm.flush();
        }, "remote-method-call").start();
        return null;
    }

    public DataType urlGetAsString(ArrayList<DataType> para) {
        if (para.size() < 1) {
            SysLog.error("call sub error: urlGetAsString(url)");
            return null;
        }
        String href = Interpreter.popBackStr(para);
        try {
            URL url = new URL(href);
            URLConnection conn = url.openConnection();
            conn.connect();
            InputStream is = conn.getInputStream();
            byte[] data = new byte[is.available()];
            is.read(data);
            return Interpreter.getCachedStr(new String(data, "utf-8"));
        } catch (Exception e) {
            e.printStackTrace();
        }
        return Interpreter.getCachedStr("");
    }

    public DataType setClipboard(ArrayList<DataType> para) {
        if (para.size() < 1) {
            SysLog.error("call sub error: setClipboard(url)");
            return null;
        }
        String str = Interpreter.popBackStr(para);
        Glfw.glfwSetClipboardString(GCallBack.getInstance().getDisplay(), str);
        Glfm.glfmSetClipBoardContent(str);
        return null;
    }

    public DataType getClipboard(ArrayList<DataType> para) {
        String s = Glfw.glfwGetClipboardString(GCallBack.getInstance().getDisplay());
        if (s == null) s = Glfm.glfmGetClipBoardContent();
        if (s == null) s = "";
        return Interpreter.getCachedStr(s);
    }

    public DataType getVersion(ArrayList<DataType> para) {
        String jarName = Interpreter.popBackStr(para);
        String ver = "";
        if (jarName != null) {
            ver = AppLoader.getApplicationVersion(jarName);
        }
        return Interpreter.getCachedStr(ver);
    }

    public DataType getMiniPackVersion(ArrayList<DataType> para) {
        String jarName = Interpreter.popBackStr(para);
        String ver = "";
        if (jarName != null) {
            ver = AppLoader.getBaseInfo("cver");
        }
        return Interpreter.getCachedStr(ver);
    }

    public DataType compareVersion(ArrayList<DataType> para) {
        String v1 = Interpreter.popBackStr(para);
        String v2 = Interpreter.popBackStr(para);
        int ret = AppLoader.compareVersions(v1, v2);
        return Interpreter.getCachedInt(ret);
    }

    public DataType getApp(ArrayList<DataType> para) {
        return Interpreter.getCachedObj(formHolder.getForm().getApp());
    }

    public DataType getAppId(ArrayList<DataType> para) {
        return Interpreter.getCachedStr(formHolder.getForm().getApp().getAppId());
    }

    public DataType closeApp(ArrayList<DataType> para) {
        formHolder.getForm().getApp().closeApp();
        return Interpreter.getCachedInt(0);
    }

    public DataType pauseApp(ArrayList<DataType> para) {
        formHolder.getForm().getApp().pauseApp();
        return Interpreter.getCachedInt(0);
    }

    private DataType getJarConfig(ArrayList<DataType> para) {
        String K = Interpreter.popBackStr(para);
        String V = formHolder.getForm().getApp().getJarConfig(K);
        return Interpreter.getCachedStr(V);
    }

    public DataType getDisplay(ArrayList<DataType> para) {
        return Interpreter.getCachedInt(GCallBack.getInstance().getDisplay());
    }

    public DataType setScreenSaver(ArrayList<DataType> para) {
        boolean b = Interpreter.popBackBool(para);
        Glfm.glfmSetScreenSaverEnabled(GCallBack.getInstance().getDisplay(), b);
        return null;
    }

    public DataType isScreenSaver(ArrayList<DataType> para) {
        boolean b = Glfm.glfmIsScreenSaverEnabled(GCallBack.getInstance().getDisplay());
        return Interpreter.getCachedBool(b);
    }

    public DataType setScreenBrightness(ArrayList<DataType> para) {
        int v = Interpreter.popBackInt(para);
        float v2;
        try {
            v2 = v / 100.0f;
        } catch (Exception e) {
            return null;
        }
        Glfm.glfmSetScreenBrightness(GCallBack.getInstance().getDisplay(), v2);
        return null;
    }

    public DataType getScreenBrightness(ArrayList<DataType> para) {
        float v = Glfm.glfmGetScreenBrightness(GCallBack.getInstance().getDisplay());
        int v2 = (int) (v * 100);
        return Interpreter.getCachedInt(v2);
    }
}
