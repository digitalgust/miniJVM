/* SPDX-License-Identifier: MIT */
package org.mini.apploader;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/** Copies desktop file drops into the shared directory without replacing files. */
public final class SharedFileImporter {
    private SharedFileImporter() {
    }

    public static synchronized File importJar(File source, File directory) throws IOException {
        if (source == null || !source.isFile() || !source.getName().toLowerCase().endsWith(".jar")) {
            throw new IOException("Not a JAR file");
        }
        if (!directory.isDirectory() && !directory.mkdirs() && !directory.isDirectory()) {
            throw new IOException("Cannot create share directory: " + directory);
        }
        String name = source.getName();
        String base = name.substring(0, name.length() - 4);
        if (base.length() == 0) base = "shared";
        if (base.startsWith(".")) base = "shared-" + base;
        File target = new File(directory, base + ".jar");
        for (int i = 1; target.exists(); i++) {
            target = new File(directory, base + " (" + i + ").jar");
        }
        File part = File.createTempFile(".incoming-", ".part", directory);
        if (part == null) throw new IOException("Cannot create temporary file in " + directory);
        try {
            try (InputStream in = new FileInputStream(source); OutputStream out = new FileOutputStream(part)) {
                byte[] buffer = new byte[8192];
                int count;
                while ((count = in.read(buffer)) != -1) out.write(buffer, 0, count);
            }
            if (target.exists() || !part.renameTo(target)) throw new IOException("Cannot save " + target);
            return target;
        } finally {
            if (part.exists()) part.delete();
        }
    }
}
