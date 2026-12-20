/* SPDX-License-Identifier: MIT */

package java.util.zip;

import java.io.ByteArrayInputStream;
import java.io.Closeable;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.util.Arrays;
import java.util.Enumeration;
import java.util.Vector;

import org.mini.fs.InnerFile;
import org.mini.fs.InnerFileStat;
import org.mini.net.SocketNative;
import org.mini.zip.Zip;

public class ZipFile implements Closeable {

    protected String zipFileName;

    // Per-instance negative filter. Hash collisions and hits use the exact
    // lookup. No file handles or entry strings survive the directory scan.
    private volatile Directory directory;
    private volatile boolean queried;

    private static final class Directory {
        final String path;
        final byte[] encodedPath;
        final InnerFileStat version;
        final int[] hashes;

        Directory(String path, byte[] encodedPath, InnerFileStat version, String[] files) {
            this.path = path;
            this.encodedPath = encodedPath;
            this.version = version;
            hashes = new int[files.length];
            for (int i = 0; i < files.length; i++) hashes[i] = files[i].hashCode();
            Arrays.sort(hashes);
        }

        boolean current() {
            InnerFileStat now = new InnerFileStat();
            return InnerFile.loadFS(encodedPath, now) == 0
                    && version.st_size == now.st_size && version.st_mtime == now.st_mtime
                    && version.st_ctime == now.st_ctime && version.st_dev == now.st_dev
                    && version.st_ino == now.st_ino;
        }
    }

    private synchronized Directory readDirectory(String path, Directory previous) {
        if (directory != previous) return null;
        directory = null;
        byte[] encoded = SocketNative.toCStyle(path);
        InnerFileStat version = new InnerFileStat();
        if (encoded == null || InnerFile.loadFS(encoded, version) != 0) return null;
        // loadFS exposes whole seconds. Do not index a file while another
        // same-size write could still share the recorded timestamps.
        long now = System.currentTimeMillis() / 1000;
        if (version.st_mtime <= 0 || version.st_mtime >= now || version.st_ctime >= now) return null;
        String[] files = Zip.listFiles(path);
        if (files == null || files.length == 0) return null;
        for (String file : files) if (file == null) return null;
        Directory result = new Directory(path, encoded, version, files);
        if (!result.current()) return null;
        directory = result;
        return result;
    }

    private boolean knownMissing(String path, String name) {
        // listFiles uses a 1024-byte buffer and converts UTF-8 to Java.
        // Leave long and non-ASCII names to the exact byte lookup.
        if (path == null || name.length() == 0 || name.length() >= 1024) return false;
        for (int i = 0; i < name.length(); i++) {
            char c = name.charAt(i);
            if (c == 0 || c > 127) return false;
        }
        Directory d = directory;
        if (d == null && !queried) {
            queried = true;
            return false;
        }
        int hash = name.hashCode();
        if (d != null && Arrays.binarySearch(d.hashes, hash) >= 0) return false;
        if (d != null && d.path.equals(path) && d.current()) return true;
        d = readDirectory(path, d);
        return d != null && Arrays.binarySearch(d.hashes, hash) < 0;
    }

    //打开供阅读的 ZIP 文件，由指定的 File 对象给出。 
    public ZipFile(File file) throws IOException {
        zipFileName = file.getAbsolutePath();
    }
    //打开新的 ZipFile 以使用指定模式从指定 File 对象读取。 

    public ZipFile(File file, int mode) throws IOException {
        zipFileName = file.getAbsolutePath();
    }

    public ZipFile(String name) throws IOException {
        zipFileName = name;
    }

    //关闭 ZIP 文件。 
    public synchronized void close() throws IOException {
        directory = null;
        queried = false;
    }
    //返回 ZIP 文件条目的枚举。 

    public Enumeration<? extends ZipEntry> entries() {
        Vector<ZipEntry> files;
        String[] fns = Zip.listFiles(zipFileName);
        files = new Vector();
        for (String s : fns) {
            ZipEntry entry = new ZipEntry(s);
            files.add(entry);
        }
        return files.elements();
    }
    //确保不再引用此 ZIP 文件时调用它的 close 方法。 

    protected void finalize() {

    }
    //返回指定名称的 ZIP 文件条目；如果未找到，则返回 null。 

    public ZipEntry getEntry(String entryName) {
        if (entryName == null) {
            return null;
        }
        while (entryName.startsWith("/")) entryName = entryName.substring(1);
        String path = zipFileName;
        if (knownMissing(path, entryName)) return null;
        boolean exist = Zip.isEntryExist(path, entryName);
        if (exist) {
            ZipEntry entry = new ZipEntry(entryName);
            return entry;
        }
        return null;
    }
    //返回输入流以读取指定 ZIP 文件条目的内容。 

    public InputStream getInputStream(ZipEntry entry) throws IOException {
        entry.load(zipFileName);
        return new ByteArrayInputStream(entry.contents);
    }
    //返回 ZIP 文件的路径名。 

    public String getName() {
        return zipFileName;
    }
    //返回 ZIP 文件中的条目数。 

    public int size() {
        return Zip.fileCount(zipFileName);
    }

}
