/* SPDX-License-Identifier: MIT */

/*
 * To change this license header, choose License Headers in Project Properties.
 * To change this template file, choose Tools | Templates
 * and open the template in the editor.
 */
package org.mini.apploader;

import org.mini.glfm.Glfm;
import org.mini.gui.*;
import org.mini.gui.callback.GCallBack;
import org.mini.gui.callback.GDesktop;
import org.mini.gui.event.GNotifyListener;
import org.mini.gui.gscript.EnvVarProvider;
import org.mini.gui.style.GStyleBright;
import org.mini.gui.style.GStyleDark;
import org.mini.http.MiniHttpClient;
import org.mini.http.MiniHttpServer;
import org.mini.layout.XContainer;
import org.mini.layout.XEventHandler;
import org.mini.layout.guilib.GuiScriptLib;
import org.mini.layout.loader.UITemplate;
import org.mini.layout.loader.XmlExtAssist;
import org.mini.layout.loader.XuiAppHolder;
import org.mini.nanovg.Nanovg;

import java.io.*;
import java.util.*;

/**
 * @author Gust
 */
public final class AppManager extends GApplication implements XuiAppHolder {
    public static final String POLICY_URL = "POLICY_URL";
    public static final String DISCOVERY_URL = "DISCOVERY_URL";
    public static final String ACCOUNT_BASE_URL = "ACCOUNT_BASE_URL";

    static final String APP_NAME_LABEL = "APP_NAME_LABEL";
    static final String APP_ICON_ITEM = "APP_ICON_ITEM";
    static final String APP_RUN_BTN = "APP_RUN_BTN";
    static final String APP_STOP_BTN = "APP_STOP_BTN";
    static final String APP_DESC_LABEL = "APP_DESC_LABEL";
    static final String APP_UPGRADE_BTN = "APP_UPGRADE_BTN";
    static final String APP_DELETE_BTN = "APP_DELETE_BTN";

    static final String STR_PLUGIN = "PLUGIN";
    static final String STR_DISCOVERY = "DISCOVERY";
    static final String STR_MY = "MY";
    static final String STR_EXIT = "STR_EXIT";
    static final String STR_SETTING = "SETTING";
    static final String STR_TITLE = "PLUGIN MANAGER";
    static final String STR_START_WEB_SRV_FOR_UPLOAD = "STR_START_WEB_SRV_FOR_UPLOAD";
    static final String STR_DOWN_APP_FROM_WEB = "STR_DOWN_APP_FROM_WEB";
    static final String STR_DOWNLOAD = "STR_DOWNLOAD";
    static final String STR_START = "STR_START";
    static final String STR_STOP = "STR_STOP";
    static final String STR_CLOSE = "STR_CLOSE";
    static final String STR_WEB_LISTEN_ON = "STR_WEB_LISTEN_ON";
    static final String STR_APP_LIST = "STR_APP_LIST";
    static final String STR_BACK = "STR_BACK";
    static final String STR_RUN = "STR_RUN";
    static final String STR_SET_AS_BOOT = "STR_SET_AS_BOOT";
    static final String STR_UPGRADE = "STR_UPGRADE";
    static final String STR_DELETE = "STR_DELETE";
    static final String STR_VERSION = "STR_VERSION";
    static final String STR_UPGRADE_URL = "STR_UPGRADE_URL";
    static final String STR_FILE_SIZE = "STR_FILE_SIZE";
    static final String STR_FILE_DATE = "STR_FILE_DATE";
    static final String STR_DESC = "STR_DESC";
    static final String STR_SERVER_STARTED = "STR_SERVER_STARTED";
    static final String STR_SERVER_STOPED = "STR_SERVER_STOPED";
    static final String STR_UPLOAD_FILE = "STR_UPLOAD_FILE";
    static final String STR_SUCCESS = "STR_SUCCESS";
    static final String STR_FAIL = "STR_FAIL";
    static final String STR_OPEN_APP_FAIL = "STR_OPEN_APP_FAIL";
    static final String STR_BRIGHT_STYLE = "STR_BRIGHT_STYLE";
    static final String STR_DARK_STYLE = "STR_DARK_STYLE";
    static final String STR_MESSAGE = "STR_MESSAGE";
    static final String STR_CONFIRM_DELETE = "STR_CONFIRM_DELETE";
    static final String STR_APP_NOT_RUNNING = "STR_APP_NOT_RUNNING";
    static final String STR_INSTALL_FROM_LOCAL = "STR_INSTALL_FROM_LOCAL";
    static final String STR_SELECT_FILE = "STR_SELECT_FILE";

    public static final float[] RUNNING_ITEM_COLOR = {0.0f, 0.8f, 0.0f, 1.0f}; //0x00cc00ff;

    static AppManager instance = new AppManager();

    GForm mgrForm;
    float[] inset = new float[4];//top,right,bottom,left
    GViewSlot mainSlot;

    public static String CVERSION = "1.0.0";
    //
    GList appList;
    GViewPort contentView;
    String curSelectedJarName;
    PluginEventHandler eventHandler;
    GHomeButton floatButton;

    MiniHttpServer webServer;
    Map<String, GApplication> runningApps = new HashMap<>();

    GImage runningImg = GImage.createImageFromJar("/res/ui/green.png");
    GImage titleImg = GImage.createImageFromJar("/res/ui/title.png");

    GTextBox logBox;
    static PrintStream systemOutDefault = System.out;
    static PrintStream systemErrDefault = System.err;
    static InputStream systemInDefault = System.in;

    //the app would launch after Orientation set success
    String appOri;
    //
    static final int PICK_PHOTO = 101, PICK_CAMERA = 102, PICK_QR = 103, PICK_HEAD = 104;

    static float devW, devH;
    XmlExtAssist assist;
    GContainer webView;

    {
        jarName = "AppManager";//set jar name
    }

    /**
     * @return
     */

    static public AppManager getInstance() {
        return instance;
    }

    /**
     * Applies the HTTP proxy used by Protocol and stores the setting for the next launch.
     * Existing connections keep the proxy settings they read when they were created.
     */
    public static boolean configureHttpProxy(boolean enabled, String host, String port) {
        String proxyHost = host == null ? "" : host.trim();
        String proxyPort = port == null ? "" : port.trim();
        int proxyPortNumber = -1;

        if (enabled) {
            if (!isValidProxyHost(proxyHost)) {
                clearHttpProxyProperties();
                saveHttpProxySettings(true, proxyHost, proxyPort);
                return false;
            }
            try {
                proxyPortNumber = Integer.parseInt(proxyPort);
            } catch (NumberFormatException e) {
                clearHttpProxyProperties();
                saveHttpProxySettings(true, proxyHost, proxyPort);
                return false;
            }
            if (proxyPortNumber < 1 || proxyPortNumber > 65535) {
                clearHttpProxyProperties();
                saveHttpProxySettings(true, proxyHost, proxyPort);
                return false;
            }
        }

        try {
            clearHttpProxyProperties();
            if (enabled) {
                System.setProperty("com.sun.midp.io.http.proxy", proxyHost + ":" + proxyPortNumber);
            }
        } catch (RuntimeException e) {
            clearHttpProxyProperties();
            return false;
        }

        saveHttpProxySettings(enabled, proxyHost,
                enabled ? String.valueOf(proxyPortNumber) : proxyPort);
        return true;
    }

    private static boolean isValidProxyHost(String host) {
        if (host == null || host.length() == 0) return false;
        for (int i = 0; i < host.length(); i++) {
            char ch = host.charAt(i);
            if (ch <= 0x20 || ch == ':' || ch == '/' || ch == '\\') return false;
        }
        return true;
    }

    private static void clearHttpProxyProperties() {
        System.setProperty("com.sun.midp.io.http.proxy", "");
        System.setProperty("com.sun.midp.io.http.proxy.auth", "");
        clearProtocolProxyProperties("http");
        clearProtocolProxyProperties("https");
    }

    private static void clearProtocolProxyProperties(String protocol) {
        System.setProperty(protocol + ".proxyHost", "");
        System.setProperty(protocol + ".proxyPort", "");
        System.setProperty(protocol + ".proxyUser", "");
        System.setProperty(protocol + ".proxyPassword", "");
    }

    private static void saveHttpProxySettings(boolean enabled, String host, String port) {
        savePropertyIfChanged("http_proxy_enabled", enabled ? "1" : "0");
        savePropertyIfChanged("http_proxy_host", host);
        savePropertyIfChanged("http_proxy_port", port);
    }

    private static void savePropertyIfChanged(String key, String value) {
        if (!value.equals(AppLoader.getProperty(key))) {
            AppLoader.setProperty(key, value);
        }
    }

    public final void active() {
        if (GCallBack.getInstance().getApplication() == this) return;

        onResume();

        GCallBack.getInstance().setApplication(this);
        if (curSelectedJarName != null) {
            updateContentViewInfo(curSelectedJarName);
        }
        if (mgrForm != null) {
            mgrForm.setSize(GCallBack.getInstance().getDeviceWidth(), GCallBack.getInstance().getDeviceHeight());
            mainPanelShowLeft();
            reloadAppList();
            refreshShareBadge();
        }
    }

    public void onResume() {
        System.setOut(systemOutDefault);
        System.setErr(systemErrDefault);
        System.setIn(systemInDefault);

        GCallBack.getInstance().setFps(GCallBack.FPS_DEFAULT);

        // 只有在当前方向不是Portrait时才设置
        if (Glfm.glfmGetSupportedInterfaceOrientation(GCallBack.getInstance().getDisplay()) != Glfm.GLFMInterfaceOrientationPortrait) {
            Glfm.glfmSetSupportedInterfaceOrientation(GCallBack.getInstance().getDisplay(), Glfm.GLFMInterfaceOrientationPortrait);
        }
        Glfm.glfmSetDisplayChrome(GCallBack.getInstance().getDisplay(), Glfm.GLFMUserInterfaceChromeNavigationAndStatusBar);

        GLanguage.setCurLang(AppLoader.getDefaultLang());

        setStyle(AppLoader.getGuiStyle());
        GToolkit.setFeel(AppLoader.getGuiFeel());

        if (mgrForm != null) {
            GForm.hideKeyboard(mgrForm);
        }
    }

    private void regStrings() {

        String s = GToolkit.readFileFromJarAsString("/res/lang.json", "utf-8");
        GLanguage.regJsonStrings(getAppId(), s);
    }

    @Override
    public final void onInit() {
        String proxyHost = AppLoader.getProperty("http_proxy_host");
        String proxyPort = AppLoader.getProperty("http_proxy_port");
        boolean proxyEnabled = "1".equals(AppLoader.getProperty("http_proxy_enabled"));
        if (!proxyEnabled) {
            if (proxyHost.length() == 0) proxyHost = "127.0.0.1";
            if (proxyPort.length() == 0) proxyPort = "7897";
        }
        configureHttpProxy(proxyEnabled, proxyHost, proxyPort);

        regStrings();
        onResume();

        mgrForm = loadXmlForm();
        initForm();
        initExplorer();

        //init form
        if (floatButton == null && AppLoader.isShowHome()) {
            floatButton = new GHomeButton();
        }
        GCallBack.getInstance().getDesktop().add(floatButton);

        reloadAppList();
        refreshShareBadge();

        if (AppLoader.isBootRun()) {//如果appinfo.properties中 bootrun=false,则不运行bootjar
            curSelectedJarName = AppLoader.getBootApp() + AppLoader.APP_FILE_EXT;
            runApp();
        }
    }

    /**
     * ==============================================================================
     * GForm that is used to show plugin manager
     * ==============================================================================
     */

    GForm loadXmlForm() {

        final GCallBack ccb = GCallBack.getInstance();
        devW = ccb.getDeviceWidth();
        devH = ccb.getDeviceHeight();

        String xmlStr = "";
        try {
            xmlStr = new String(GToolkit.readFileFromJar("/res/ui/AppManager.xml"), "utf-8");
        } catch (Exception e) {
        }

        // init script environment
        assist = new XmlExtAssist(this);
        updateScriptEnvironment();
        assist.setEnvVarProvider(envVarProvider);

        UITemplate uit = new UITemplate(xmlStr);
        for (String s : uit.getVariable()) {
            uit.setVar(s, getString(s));
        }

        GCallBack.getInstance().getInsets(inset);
        int h = (int) (inset[0]);
        //System.out.println("STATEBAR_HEIGHT " + inset[0] + " , " + inset[1] + " , " + inset[2] + " , " + inset[3]);
        if (h <= 20) {
            h = 20;
        }
        uit.setVar("STATEBAR_HEIGHT", Integer.toString(h));
        h = (int) (inset[2]);
        uit.setVar("NAV_HEIGHT", Integer.toString(h));


        eventHandler = new PluginEventHandler();//使支持openpage, downloadinstall, downloadsave
        XContainer xcon = (XContainer) XContainer.parseXml(uit.parse(), assist);
        xcon.build((int) devW, (int) (devH), eventHandler);
        GForm form = xcon.getGui();
        mainSlot = form.findByName("SLOT_MGR");
        appList = mainSlot.findByName("LIST_APP");
        contentView = mainSlot.findByName("VP_CONTENT");
        logBox = mainSlot.findByName("INPUT_LOG");
        GList langList = mainSlot.findByName("LIST_LANG");
        langList.setSelectedIndex(AppLoader.getDefaultLang());
        GList styleList = mainSlot.findByName("LIST_STYLE");
        if (AppLoader.getGuiStyle() == 0) {
            styleList.setSelectedIndex(0);
        } else {
            styleList.setSelectedIndex(1);
        }
        String url = AppLoader.getDownloadUrl();
        //System.out.println("downloadurl=" + url);
        if (url != null) GToolkit.setCompText(mainSlot, "INPUT_URL", url);

        form.setSizeChangeListener((width, height) -> {
            xcon.reSize(width, height);
//                browser.getWebView().getLayout().reSize(width, height);
            reloadAppList();
        });
        return form;
    }

    public void initForm() {
        //System.out.println("devW :" + devW + ", devH  :" + devH);


        mgrForm.setActiveListener(focused -> {
            if (focused) {
                GDesktop.addCmd(() -> refreshShareBadge());
                GForm.flush();
            }
        });
        mgrForm.setNotifyListener(new GNotifyListener() {
            @Override
            public void onNotify(String key, String val) {
                //System.out.println("[INFO]notify:" + key + "," + val);

            }
        });

        mgrForm.setPickListener((uid, url, data) -> {
            if (data == null && url != null) {
                File f = new File(url);
                if (f.exists()) {
                    try {
                        FileInputStream fis = new FileInputStream(f);
                        data = new byte[(int) f.length()];
                        fis.read(data);
                        fis.close();
                    } catch (IOException ex) {
                        ex.printStackTrace();
                    }
                }
            }
            switch (uid) {

                case PICK_PHOTO:
                case PICK_CAMERA: {

                    if (data != null) {

                    }
                    break;
                }
                case PICK_QR: {

                    break;
                }
                case PICK_HEAD: {
                    if (data != null) {

                    }
                    break;
                }
            }
        });
        int i = AppLoader.getGuiStyle();
        setStyleButton(i);
    }


    public MiniHttpClient.DownloadFileHandle getDownloadCallback() {
        return new MiniHttpClient.DownloadFileHandle() {
            @Override
            public void onCompleted(MiniHttpClient client, String url, File downloadFile) {
                log("Download success " + url + " ,size: " + downloadFile.length());
                GForm.addMessage((downloadFile == null ? getString(STR_FAIL) : getString(STR_SUCCESS)) + " " + getString(STR_DOWNLOAD) + " " + url);
                String jarName = null;
                if (url.lastIndexOf('/') > 0) {
                    jarName = url.substring(url.lastIndexOf('/') + 1);
                    if (jarName.indexOf('?') > 0) {
                        jarName = jarName.substring(0, jarName.indexOf('?'));
                    }
                }
                if (jarName != null && downloadFile != null) {
                    AppLoader.addApp(jarName, downloadFile.getAbsolutePath());
                }
                reloadAppList();
                updateContentViewInfo(jarName);
            }

        };
    }

    private long lastShareScan;
    private volatile long cleanupAfterClose;
    private long cleanupAfterFinalizers;
    private long cleanupAfterIdle;

    void appThreadsClosed() {
        // Let closeApp unwind and the desktop detach the previous form.
        cleanupAfterClose = System.currentTimeMillis() + 1000;
    }

    /** Called by the render loop while the manager is visible. */
    public void pollSharedFiles() {
        long now = System.currentTimeMillis();
        if (cleanupAfterClose != 0 && now >= cleanupAfterClose) {
            cleanupAfterClose = 0;
            cleanupAfterFinalizers = 0;
            cleanupAfterIdle = 0;
            if (runningApps.isEmpty()) {
                GToolkit.releaseAppCaches(mgrForm);
                System.gc();
                // Finalizable images survive the first collection. Allow the
                // render loop to drain texture deletions before reclaiming them.
                cleanupAfterFinalizers = now + 3000;
            }
        } else if (cleanupAfterFinalizers != 0 && now >= cleanupAfterFinalizers) {
            cleanupAfterFinalizers = 0;
            if (runningApps.isEmpty()) {
                System.gc();
                // Unloading class tables can leave loaders alive for one
                // more sweep. Allow Immix's 30s trim cooldown to expire.
                cleanupAfterIdle = now + 32000;
            }
        } else if (cleanupAfterIdle != 0 && now >= cleanupAfterIdle) {
            cleanupAfterIdle = 0;
            if (runningApps.isEmpty()) System.gc();
        }
        if (now - lastShareScan >= 2000) {
            lastShareScan = now;
            refreshShareBadge();
        }
    }

    private static final String SHARE_SEEN_PREFIX = "share.seen.";

    private File shareDirectory() {
        return new File(AppLoader.getShareDirPath());
    }

    private File[] sharedFiles() {
        File dir = shareDirectory();
        if (!dir.exists()) dir.mkdirs();
        File[] all = dir.listFiles(file -> file.isFile() && !file.getName().startsWith(".")
                && !file.getName().endsWith(".part"));
        return all == null ? new File[0] : all;
    }

    private String shareStamp(File file) {
        return file.length() + ":" + file.lastModified();
    }

    private void refreshShareBadge() {
        if (mgrForm == null) return;
        File[] files = sharedFiles();
        int unread = 0;
        Set<String> present = new HashSet<>();
        for (File file : files) {
            String key = SHARE_SEEN_PREFIX + file.getName();
            present.add(key);
            if (!shareStamp(file).equals(getProperty(key))) unread++;
        }
        boolean changed = false;
        Properties props = getConfigProp();
        for (Object key : new ArrayList<Object>(props.keySet())) {
            String name = String.valueOf(key);
            if (name.startsWith(SHARE_SEEN_PREFIX) && !present.contains(name)) {
                props.remove(name);
                changed = true;
            }
        }
        if (changed) AppLoader.savePropFile(getSaveRoot() + "/" + APP_CONFIG_FILE, props);
        GButton button = GToolkit.getComponent(mgrForm, "BT_SHARE");
        if (button != null) button.setBadgeCount(unread);
    }

    private boolean isSharedApp(File file) {
        if (!file.getName().toLowerCase().endsWith(".jar")) return false;
        String entry = AppLoader.getAppConfigWithJarPath(file.getAbsolutePath(), "app");
        if (entry == null || entry.trim().length() == 0) return false;
        return org.mini.zip.Zip.getEntry(file.getAbsolutePath(), entry.trim().replace('.', '/') + ".class") != null;
    }

    private void showShareFiles() {
        final File[] files = sharedFiles();
        Properties props = getConfigProp();
        for (File file : files) props.setProperty(SHARE_SEEN_PREFIX + file.getName(), shareStamp(file));
        AppLoader.savePropFile(getSaveRoot() + "/" + APP_CONFIG_FILE, props);
        refreshShareBadge();
        float width = GCallBack.getInstance().getDeviceWidth() * .92f;
        float height = GCallBack.getInstance().getDeviceHeight() * .65f;
        final GFrame frame = new GFrame(mgrForm, getString("Shared files"), 0, 0, width, height);
        GLabel description = new GLabel(mgrForm, getString("STR_SHARED_FILES_HELP"), 8, 8, width - 16, 58);
        description.setShowMode(GLabel.MODE_MULTI_SHOW);
        frame.add(description);
        final float listTop = 72f;
        if (files.length == 0) frame.add(new GLabel(mgrForm, getString("No shared files"), 10, listTop, width - 20, 30));
        for (int i = 0; i < files.length; i++) {
            final File file = files[i];
            final boolean installable = isSharedApp(file);
            final String installName = file.getName().toLowerCase().endsWith(".jar")
                    ? file.getName().substring(0, file.getName().length() - 4) + ".jar" : file.getName();
            float y = listTop + i * 62f;
            GLabel label = new GLabel(mgrForm, file.getName() + "\n" + getString(installable ? "Installable app" : "Unrecognized file"), 8, y, width - 145, 58);
            label.setShowMode(GLabel.MODE_MULTI_SHOW);
            frame.add(label);
            GButton install = new GButton(mgrForm, getString("Install"), width - 135, y + 10, 60, 35);
            install.setEnable(installable);
            install.setActionListener(button -> {
                if (!file.isFile() || !isSharedApp(file)) {
                    GForm.addMessage(getString("File unavailable"));
                    return;
                }
                Runnable work = () -> {
                    boolean ok = AppLoader.addApp(installName, file.getAbsolutePath());
                    GForm.addMessage(getString(ok ? STR_SUCCESS : STR_FAIL) + " " + file.getName());
                    if (ok) reloadAppList();
                };
                if (AppLoader.isJarExists(installName)) {
                    GFrame confirm = GToolkit.getConfirmFrame(mgrForm, getString(STR_MESSAGE),
                            getString("Replace existing app?") + " " + file.getName(), getString("Install"),
                            obj -> { obj.getFrame().close(); work.run(); }, getString("Cancel"), null);
                    GToolkit.showFrame(confirm);
                } else work.run();
            });
            frame.add(install);
            GButton delete = new GButton(mgrForm, getString(STR_DELETE), width - 70, y + 10, 60, 35);
            delete.setActionListener(button -> {
                GFrame confirm = GToolkit.getConfirmFrame(mgrForm, getString(STR_MESSAGE),
                        getString(STR_CONFIRM_DELETE) + " " + file.getName(), getString(STR_DELETE), obj -> {
                            obj.getFrame().close();
                            if (!file.delete()) GForm.addMessage(getString(STR_FAIL) + " " + file.getName());
                            frame.close();
                            showShareFiles();
                        }, getString("Cancel"), null);
                GToolkit.showFrame(confirm);
            });
            frame.add(delete);
        }
        GToolkit.showFrame(frame);
    }

    void setStyleButton(int i) {
        GButton bt = GToolkit.getComponent(mgrForm, "BT_STYLE");
        if (i == 0) {
            bt.setPreIcon("◑");
        } else {
            bt.setPreIcon("\uD83D\uDD06");
        }
    }

    void initExplorer() {
        webView = GToolkit.getComponent(mgrForm, "TD_DISCOVERY");
    }

    @Override
    public GApplication getApp() {
        return this;
    }

    @Override
    public GContainer getWebView() {
        return webView;
    }


    void reloadAppList() {
        if (appList == null) {
            return;
        }
        appList.clear();
        List<String> list = AppLoader.getAppList();
        if (list != null && list.size() > 0) {
            for (String appName : list) {
                //System.out.println("appName:" + appName);
                if (AppLoader.isJarExists(appName)) {
                    byte[] iconBytes = AppLoader.getApplicationIcon(appName);
                    GImage img = null;
                    if (iconBytes != null) {
                        img = GImage.createImage(iconBytes);
                    }
                    String name = AppLoader.getApplicationName(appName);
                    GListItem item = new GListItem(mgrForm, img, name);
                    if (img == null) {
                        item.setPreIcon("\uD83D\uDCD5");
                    }
                    item.setActionType(GContainer.ACTION_TYPE_SON_ONLY);
                    item.setAttachment(appName);
                    appList.add(item);
                    item.setActionListener(gobj -> {
                        curSelectedJarName = gobj.getAttachment();
                        runApp();
                    });

                    //add label
                    GLabel label = new GLabel(mgrForm, "\uE705", item.getW() - 40, 0, 40, item.getH());
                    label.setAlign(Nanovg.NVG_ALIGN_CENTER | Nanovg.NVG_ALIGN_MIDDLE);
                    item.add(label);
                    label.setActionListener(gobj -> {
                        curSelectedJarName = gobj.getParent().getAttachment();//buttom's attachment
                        updateContentViewInfo(appName);
                        mainPanelShowRight();
                    });

                    //set label color
                    if (runningApps.get(appName) != null) {
                        setListItemColor(item, RUNNING_ITEM_COLOR);
                    }
                }
            }
        }
        GForm.flush();
    }

    void setListItemColor(GListItem item, float[] color) {
        if (item == null || item.getElementSize() == 0) return;
        GLabel infoLab = (GLabel) item.getElements().get(0);
        infoLab.setColor(color);
    }

    void updateContentViewInfo(String jarName) {
        GLabel nameLab = contentView.findByName(APP_NAME_LABEL);
        nameLab.setText(AppLoader.getApplicationName(jarName));
        //
        GTextBox descLab = contentView.findByName(APP_DESC_LABEL);
        String dStr = "-";
        long d = AppLoader.getApplicationFileDate(jarName);
        if (d > 0) {
            dStr = getDateString(d);
        }
        String txt = getString(STR_VERSION) + "\n  " + AppLoader.getApplicationVersion(jarName) + "\n" + getString(STR_FILE_SIZE) + "\n  " + AppLoader.getApplicationFileSize(jarName) + "\n" + getString(STR_FILE_DATE) + "\n  " + dStr + "\n" + getString(STR_UPGRADE_URL) + "\n  " + AppLoader.getApplicationUpgradeurl(jarName) + "\n" + getString(STR_DESC) + "\n  " + AppLoader.getApplicationDesc(jarName) + "\n";
        descLab.setText(txt);

        GButton stop = contentView.findByName(APP_STOP_BTN);
        if (runningApps.get(jarName) != null) {
            stop.setEnable(true);
        } else {
            stop.setEnable(false);
        }

        //re set image
        GImageItem icon = contentView.findByName(APP_ICON_ITEM);
        GListItem gli = getGListItemByAttachment(curSelectedJarName);
        if (gli != null) icon.setImg(gli.getImg());
        contentView.reAlign();
    }

    GListItem getGListItemByAttachment(String jarName) {
        if (jarName == null) return null;
        List<GObject> items = appList.getItemList();
        for (int i = 0; i < items.size(); i++) {
            if (jarName.equals(items.get(i).getAttachment())) {
                return (GListItem) items.get(i);
            }
        }
        return null;
    }

    void mainPanelShowLeft() {
        if (curSelectedJarName != null) {
            appList.setSelectedIndex(-1);
            curSelectedJarName = null;
        }
        mainSlot.moveTo(0, 100);
    }

    void mainPanelShowRight() {
        mainSlot.moveTo(1, 100);
    }

    public GHomeButton getFloatButton() {
        return floatButton;
    }

    public MiniHttpServer getWebServer() {
        return webServer;
    }

//    public List<MiniHttpClient> getHttpClients() {
//        for (Iterator<MiniHttpClient> it = httpClients.iterator(); it.hasNext(); ) {
//            MiniHttpClient httpClient = it.next();
//            if (!httpClient.isAlive()) {
//                it.remove();
//            }
//        }
//        return httpClients;
//    }

    void addRunningApp(GApplication app) {
        if (app == null) return;
        runningApps.put(app.getJarName(), app);
    }

    public void removeRunningApp(GApplication app) {
        if (app == null) return;
        runningApps.remove(app.getJarName());
    }

    MiniHttpServer.SrvLogger srvLogger = new MiniHttpServer.SrvLogger() {
        @Override
        public void log(String s) {
            AppManager.log(s);
        }
    };

    MiniHttpClient.CltLogger cltLogger = new MiniHttpClient.CltLogger() {
        @Override
        public void log(String s) {
            AppManager.log(s);
        }
    };

    /**
     * @param s
     */
    public static void log(String s) {
        GTextBox box = getInstance().logBox;
        if (box != null) {
            box.setCaretIndex(box.getText().length());
            Calendar c = Calendar.getInstance();
            box.insertTextAtCaret("\n" + getDateString(c.getTimeInMillis()) + " " + s);
            box.setScroll(1.f);
            GForm.flush();
        }
    }

    public static String getDateString(long millis) {
        Calendar c = Calendar.getInstance();
        c.setTimeInMillis(millis);
        int year = c.get(Calendar.YEAR);
        int month = c.get(Calendar.MONTH) + 1;
        int dayInMonth = c.get(Calendar.DAY_OF_MONTH);
        int hour = c.get(Calendar.HOUR_OF_DAY);
        int minute = c.get(Calendar.MINUTE);
        int seconds = c.get(Calendar.SECOND);
        String ret = String.valueOf(year);
        ret += "-";
        ret += month < 10 ? "0" + month : String.valueOf(month);
        ret += "-";
        ret += dayInMonth < 10 ? "0" + dayInMonth : String.valueOf(dayInMonth);
        ret += " ";
        ret += hour < 10 ? "0" + hour : String.valueOf(hour);
        ret += ":";
        ret += minute < 10 ? "0" + minute : String.valueOf(minute);
        ret += ":";
        ret += seconds < 10 ? "0" + seconds : String.valueOf(seconds);
        return ret;

    }

    public GApplication[] getRunningApps() {
        return runningApps.values().toArray(new GApplication[0]);
    }

    /** Returns a snapshot of installed JAR file names, including the .jar suffix. */
    public List<String> getInstalledApps() {
        List<String> installed = new ArrayList<>();
        for (String jarName : AppLoader.getAppList()) {
            if (AppLoader.isJarExists(jarName)) {
                installed.add(jarName);
            }
        }
        return installed;
    }

    /** Checks the installed application list and the corresponding JAR file. */
    public boolean isAppInstalled(String jarName) {
        return jarName != null && AppLoader.getAppList().contains(jarName)
                && AppLoader.isJarExists(jarName);
    }

    /** Returns the version in the installed JAR, or an empty string if absent. */
    public String getAppVersion(String jarName) {
        return isAppInstalled(jarName) ? AppLoader.getApplicationVersion(jarName) : "";
    }

    /** Returns a running or paused application, or null if it is not running. */
    public GApplication getRunningApp(String jarName) {
        GApplication app = jarName == null ? null : runningApps.get(jarName);
        return app != null && app.getState() != AppState.STATE_CLOSED ? app : null;
    }

    /** A paused application is still considered running. */
    public boolean isAppRunning(String jarName) {
        return getRunningApp(jarName) != null;
    }

    /**
     * Requests that an installed application be started or resumed on the desktop.
     * Call on the UI thread. The return value indicates that the request was accepted,
     * not that the asynchronous launch has completed.
     */
    public boolean openApp(String jarName) {
        if (appList == null || !isAppInstalled(jarName)
                || getGListItemByAttachment(jarName) == null) {
            return false;
        }
        GApplication current = GCallBack.getInstance().getApplication();
        if (current != null && current != this && current.getState() == AppState.STATE_RUNNING) {
            if (current == getRunningApp(jarName)) return true;
            current.pauseApp();
        }
        curSelectedJarName = jarName;
        runApp();
        return true;
    }

    /**
     * Closes a running or paused application using its normal lifecycle.
     * Call on the UI thread. Returns false when the application is not running.
     */
    public boolean closeApp(String jarName) {
        GApplication app = getRunningApp(jarName);
        if (app == null) return false;
        app.closeApp();
        if (appList != null) {
            setListItemColor(getGListItemByAttachment(jarName), null);
        }
        if (contentView != null && jarName.equals(curSelectedJarName)) {
            updateContentViewInfo(jarName);
        }
        return true;
    }


    void startWebServer() {

        GButton uploadbtn = GToolkit.getComponent(mgrForm, "BT_STARTWEB");
        GLabel uploadLab = (GLabel) mgrForm.findByName("LAB_WEBSRV");
        if (webServer != null) {
            webServer.stopServer();
            webServer = null;
        }
        if (uploadbtn.getText().equals(getString(STR_STOP))) {
            uploadbtn.setText(getString(STR_START));
            uploadLab.setText(getString(STR_START_WEB_SRV_FOR_UPLOAD));
            String s = getString(STR_SERVER_STOPED);
            GDesktop.addMessage(s);
            log(s);
        } else {
            webServer = new MiniHttpServer(MiniHttpServer.DEFAULT_PORT, srvLogger);
            webServer.setUserServlet(new ProfileServlet());
            webServer.setUploadCompletedHandle(files -> {
                for (MiniHttpServer.UploadFile f : files) {
                    String s = getString(STR_UPLOAD_FILE) + " " + f.filename + " " + f.data.length;
                    if (AppLoader.addApp(f.filename, f.data)) {
                        GForm.addMessage(s + " " + getString(STR_SUCCESS));
                        log(s);
                    } else {
                        GForm.addMessage(s + " " + getString(STR_FAIL));
                    }
                }
                reloadAppList();
            });
            webServer.start();
            uploadbtn.setText(getString(STR_STOP));
            uploadLab.setText(getString(STR_WEB_LISTEN_ON) + webServer.getPort());
            String s = getString(STR_SERVER_STARTED);
            GForm.addMessage(s);
            log(s);
        }
    }

    void runApp() {
        final String jarName = curSelectedJarName;
        if (jarName != null) {
            GListItem gli = getGListItemByAttachment(jarName);
            setListItemColor(gli, RUNNING_ITEM_COLOR);

            GDesktop.addCmd(new Runnable() {
                int retry = 0;

                @Override
                public void run() {
                    GForm.flush();

                    String fullscreen = AppLoader.getApplicationFullscreen(jarName);
                    int fullflag;
                    if ("1".equalsIgnoreCase(fullscreen)) {
                        fullflag = Glfm.GLFMUserInterfaceChromeFullscreen;
                    } else {
                        fullflag = Glfm.GLFMUserInterfaceChromeNavigationAndStatusBar;
                    }
                    Glfm.glfmSetDisplayChrome(GCallBack.getInstance().getDisplay(), fullflag);
                    String orientation = AppLoader.getApplicationOrientation(jarName);
                    int targetOrientation;
                    if ("h".equalsIgnoreCase(orientation)) {
                        //System.out.println("[INFO] orientation h");
                        targetOrientation = Glfm.GLFMInterfaceOrientationLandscapeLeft | Glfm.GLFMInterfaceOrientationLandscapeRight;
                    } else {
                        //System.out.println("[INFO] orientation v");
                        targetOrientation = Glfm.GLFMInterfaceOrientationPortrait;
                    }

                    // 只有在目标方向与当前方向不同时才设置
                    if (Glfm.glfmGetSupportedInterfaceOrientation(GCallBack.getInstance().getDisplay()) != targetOrientation) {
                        Glfm.glfmSetSupportedInterfaceOrientation(GCallBack.getInstance().getDisplay(), targetOrientation);
                    }
                    appOri = orientation;
                    String osname = System.getProperty("os.name");
                    if ("iOS".equalsIgnoreCase(osname) || "Android".equalsIgnoreCase(osname)) {
                        long display = GCallBack.getInstance().getDisplay();
                        float w = GCallBack.getInstance().getDeviceWidth();
                        float h = GCallBack.getInstance().getDeviceHeight();
                        GCallBack.getInstance().getInsets(inset);
                        int ori = Glfm.glfmGetInterfaceOrientation(display);
                        //System.out.println("[INFO] INSET:" + inset[0] + " , " + inset[1] + " , " + inset[2] + " , " + inset[3]);

                        boolean shouldWait;
                        if ("h".equals(appOri)) {
                            if ("iOS".equalsIgnoreCase(osname)) {
                                boolean isLandscapeByOri = (ori & Glfm.GLFMInterfaceOrientationLandscapeLeft) != 0
                                        || (ori & Glfm.GLFMInterfaceOrientationLandscapeRight) != 0;
                                boolean isLandscapeBySize = w >= h;
                                shouldWait = !isLandscapeByOri && !isLandscapeBySize;
                            } else {
                                shouldWait = w < h;
                            }
                        } else {
                            shouldWait = false;
                        }

                        if (shouldWait) {
                            //System.out.println("wait orientation " + retry + " w=" + w + " h=" + h + " ori=" + ori);
                            if (retry++ < 180) { // wait for turn orientation
                                GDesktop.addCmd(this);
                                return;
                            }
                        }
                    }

                    if (jarName != null) {
                        GApplication app = runningApps.get(jarName);
                        if (app != null && app.getState() != AppState.STATE_CLOSED) {
                            GCallBack.getInstance().setApplication(app);
                            app.resumeApp();
                        } else {
                            app = AppLoader.runApp(jarName);
                            if (app != AppManager.this) {
                                runningApps.put(jarName, app);
                                if (jarName.equals(curSelectedJarName)) {
                                    updateContentViewInfo(jarName);
                                }
                                setListItemColor(gli, RUNNING_ITEM_COLOR);
                            } else {
                                GForm.addMessage(getString(AppManager.STR_OPEN_APP_FAIL) + ": " + jarName);
//                                            GForm.addMessage("Can't found startup class ,it setup in config.txt in jar root");
                            }
                        }
                    }
                }
            });
        }
    }

    void stopApp() {

        if (curSelectedJarName != null) {
            //AppLoader.setBootApp(curSelectedItem.getAttachment());
            String tmpJarName = curSelectedJarName;
            GApplication app = runningApps.get(tmpJarName);
            if (app != null) {
                app.closeApp();
                GForm.addMessage(getString(STR_SUCCESS));
                GListItem gli = getGListItemByAttachment(curSelectedJarName);
                setListItemColor(gli, null);
                updateContentViewInfo(tmpJarName);
            } else {
                GForm.addMessage(getString(STR_APP_NOT_RUNNING));
            }
        }
    }

    class PluginEventHandler extends XEventHandler {
        @Override
        public void action(GObject gobj) {
            String name = gobj.getName();
            if (name == null) return;
            switch (name) {
                case "APP_DELETE_BTN":
                    String tmpJarName;
                    if (curSelectedJarName != null) {
                        tmpJarName = curSelectedJarName;
                        if (tmpJarName != null) {
                            GFrame confirmFrame = GToolkit.getConfirmFrame(mgrForm, getString(STR_MESSAGE), getString(STR_CONFIRM_DELETE), getString(STR_DELETE), okgobj -> {
                                AppLoader.removeApp(tmpJarName);
                                reloadAppList();
                                mainPanelShowLeft();
                                okgobj.getFrame().close();
                            }, getString("Cancel"), null, 300f, 180f);
                            GToolkit.showFrame(confirmFrame);
                        }
                    }
                    break;
                case "BT_DOWN":
                    String url = GToolkit.getCompText(mgrForm, "INPUT_URL");
                    AppLoader.setDownloadUrl(url);

                    MiniHttpClient hc = new MiniHttpClient(url, cltLogger, getDownloadCallback());
                    hc.setProgressListener(new MiniHttpClient.ProgressListener() {
                        @Override
                        public void onProgress(MiniHttpClient client, int progress) {
                            GuiScriptLib.showProgressBar(getForm(), progress);
                        }
                    });
                    hc.start();
                    break;
                case "BT_TEST":
                    break;
                case "BT_BACK":
                    mainPanelShowLeft();
                    break;
                case "BT_STARTWEB":
                    startWebServer();
                    break;
                case "APP_RUN_BTN":
                    runApp();
                    break;
                case "APP_STOP_BTN":
                    stopApp();
                    break;
                case "APP_UPGRADE_BTN":
                    if (curSelectedJarName != null) {
                        tmpJarName = curSelectedJarName;
                        url = AppLoader.getApplicationUpgradeurl(tmpJarName);
                        if (url != null) {
                            hc = new MiniHttpClient(url, cltLogger, getDownloadCallback());
                            hc.setProgressListener(new MiniHttpClient.ProgressListener() {
                                @Override
                                public void onProgress(MiniHttpClient client, int progress) {
                                    GuiScriptLib.showProgressBar(getForm(), progress);
                                }
                            });
                            hc.start();
                        }
                    }
                    break;
                case "BT_LOCALFILE":
                    GFrame chooser = GToolkit.getFileChooser(mgrForm, getString(STR_INSTALL_FROM_LOCAL), null, new FileFilter() {
                        @Override
                        public boolean accept(File file) {
                            return file.isDirectory() || file.getName().endsWith(".jar");
                        }
                    }, GCallBack.getInstance().getDeviceWidth() * .9f, GCallBack.getInstance().getDeviceHeight() * .9f, gobj1 -> {
                        File f = gobj1.getAttachment();
                        if (f.isFile()) {
                            String fullpath = f.getAbsolutePath();
                            String path = fullpath;
                            int idx = path.lastIndexOf(File.separator);
                            if (idx >= 0) {
                                path = path.substring(idx + 1);
                            }
                            if (path.length() >= 0) {
                                if (AppLoader.addApp(path, fullpath)) {
                                    GForm.addMessage(getString(STR_SUCCESS) + " " + fullpath);
                                    reloadAppList();
                                } else {
                                    GForm.addMessage(getString(STR_FAIL) + " " + fullpath);
                                }
                            }
                        }
                    }, null);
                    chooser.getTitlePanel().setBgImg(titleImg);
                    chooser.getTitlePanel().setBgImgAlpha(0.3f);
                    GToolkit.showFrame(chooser);
                    break;
                case "BT_SETTING":
                    mainSlot.moveTo(2, 0);
                    break;
                case "LI_BRIGHT":
                    setStyle(0);
                    setStyleButton(0);
                    break;
                case "LI_DARK":
                    setStyle(1);
                    setStyleButton(1);
                    break;
                case "BT_SHARE":
                    showShareFiles();
                    break;
                case "BT_STYLE": {
                    int i = swapStyle();
                    setStyleButton(i);
                    break;
                }
            }
        }


        @Override
        public void onStateChange(GObject gobj) {
            String name = gobj.getName();
            if (name == null) {
                return;
            }
            switch (name) {
                case "INPUT_SEARCH":
                    GTextObject search = (GTextObject) gobj;
                    String str = search.getText();
                    if (appList != null) {
                        appList.filterLabelWithKey(str);
                        //System.out.println("key=" + str);
                    }
                    break;
                case "LIST_LANG":
                    int selectedIndex = ((GList) gobj).getSelectedIndex();
                    GLanguage.setCurLang(selectedIndex);
                    AppLoader.setDefaultLang(selectedIndex);
                    onInit();
                    break;
            }
        }
    }


    EnvVarProvider envVarProvider = new EnvVarProvider() {

        @Override
        public void setEnvVar(String envName, String envValue) {
            if (envName == null) {
                System.out.println("[WARN]envvar key is null");
            }
            if (envValue == null) {
                envValue = "";
            }
            String enLow = envName.toLowerCase();
            //System.out.println("setEnvVar:" + enLow + "=" + envValue);
            AppLoader.setProperty(enLow, envValue);
        }

        @Override
        public String getEnvVar(String envName) {
            String val = AppLoader.getProperty(envName.toLowerCase());
            if (val == null) {
                val = "";
            }
            //System.out.println("getEnvVar:" + envName + "=" + val);
            return val;
        }
    };

    void updateScriptEnvironment() {
        envVarProvider.setEnvVar("policy_url", AppLoader.getPolicyUrl());
        envVarProvider.setEnvVar("lang", GLanguage.getLangCode(AppLoader.getDefaultLang()));
        envVarProvider.setEnvVar("appid", AppLoader.getBaseInfo("appid"));
        envVarProvider.setEnvVar("appzone", AppLoader.getBaseInfo("appzone"));
        envVarProvider.setEnvVar("sver", AppLoader.getBaseInfo("sver"));
        envVarProvider.setEnvVar("jar", System.getProperty("os.name").toLowerCase().replace(' ', '-'));
        envVarProvider.setEnvVar("from", AppLoader.getBaseInfo("from"));
        envVarProvider.setEnvVar("cver", AppLoader.getBaseInfo("cver"));
        envVarProvider.setEnvVar("discovery_url", "");
        envVarProvider.setEnvVar("account_base_url", "");
        envVarProvider.setEnvVar("profile_url", "");
        envVarProvider.setEnvVar("shop_url", "");
        envVarProvider.setEnvVar("pay_url", "");
        envVarProvider.setEnvVar("plugin_url", "");
        envVarProvider.setEnvVar("uuid", System.getProperty("uuid"));
        envVarProvider.setEnvVar("bundleid", GCallBack.getInstance().getBundleId());
    }

    public static void setStyle(int style) {
        GToolkit.setStyle(style == 0 ? new GStyleBright() : new GStyleDark());
        AppLoader.setGuiStyle(style);
    }

    public static int swapStyle() {
        int style = AppLoader.getGuiStyle();
        style = style == 0 ? 1 : 0;
        GToolkit.setStyle(style == 1 ? new GStyleDark() : new GStyleBright());
        AppLoader.setGuiStyle(style);
        return style;
    }

}
