/* SPDX-License-Identifier: MIT */
package org.minijvm.activity;

import java.io.File;
import java.io.IOException;

/** Restricts the native sharing bridge to real files in the export directory. */
final class ShareExportPath {
    private ShareExportPath() { }

    static File resolve(File external, String path) throws IOException {
        if (external == null || path == null) return null;
        File directory = new File(external.getCanonicalFile(), "share/outgoing").getAbsoluteFile();
        if (!directory.equals(directory.getCanonicalFile())) return null;
        File file = new File(path).getCanonicalFile();
        return directory.equals(file.getParentFile()) && file.isFile() ? file : null;
    }
}
