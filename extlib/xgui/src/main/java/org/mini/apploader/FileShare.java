/* SPDX-License-Identifier: MIT */
package org.mini.apploader;

import org.mini.glfm.Glfm;
import org.mini.json.JsonParser;
import org.mini.json.JsonPrinter;
import org.mini.util.SysLog;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.HashMap;
import java.util.Map;

/** Prepares a user-selected file and opens the platform share interface. */
public final class FileShare {
    private static final long RETENTION_MS = 7L * 24 * 60 * 60 * 1000;

    private FileShare() { }

    /** Returns whether the share request was accepted, not whether a recipient saved it. */
    public static boolean shareFile(String path, String mimeType) {
        File staged = null;
        try {
            if (path == null || path.length() == 0) return false;
            File source = new File(path).getCanonicalFile();
            SecurityManager security = System.getSecurityManager();
            if (security != null) security.checkRead(source.getPath());
            if (!source.isFile()) return false;
            File directory = new File(AppLoader.getShareDirPath(), "outgoing");
            staged = stageFile(source, directory);
            String os = System.getProperty("os.name", "").toLowerCase();
            if (os.contains("android") || os.contains("ios")) {
                Map<String, Object> descriptor = new HashMap<>();
                descriptor.put("className", "org.minijvm.activity.JvmNativeActivity");
                descriptor.put("methodDesc", "shareExportedFile(Ljava/lang/String;Ljava/lang/String;)Ljava/util/Map;");
                JsonPrinter printer = new JsonPrinter();
                descriptor.put("paraJson", printer.serial(new String[]{staged.getAbsolutePath(), mimeType == null ? "" : mimeType}));
                descriptor.put("insJson", null);
                String response = Glfm.glfmRemoteMethodCall(printer.serial(descriptor));
                Map result = (Map) new JsonParser().deserial(response, Map.class);
                if (result == null || !"1".equals(String.valueOf(result.get("ok")))) {
                    staged.delete();
                    return false;
                }
                return true;
            }
            String folder = directory.getCanonicalPath();
            if (os.contains("mac")) Runtime.getRuntime().exec(new String[]{"open", folder});
            else if (os.contains("windows")) Runtime.getRuntime().exec(new String[]{"explorer.exe", folder});
            else if (os.contains("linux")) Runtime.getRuntime().exec(new String[]{"xdg-open", folder});
            else { staged.delete(); return false; }
            return true;
        } catch (SecurityException e) {
            if (staged != null) staged.delete();
            return false;
        } catch (Exception e) {
            if (staged != null) staged.delete();
            SysLog.error("Cannot share file", e);
            return false;
        }
    }

    static synchronized File stageFile(File source, File directory) throws IOException {
        if (!directory.isDirectory() && !directory.mkdirs() && !directory.isDirectory()) {
            throw new IOException("Cannot create export directory");
        }
        long cutoff = System.currentTimeMillis() - RETENTION_MS;
        File[] old = directory.listFiles();
        if (old != null) for (File file : old) {
            if (file.isFile() && file.lastModified() > 0 && file.lastModified() < cutoff) file.delete();
        }
        String name = source.getName();
        if (name.length() == 0) name = "file";
        File target = new File(directory, name);
        int dot = name.lastIndexOf('.');
        String base = dot > 0 ? name.substring(0, dot) : name;
        String extension = dot > 0 ? name.substring(dot) : "";
        for (int i = 1; target.exists(); i++) target = new File(directory, base + " (" + i + ")" + extension);
        File part = File.createTempFile(".export-", ".part", directory);
        if (part == null) throw new IOException("Cannot create export file");
        try {
            try (InputStream in = new FileInputStream(source); OutputStream out = new FileOutputStream(part)) {
                byte[] buffer = new byte[8192];
                int n;
                while ((n = in.read(buffer)) != -1) out.write(buffer, 0, n);
            }
            if (target.exists() || !part.renameTo(target)) throw new IOException("Cannot save export file");
            return target;
        } finally {
            if (part.exists()) part.delete();
        }
    }
}
