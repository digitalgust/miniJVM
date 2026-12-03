/* SPDX-License-Identifier: MIT */

package org.mini.layout;

/** XML container whose children are placed in a frame's title panel. */
public class XTitleBar extends XPanel {

    public static final String XML_NAME = "titlebar";

    public XTitleBar(XContainer parent) {
        super(parent);
    }

    @Override
    protected String getXmlTag() {
        return XML_NAME;
    }

    void buildForFrame(int width, int height) {
        build(width, height, getAssist().getEventHandler());
    }

    boolean hasVisibleCloseButton() {
        return hasVisibleCloseButton(this);
    }

    private boolean hasVisibleCloseButton(XContainer container) {
        if (container.isHidden()) return false;
        for (int i = 0; i < container.children.size(); i++) {
            XObject child = container.children.get(i);
            if (child instanceof XCloseButton && !child.isHidden()) {
                return true;
            }
            if (child instanceof XContainer && hasVisibleCloseButton((XContainer) child)) {
                return true;
            }
        }
        return false;
    }
}
