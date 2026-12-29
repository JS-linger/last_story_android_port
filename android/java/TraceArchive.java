package org.laststory.nativeport;

import java.io.BufferedInputStream;
import java.io.BufferedOutputStream;
import java.io.DataInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.channels.FileLock;
import java.nio.channels.OverlappingFileLockException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.util.zip.Deflater;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/** Private, fixed-size ring files from one dedicated presenter run. */
final class TraceArchive {
    static final int DISABLED = 512, THUMBNAILS = 1024, ROLLING = 32768;
    static final int WEAPON = 1 << 20;
    private static final int WEAPON_SLOTS = 120, WEAPON_STRIDE = 524288;
    private static final int WEAPON_BYTES = 64 + WEAPON_SLOTS * WEAPON_STRIDE;
    private static final int FRAMES = 16384, FRAME_BYTES = 128 + FRAMES * 256;
    private static final int MOTION_SLOTS = 256, MOTION_STRIDE = 512;
    private static final int MOTION_BYTES = 64 + MOTION_SLOTS * MOTION_STRIDE;
    private static final LinkOption NO_LINK = LinkOption.NOFOLLOW_LINKS;

    final long session;
    final int pictures;
    final boolean thumbnails;
    final boolean motion;
    final boolean weaponRequested;
    final int weaponFrames;

    private TraceArchive(long session, int pictures, boolean thumbnails, boolean motion,
                         boolean weaponRequested, int weaponFrames) {
        this.session = session;
        this.pictures = pictures;
        this.thumbnails = thumbnails;
        this.motion = motion;
        this.weaponRequested = weaponRequested;
        this.weaponFrames = weaponFrames;
    }

    // A recording launches once with its own flags. It never edits preferences.
    static int recordingOptions(int saved, boolean weapon) {
        int options = (saved | 4 | THUMBNAILS | ROLLING) & ~(64 | 128 | DISABLED | WEAPON);
        return weapon ? (options | WEAPON) & ~(1 << 19) : options;
    }

    // Native capture holds a whole-file POSIX write lock for the duration
    // of the game process. Don't read, delete or export an active capture.
    private static FileLock lock(FileInputStream input) throws IOException {
        try {
            FileLock lock = input.getChannel().tryLock(0, Long.MAX_VALUE, true);
            if (lock != null) return lock;
        } catch (OverlappingFileLockException busy) {
            // Another reader is exporting in this process.
        }
        throw new IOException("Close the game and finish any export first.");
    }

    static void clearPrevious(File root) throws IOException {
        File dir = new File(root, "trace15");
        if (!Files.isDirectory(dir.toPath(), NO_LINK)) return;
        File frames = new File(dir, "frames.bin"), scenes = new File(dir, "scenes.bin");
        File motion = new File(dir, "motion.bin");
        File weapon = new File(dir, "weapon.bin");
        if (!Files.isRegularFile(frames.toPath(), NO_LINK)) {
            Files.deleteIfExists(scenes.toPath());
            Files.deleteIfExists(motion.toPath());
            Files.deleteIfExists(weapon.toPath());
            return;
        }
        try (FileInputStream input = new FileInputStream(frames); FileLock held = lock(input)) {
            Files.deleteIfExists(scenes.toPath());
            Files.deleteIfExists(motion.toPath());
            Files.deleteIfExists(weapon.toPath());
            Files.delete(frames.toPath());
        }
    }

    // The headers are little endian. Check all dimensions before exporting so
    // a short run or damaged file cannot turn into an arbitrary file copy.
    private static ByteBuffer header(InputStream input, int bytes, String magic) throws IOException {
        byte[] prefix = new byte[bytes];
        new DataInputStream(input).readFully(prefix);
        if (!magic.equals(new String(prefix, 0, 8, StandardCharsets.US_ASCII)))
            throw new IOException("Unexpected capture format.");
        return ByteBuffer.wrap(prefix).order(ByteOrder.LITTLE_ENDIAN);
    }

    private static int sceneBytes(File file, long session, boolean rolling) {
        if (!Files.isRegularFile(file.toPath(), NO_LINK)) return 0;
        try (FileInputStream input = new FileInputStream(file)) {
            ByteBuffer h = header(input, 72, "TLSSC015");
            int width = h.getInt(12), height = h.getInt(16);
            // Old rolling captures and all sparse thumbnails are 160 × 90.
            if (!(width == 160 && height == 90) && !(rolling && width == 320 && height == 180)) return 0;
            int stride = 32 + width * height * 4, bytes = 64 + 200 * stride;
            if (h.getInt(8) != 1 || h.getInt(20) != 4 || h.getInt(24) != 200
                    || h.getInt(28) != stride || h.getLong(32) != session || file.length() != bytes) return 0;
            if (h.getLong(64) != 0) return bytes;
            // The first slot could be in the middle of a rewrite after a crash.
            input.getChannel().position(64 + stride);
            return new DataInputStream(input).readLong() != 0 ? bytes : 0;
        } catch (IOException ignored) {
            return 0; // The timing capture can still be used.
        }
    }

    // The small motion file contains numeric samples only. Export the exact
    // bytes validated while holding the timing file lock, even without images.
    private static byte[] motionData(File file, long session) {
        if (!Files.isRegularFile(file.toPath(), NO_LINK) || file.length() != MOTION_BYTES) return null;
        try (DataInputStream input = new DataInputStream(Files.newInputStream(file.toPath(), NO_LINK))) {
            byte[] data = new byte[MOTION_BYTES];
            input.readFully(data);
            ByteBuffer h = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
            if (!"TLSMOT38".equals(new String(data, 0, 8, StandardCharsets.US_ASCII))
                    || h.getInt(8) != 1 || h.getInt(12) != MOTION_STRIDE || h.getInt(16) != MOTION_SLOTS
                    || h.getLong(24) != session || h.getInt(32) < 0 || h.getInt(32) > MOTION_SLOTS
                    || input.read() != -1) return null;
            return data;
        } catch (IOException ignored) {
            return null; // Old or interrupted sessions may still have usable timings.
        }
    }

    // The pose ring is 60 MiB. Inspect only its header. When writing a ZIP,
    // stream from the same descriptor that passed validation, under frames.bin's lock.
    private static int weaponFrames(File file, long session, ZipOutputStream zip, byte[] buffer)
            throws IOException {
        if (!Files.isRegularFile(file.toPath(), NO_LINK) || file.length() != WEAPON_BYTES) return 0;
        try (BufferedInputStream input = new BufferedInputStream(Files.newInputStream(file.toPath(), NO_LINK))) {
            input.mark(64);
            ByteBuffer h;
            try { h = header(input, 64, "TLSWPN40"); }
            catch (IOException damaged) { return 0; }
            long last = h.getLong(32);
            if (h.getInt(8) != 1 || h.getInt(12) != WEAPON_STRIDE || h.getInt(16) != WEAPON_SLOTS
                    || h.getLong(24) != session || last <= 0) return 0;
            if (zip != null) {
                input.reset();
                add(zip, input, "weapon.bin", WEAPON_BYTES, buffer);
            }
            return (int)Math.min(last, WEAPON_SLOTS);
        }
    }

    static TraceArchive inspect(File root) throws IOException {
        return read(root, 0, false, null, null);
    }

    static TraceArchive write(File root, OutputStream dest, long session, boolean withScenes,
                              String version, String model, int api) throws IOException {
        String metadata = "version=" + version + "\nmodel=" + model.replaceAll("\\p{Cntrl}", " ")
                + "\napi=" + api + "\nthumbnails=" + withScenes + "\n";
        return read(root, session, withScenes, dest, metadata);
    }

    private static TraceArchive read(File root, long expected, boolean withScenes,
                                     OutputStream dest, String metadata) throws IOException {
        File dir = new File(root, "trace15");
        File frames = new File(dir, "frames.bin"), scenes = new File(dir, "scenes.bin");
        if (!Files.isDirectory(dir.toPath(), NO_LINK) || !Files.isRegularFile(frames.toPath(), NO_LINK)
                || frames.length() != FRAME_BYTES) throw new IOException("No complete trace.");
        try (FileInputStream input = new FileInputStream(frames); FileLock held = lock(input)) {
            ByteBuffer h = header(input, 128, "TLSFRM15");
            int options = h.getInt(32);
            long last = h.getLong(24), session = h.getLong(40);
            if ((h.getInt(8) != 1 && h.getInt(8) != 2) || h.getInt(12) != 128 || h.getInt(16) != 256 || h.getInt(20) != FRAMES
                    || session == 0 || last <= 0 || (options & DISABLED) != 0)
                throw new IOException("No recorded frames.");
            int imageBytes = (options & THUMBNAILS) != 0 ? sceneBytes(scenes, session, (options & ROLLING) != 0) : 0;
            boolean available = imageBytes != 0;
            byte[] motion = motionData(new File(dir, "motion.bin"), session);
            boolean weaponRequested = (options & WEAPON) != 0;
            File weapon = new File(dir, "weapon.bin");
            int count = 0;
            if (dest != null) {
                // A document picker can outlive the launcher activity.
                if (expected != session || (withScenes && !available))
                    throw new IOException("Capture changed. Open Last performance again.");
                try (ZipOutputStream zip = new ZipOutputStream(new BufferedOutputStream(dest, 65536))) {
                    zip.setLevel(Deflater.BEST_SPEED);
                    zip.putNextEntry(new ZipEntry("metadata.txt"));
                    zip.write(metadata.getBytes(StandardCharsets.UTF_8));
                    zip.closeEntry();
                    input.getChannel().position(0);
                    byte[] buffer = new byte[65536];
                    add(zip, input, "frames.bin", FRAME_BYTES, buffer);
                    if (motion != null) {
                        zip.putNextEntry(new ZipEntry("motion.bin"));
                        zip.write(motion);
                        zip.closeEntry();
                    }
                    if (weaponRequested) count = weaponFrames(weapon, session, zip, buffer);
                    if (withScenes) try (FileInputStream images = new FileInputStream(scenes)) {
                        add(zip, images, "scenes.bin", imageBytes, buffer);
                    }
                }
            } else if (weaponRequested) count = weaponFrames(weapon, session, null, null);
            return new TraceArchive(session, (int)Math.min(FRAMES, last), available, motion != null,
                                    weaponRequested, count);
        }
    }

    private static void add(ZipOutputStream zip, InputStream input, String name, int bytes,
                            byte[] buffer) throws IOException {
        zip.putNextEntry(new ZipEntry(name));
        while (bytes > 0) {
            int n = input.read(buffer, 0, Math.min(bytes, buffer.length));
            if (n <= 0) throw new IOException("Short trace.");
            zip.write(buffer, 0, n);
            bytes -= n;
        }
        zip.closeEntry();
    }
}
