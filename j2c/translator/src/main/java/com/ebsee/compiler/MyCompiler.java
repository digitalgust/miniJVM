/* SPDX-License-Identifier: MIT */

package com.ebsee.compiler;


import javax.tools.*;
import javax.lang.model.SourceVersion;
import java.io.File;
import java.util.*;

/**
 * @author gust
 */
public class MyCompiler {
    public static String srcFileEncode = "utf-8";

    public static final String JAVA_EXT = ".java";
    private static final Map<String, String> skippedSources = new LinkedHashMap<>();

    private static boolean accept(File file, String extension) {
        String name = file.getName();
        String base = name.substring(0, name.length() - extension.length());
        String reason = null;
        if (base.equals("package-info")) reason = "package metadata is not an executable AOT class";
        else if (base.equals("module-info")) reason = "Java modules are not supported by this runtime";
        else if (!SourceVersion.isIdentifier(base) || SourceVersion.isKeyword(base)) reason = "invalid Java class filename";
        if (reason == null) return true;
        skippedSources.put(file.getAbsolutePath(), reason);
        return false;
    }

    public static void printSkippedSources() {
        System.out.println("[j2c] Skipped unsupported source/class files: " + skippedSources.size());
        for (Map.Entry<String, String> entry : skippedSources.entrySet()) {
            System.out.println("[j2c] SKIP " + entry.getKey() + " : " + entry.getValue());
        }
    }

    /**
     * compiles a java source file with the given <code>fileName</code>
     */

    static public void compile(String srcPath, String outputPath) {
        skippedSources.clear();
        Map<String, File> uniqueSources = new LinkedHashMap<>();
        List<String> excludedClassPrefixes = new ArrayList<>();
        String[] paths = srcPath.split(File.pathSeparator);
        for (String path : paths) {
            if (path.startsWith("!")) {
                String prefix = path.substring(1).replace('/', '.').replace('\\', '.');
                while (prefix.endsWith(".")) prefix = prefix.substring(0, prefix.length() - 1);
                excludedClassPrefixes.add(prefix);
            }
        }
        for (String s : paths) {
            if (s.startsWith("!")) continue;
            List<File> rootSources = new ArrayList<>();
            find(s, null, rootSources, JAVA_EXT);
            java.nio.file.Path root = new File(s).toPath().toAbsolutePath().normalize();
            for (File source : rootSources) {
                java.nio.file.Path sourcePath = source.toPath().toAbsolutePath().normalize();
                String relative = root.relativize(sourcePath).toString();
                String className = relative.substring(0, relative.length() - JAVA_EXT.length())
                        .replace(File.separatorChar, '.');
                if (isExcluded(className, excludedClassPrefixes)) {
                    System.out.println("[j2c] EXCLUDED " + className);
                    continue;
                }
                File previous = uniqueSources.get(className);
                if (previous == null) {
                    uniqueSources.put(className, source);
                } else {
                    System.out.println("[j2c] DUPLICATE " + className + ": keeping " + previous
                            + "; skipping " + source);
                }
            }
        }
        compileSources(new ArrayList<>(uniqueSources.values()), outputPath);
    }

    private static boolean isExcluded(String className, List<String> excludedPrefixes) {
        for (String prefix : excludedPrefixes) {
            if (className.equals(prefix) || className.startsWith(prefix + ".")
                    || className.startsWith(prefix + "$")) return true;
        }
        return false;
    }

    /**
     * find files from root , file path save in paths, File save in files
     *
     * @param root
     * @param paths
     * @param files
     * @param fileExt
     */
    public static void find(String root, List<String> paths, List<File> files, String fileExt) {
        try {
            File dir = new File(root);

            if (dir.exists()) {
                File[] all = dir.listFiles();

                //
                if (all != null) {
                    for (File f : all) {
                        if (f.isFile() && f.getName().endsWith(fileExt)) {
                            if ((JAVA_EXT.equals(fileExt) || ".class".equals(fileExt)) && !accept(f, fileExt)) continue;
                            String classFile = f.getAbsolutePath();
                            if (paths != null) paths.add(classFile);
                            if (files != null) files.add(f);
                        } else {
                            find(f.getAbsolutePath(), paths, files, fileExt);
                        }
                    }
                }
            }
        } catch (Exception ex) {
            ex.printStackTrace();
        }
    }


    /**
     *
     */
    static public void compile(List<File> srcList, String outputPath) {
        skippedSources.clear();
        List<File> sources = new ArrayList<>();
        for (File source : srcList) {
            if (source.getName().endsWith(JAVA_EXT) && accept(source, JAVA_EXT)) sources.add(source);
        }
        compileSources(sources, outputPath);
    }

    private static void compileSources(List<File> srcList, String outputPath) {
//          //simp compiler
//        JavaCompiler compiler = ToolProvider.getSystemJavaCompiler();
//        compiler.run(System.in, System.out, System.err,
//                "-encoding", "UTF-8", "-d", outputPath, files);

        /*

         * the compiler will send its messages to this listener

         */
        DiagnosticListener listener = new DiagnosticListener() {

            @Override
            public void report(Diagnostic diagnostic) {

//                System.out.println("compile: " + diagnostic);
//                System.out.println(diagnostic.getSource().toString());
//                System.out.println("line: " + diagnostic.getLineNumber());
                System.out.println("compile :" + diagnostic + "\n  " + diagnostic.getLineNumber());
            }
        };

        try {
            //getting the compiler object
            JavaCompiler compiler = ToolProvider.getSystemJavaCompiler();

            if (compiler == null) {
                throw new IllegalStateException("Please run translator with JDK 1.8 instead of a JRE");
            }

            try (StandardJavaFileManager manager = compiler.getStandardFileManager(null, null, null)) {
                Iterable<? extends JavaFileObject> files = manager.getJavaFileObjectsFromFiles(srcList);
                List<String> options = new ArrayList<>(Arrays.asList(
                        "-encoding", srcFileEncode, "-d", outputPath, "-g"));
                if (compiler.isSupportedOption("--release") >= 0) {
                    options.add("--release");
                    options.add("8");
                }
                JavaCompiler.CompilationTask task = compiler.getTask(null, manager, listener, options, null, files);
                if (!Boolean.TRUE.equals(task.call())) {
                    throw new IllegalStateException("Java compilation failed; C conversion aborted");
                }
            }
        } catch (Exception e) {
            throw new IllegalStateException("Cannot compile Java sources", e);
        }
    }
}

