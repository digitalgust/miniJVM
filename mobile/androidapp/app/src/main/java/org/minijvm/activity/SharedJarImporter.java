/* SPDX-License-Identifier: MIT */
package org.minijvm.activity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Locale;

/** Writes a received JAR to the shared directory only after its copy is complete. */
final class SharedJarImporter {
    private SharedJarImporter() {
    }

    static boolean isJarName(String name) {
        return name != null && name.toLowerCase(Locale.ROOT).endsWith(".jar");
    }

    static synchronized File copy(InputStream input, String name, File directory) throws IOException {
        if (input == null || !isJarName(name)) throw new IOException("Not a JAR file");
        // A provider's display name is untrusted and must not contain a path.
        name = name.replace('\\', '/');
        name = name.substring(name.lastIndexOf('/') + 1).replace('\u0000', '_');
        String base = name.substring(0, name.length() - 4);
        if (base.length() == 0 || base.equals(".") || base.equals("..")) base = "shared";
        if (base.startsWith(".")) base = "shared-" + base;
        if (!directory.isDirectory() && !directory.mkdirs() && !directory.isDirectory()) {
            throw new IOException("Cannot create share directory: " + directory);
        }
        File target = new File(directory, base + ".jar");
        for (int i = 1; target.exists(); i++) {
            target = new File(directory, base + " (" + i + ").jar");
        }
        File part = File.createTempFile(".incoming-", ".part", directory);
        try {
            try (OutputStream output = new FileOutputStream(part)) {
                byte[] buffer = new byte[8192];
                int count;
                while ((count = input.read(buffer)) != -1) output.write(buffer, 0, count);
            }
            if (target.exists() || !part.renameTo(target)) throw new IOException("Cannot save " + target);
            return target;
        } finally {
            if (part.exists()) part.delete();
        }
    }
}
