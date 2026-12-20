package com.lucinhu.nj2me;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/**
 * Packs the files the Android "导出存档" row hands to the share sheet.
 *
 * <p>This is the one part of that feature that is worth testing away from a
 * phone: it is plain Java, and the archive layout and file names are things a
 * future import (or a person opening the ZIP) has to understand.  The caller
 * decides which state slots and RMS files belong to the export; this class
 * only names the archive, packs them under {@code states/} and {@code rms/},
 * and writes a small manifest that says what is inside.
 */
final class SaveArchive {
    static final String MANIFEST = "manifest.txt";

    private static final String[] BAD_NAME_CHARS = {"\\", "/", ":", "*", "?", "\"", "<", ">", "|"};

    private SaveArchive() {
    }

    /** What the archive actually contains, after missing/empty input is dropped. */
    static final class Counts {
        final int states;
        final int rms;

        Counts(int states, int rms) {
            this.states = states;
            this.rms = rms;
        }
    }

    /**
     * The suggested file name: a readable game title plus a sortable timestamp.
     * Only characters that cannot travel in an Android file name are replaced;
     * the title is truncated so the whole name stays well below the 255-byte
     * limit on common file systems.
     */
    static String fileName(String title, long time) {
        String name = title == null ? "" : title.trim();
        for (String bad : BAD_NAME_CHARS) {
            name = name.replace(bad, "_");
        }
        StringBuilder clean = new StringBuilder();
        for (int i = 0; i < name.length(); i++) {
            char c = name.charAt(i);
            if (c < 32 || c == 127) {
                clean.append('_');
            } else {
                clean.append(c);
            }
        }
        name = clean.toString().trim();
        if (name.length() > 32) {
            name = name.substring(0, 32);
        }
        if (name.length() == 0) {
            name = "game";
        }
        String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss-SSS", Locale.US)
                .format(new Date(time));
        return "nj2me-save-" + name + "-" + stamp + ".zip";
    }

    /**
     * Writes a ZIP containing every non-empty file in {@code states} and
     * {@code rms}, plus {@link #MANIFEST}.  Files are added under
     * {@code states/} and {@code rms/} so they cannot collide with each other
     * or with the manifest.
     */
    static Counts write(File zip, String title, String jar, long time,
                        List<File> states, List<File> rms) throws IOException {
        List<File> stateFiles = existingFiles(states);
        List<File> rmsFiles = existingFiles(rms);
        File parent = zip.getParentFile();
        if (parent != null && !parent.isDirectory() && !parent.mkdirs() && !parent.isDirectory()) {
            throw new IOException("cannot create " + parent);
        }

        ZipOutputStream out = new ZipOutputStream(new FileOutputStream(zip));
        boolean ok = false;
        try {
            addBytes(out, MANIFEST, manifest(title, jar, time, stateFiles, rmsFiles));
            for (File file : stateFiles) {
                addFile(out, "states/" + file.getName(), file);
            }
            for (File file : rmsFiles) {
                addFile(out, "rms/" + file.getName(), file);
            }
            out.finish();
            ok = true;
        } finally {
            try {
                out.close();
            } finally {
                if (!ok) {
                    zip.delete();
                }
            }
        }
        return new Counts(stateFiles.size(), rmsFiles.size());
    }

    private static List<File> existingFiles(List<File> files) {
        List<File> kept = new ArrayList<File>();
        if (files == null) {
            return kept;
        }
        for (File file : files) {
            if (file != null && file.isFile() && file.length() > 0) {
                kept.add(file);
            }
        }
        return kept;
    }

    private static String manifest(String title, String jar, long time,
                                   List<File> states, List<File> rms) {
        StringBuilder sb = new StringBuilder();
        sb.append("nano-j2me save export\n");
        sb.append("format=1\n");
        sb.append("title=").append(oneLine(title)).append('\n');
        sb.append("jar=").append(oneLine(jar)).append('\n');
        sb.append("exported=").append(new SimpleDateFormat(
                "yyyy-MM-dd HH:mm:ss Z", Locale.US).format(new Date(time))).append('\n');
        sb.append("states=").append(states.size()).append('\n');
        sb.append("rms=").append(rms.size()).append('\n');
        for (File file : states) {
            sb.append("state=states/").append(oneLine(file.getName())).append('\n');
        }
        for (File file : rms) {
            sb.append("rms_file=rms/").append(oneLine(file.getName())).append('\n');
        }
        return sb.toString();
    }

    private static String oneLine(String value) {
        if (value == null) {
            return "";
        }
        return value.replace('\r', ' ').replace('\n', ' ');
    }

    private static void addBytes(ZipOutputStream out, String name, String text)
            throws IOException {
        byte[] bytes = text.getBytes("UTF-8");
        ZipEntry entry = new ZipEntry(name);
        out.putNextEntry(entry);
        try {
            out.write(bytes);
        } finally {
            out.closeEntry();
        }
    }

    private static void addFile(ZipOutputStream out, String name, File file)
            throws IOException {
        ZipEntry entry = new ZipEntry(name);
        out.putNextEntry(entry);
        InputStream in = new FileInputStream(file);
        try {
            byte[] buffer = new byte[16 * 1024];
            int n;
            while ((n = in.read(buffer)) != -1) {
                out.write(buffer, 0, n);
            }
        } finally {
            in.close();
            out.closeEntry();
        }
    }
}
