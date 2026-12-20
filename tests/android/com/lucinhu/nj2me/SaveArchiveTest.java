package com.lucinhu.nj2me;

import java.io.File;
import java.io.FileOutputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * The archive the in-game export row hands to the share sheet.
 *
 * <p>Requirement: a save can leave an Android phone without root, adb, or a
 * storage permission.  The layout matters beyond this app - the receiver has to
 * find the state slots under {@code states/} and the game's RMS files under
 * {@code rms/} - so it is pinned here, off a device.
 */
public final class SaveArchiveTest {

    private SaveArchiveTest() {
    }

    public static void main(String[] args) throws Exception {
        File tmp = Files.createTempDirectory("nj2me-savearchive").toFile();

        Check.section("file name");
        Check.isTrue("empty title still names a game file",
                SaveArchive.fileName(null, 0).startsWith("nj2me-save-game-"));
        String bad = SaveArchive.fileName("Base/Test: ?*\\<>|\"", 0);
        Check.isTrue("characters that cannot be in a file name are replaced",
                bad.indexOf('/') < 0 && bad.indexOf(':') < 0 && bad.indexOf('?') < 0
                        && bad.indexOf('*') < 0 && bad.indexOf('\\') < 0);
        String longName = SaveArchive.fileName(
                "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 0);
        Check.isTrue("long title is truncated, not left to fail at the file system",
                longName.indexOf("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa") < 0);
        Check.isTrue("name ends with .zip", bad.endsWith(".zip"));

        Check.section("contents and layout");
        File statesDir = new File(tmp, "states");
        File rmsDir = new File(tmp, "rms");
        Check.isTrue("state dir", statesDir.isDirectory() || statesDir.mkdirs());
        Check.isTrue("rms dir", rmsDir.isDirectory() || rmsDir.mkdirs());
        File state0 = file(new File(statesDir, "game.jar.state"), "slot zero");
        File state1 = file(new File(statesDir, "game.jar-slot1.state"), "");
        File rmsA = file(new File(rmsDir, "a.rms"), "rms a");
        File rmsB = file(new File(rmsDir, "b.rms"), "rms b");
        List<File> stateList = new ArrayList<File>(Arrays.asList(state0, state1));
        List<File> rmsList = new ArrayList<File>(Arrays.asList(rmsA, rmsB));

        File zip = new File(new File(tmp, "export"), "save.zip");
        SaveArchive.Counts counts = SaveArchive.write(zip, "孤岛余生2", "game.jar",
                0L, stateList, rmsList);
        Check.eq("empty state file is not packed", counts.states, 1);
        Check.eq("both rms files are packed", counts.rms, 2);
        Check.isTrue("zip exists", zip.isFile() && zip.length() > 0);

        ZipFile zf = new ZipFile(zip);
        try {
            Check.isTrue("manifest packed", zf.getEntry("manifest.txt") != null);
            Check.isTrue("state packed under states/",
                    zf.getEntry("states/game.jar.state") != null);
            Check.isTrue("slot1 was skipped",
                    zf.getEntry("states/game.jar-slot1.state") == null);
            Check.isTrue("rms packed under rms/", zf.getEntry("rms/a.rms") != null
                    && zf.getEntry("rms/b.rms") != null);
            Check.eq("state bytes round-trip", read(zf.getEntry("states/game.jar.state"), zf),
                    "slot zero");
            Check.eq("rms bytes round-trip", read(zf.getEntry("rms/b.rms"), zf), "rms b");
            String manifest = read(zf.getEntry("manifest.txt"), zf);
            Check.isTrue("manifest names the game",
                    manifest.indexOf("title=孤岛余生2\n") >= 0);
            Check.isTrue("manifest counts the files",
                    manifest.indexOf("states=1\n") >= 0
                            && manifest.indexOf("rms=2\n") >= 0);
            Check.isTrue("manifest lists the rms files",
                    manifest.indexOf("rms_file=rms/a.rms\n") >= 0);
        } finally {
            zf.close();
        }

        Check.section("nothing to pack");
        File emptyZip = new File(tmp, "empty.zip");
        SaveArchive.Counts none = SaveArchive.write(emptyZip, "empty", "e.jar", 0L,
                new ArrayList<File>(), new ArrayList<File>());
        Check.eq("no entries are counted", none.states + none.rms, 0);
        ZipFile empty = new ZipFile(emptyZip);
        try {
            Check.isTrue("empty archive still has a manifest",
                    empty.getEntry("manifest.txt") != null);
        } finally {
            empty.close();
        }
        Check.done();
    }

    private static File file(File file, String text) throws Exception {
        OutputStream os = new FileOutputStream(file);
        os.write(text.getBytes("UTF-8"));
        os.close();
        return file;
    }

    private static String read(ZipEntry entry, ZipFile zf) throws Exception {
        java.io.InputStream in = zf.getInputStream(entry);
        java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
        byte[] buffer = new byte[4096];
        int n;
        while ((n = in.read(buffer)) != -1) {
            out.write(buffer, 0, n);
        }
        in.close();
        return new String(out.toByteArray(), "UTF-8");
    }
}
