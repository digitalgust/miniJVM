/* SPDX-License-Identifier: MIT */

package org.mini.layout;

import org.mini.gui.GFrame;
import org.mini.gui.GObject;
import org.mini.gui.GToolkit;


/**
 *
 */
public class XFrame
        extends XContainer {

    static public final String XML_NAME = "frame";

    protected GFrame frame;

    protected String title;
    protected String titleBgPic;
    protected float titleBgPicAlpha = GObject.DEFAULT_BG_ALPHA;
    protected String viewBgPic;
    protected float viewBgPicAlpha = GObject.DEFAULT_BG_ALPHA;
    protected String onTickScript;
    boolean closable = true;
    boolean titleShow = true;
    boolean titleTextShow = true;
    boolean titleTextShowSpecified;
    protected XTitleBar titleBar;


    public XFrame(XContainer parent) {
        super(parent);
    }

    protected void parseMoreAttribute(String attName, String attValue) {
        attName = attName.toLowerCase();
        super.parseMoreAttribute(attName, attValue);
        if (attName.equals("closable")) {
            closable = "0".equals(attValue) ? false : true;
        } else if (attName.equals("titleshow")) {
            titleShow = "0".equals(attValue) ? false : true;
        } else if (attName.equals("titletextshow")) {
            titleTextShow = "0".equals(attValue) ? false : true;
            titleTextShowSpecified = true;
        } else if (attName.equals("title")) {
            title = attValue;
        } else if (attName.equals("titlebgpic")) {
            titleBgPic = attValue;
        } else if (attName.equals("titlebgpicalpha")) {
            titleBgPicAlpha = Float.valueOf(attValue);
        } else if (attName.equals("viewbgpic")) {
            viewBgPic = attValue;
        } else if (attName.equals("viewbgpicalpha")) {
            viewBgPicAlpha = Float.valueOf(attValue);
        } else if (attName.equals("ontick")) {
            onTickScript = attValue;
        }
    }

    public String getXmlTag() {
        return XML_NAME;
    }

    @Override
    protected void addParsedChild(XObject child) {
        if (child instanceof XTitleBar) {
            if (titleBar != null) {
                throw new IllegalArgumentException("frame supports only one <titlebar>");
            }
            titleBar = (XTitleBar) child;
        } else {
            super.addParsedChild(child);
        }
    }

    @Override
    public XObject find(String componentName) {
        XObject found = super.find(componentName);
        if (found != null) return found;
        return titleBar == null ? null : titleBar.find(componentName);
    }

    @Override
    protected void resetBoundle() {
        super.resetBoundle();
        if (titleBar != null) titleBar.resetBoundle();
    }

    protected int getTrialViewH() {
        int tmpViewH = super.getTrialViewH();
        if (tmpViewH != XDef.NODEF) {
            return tmpViewH - (int) (titleShow ? (int) GFrame.TITLE_HEIGHT : 0);
        }
        return tmpViewH;
    }

    protected void preAlignVertical() {
        super.preAlignVertical();
        if (y == XDef.NODEF) {
            if (raw_yPercent != XDef.NODEF && parent != null && parent.getTrialViewH() != XDef.NODEF) {
                y = raw_yPercent * parent.getTrialViewH() / 100;
            } else {
                y = 0;
            }
        }
        if (titleBar != null && frame != null) {
            boolean reserveNativeClose = closable && (titleBar.isHidden() || !titleBar.hasVisibleCloseButton());
            int titleW = Math.max(0, (int) frame.getTitlePanel().getW() - (reserveNativeClose ? 30 : 0));
            int titleH = Math.max(0, (int) GFrame.TITLE_HEIGHT);
            titleBar.buildForFrame(titleW, titleH);
            GObject titleBarGui = titleBar.getGui();
            if (titleBarGui != null) {
                frame.addTitleComponent(titleBarGui);
            }
        }
    }

    protected void preAlignHorizontal() {
        super.preAlignHorizontal();
        if (x == XDef.NODEF) {
            if (raw_xPercent != XDef.NODEF && parent != null && parent.getTrialViewH() != XDef.NODEF) {
                x = raw_xPercent * parent.getTrialViewW() / 100;
            } else {
                x = 0;
            }
        }
    }

    /**
     * how pix viewW less than width
     *
     * @return
     */
    protected int getDiff_viewW2Width() {
        return 4;
    }

    /**
     * how pix viewH less than height
     *
     * @return
     */
    protected int getDiff_ViewH2Height() {
        return 4;
    }

    protected <T extends GObject> T createGuiImpl() {
        return (T) new GFrame(getAssist().getForm(), title, x, y, width, height);
    }

    protected void createAndSetGui() {
        if (frame == null) {
            frame = createGuiImpl();
            initGuiMore();
            frame.setClosable(closable);
            frame.getTitlePanel().setBgImg(getAssist().loadImage(titleBgPic));
            frame.getTitlePanel().setBgImgAlpha(titleBgPicAlpha);
            frame.getView().setBgImg(getAssist().loadImage(viewBgPic));
            frame.getView().setBgImgAlpha(viewBgPicAlpha);
            frame.setTitleShow(titleShow);
            boolean customTitleBar = titleBar != null && !titleBar.isHidden();
            frame.setTitleTextShow(titleTextShowSpecified ? titleTextShow : !customTitleBar);
            frame.setNativeCloseButtonVisible(!customTitleBar || !titleBar.hasVisibleCloseButton());
            frame.setOnTickScript(onTickScript);
        } else {
            frame.setLocation(x, y);
            frame.setSize(width, height);
            boolean customTitleBar = titleBar != null && !titleBar.isHidden();
            frame.setTitleTextShow(titleTextShowSpecified ? titleTextShow : !customTitleBar);
            frame.setNativeCloseButtonVisible(!customTitleBar || !titleBar.hasVisibleCloseButton());
        }
        super.createAndSetGui();
    }

    protected boolean isFreeObj() {
        return true;
    }

    @Override
    public GObject getGui() {
        return frame;
    }

    /**
     *
     */
    public void cancel() {
    }

}
