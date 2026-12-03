/* SPDX-License-Identifier: MIT */

package org.mini.layout;

import org.mini.gui.GButton;
import org.mini.gui.GFrame;
import org.mini.gui.GObject;
import org.mini.layout.loader.XmlExtAssist;
import org.xmlpull.v1.KXmlParser;

/** A normal XML button that closes its nearest enclosing frame. */
public class XCloseButton extends XButton {

    public static final String XML_NAME = "closebutton";

    public XCloseButton(XContainer parent) {
        super(parent);
    }

    @Override
    public String getXmlTag() {
        return XML_NAME;
    }

    @Override
    public void parse(KXmlParser parser, XmlExtAssist assist) throws Exception {
        super.parse(parser, assist);
        if (text == null || text.trim().length() == 0) {
            setText("×");
        }
    }

    @Override
    protected <T extends GObject> T createGuiImpl() {
        return (T) new FrameCloseButton(getAssist().getForm(), text, x, y, width, height);
    }

    @Override
    protected void createAndSetGui() {
        super.createAndSetGui();
        XFrame owner = findFrame();
        button.setVisible(!hidden && (owner == null || owner.closable));
    }

    private XFrame findFrame() {
        XContainer container = parent;
        XTitleBar titleBar = null;
        while (container != null) {
            if (container instanceof XTitleBar) {
                titleBar = (XTitleBar) container;
            }
            if (container instanceof XFrame) {
                XFrame frame = (XFrame) container;
                return titleBar != null && frame.titleBar == titleBar ? frame : null;
            }
            container = container.parent;
        }
        return null;
    }

    private class FrameCloseButton extends GButton {
        FrameCloseButton(org.mini.gui.GForm form, String text, float x, float y, float w, float h) {
            super(form, text, x, y, w, h);
        }

        @Override
        protected void doAction() {
            XFrame owner = findFrame();
            GFrame frame = owner == null ? null : owner.frame;
            if (!isEnable() || frame == null || !frame.isClosable()) {
                return;
            }
            super.doAction();
            if (frame.isClosable()) {
                frame.close();
            }
        }
    }
}
