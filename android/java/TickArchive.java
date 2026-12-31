package org.laststory.nativeport;

import java.io.BufferedOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.nio.channels.FileLock;
import java.nio.channels.OverlappingFileLockException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.util.regex.Pattern;
import java.util.zip.CRC32;
import java.util.zip.Deflater;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/** Game-thread measurements from the two isolated timing trials. */
final class TickArchive {
    static final int LIMIT = 36000;
    private static final int MAX_SIZE = 8 * 1024 * 1024;
    private static final String HEADER =
            "hz,tick,elapsed_us,work_us,field,cinematic,event,actor,x,y,z,yaw,inertia,buttons,lx,ly\n";
    private static final String NUMBER = ",-?[0-9]+(?:\\.[0-9]+)?(?:e[+-]?[0-9]+)?";
    private static final Pattern ROW = Pattern.compile(
            "(30|60),[0-9]+,[0-9]+,[0-9]+,[01],[01],[01],[0-9]+"
            + "(?:" + NUMBER + "){5},[0-9]+(?:" + NUMBER + "){2}");
    private static final LinkOption NO_LINK = LinkOption.NOFOLLOW_LINKS;
    final int hz, count;
    final long session;

    private TickArchive(byte[] data) throws IOException {
        String bad = "Incomplete game update trace.";
        if (data.length <= HEADER.length() || data[data.length - 1] != '\n'
                || !HEADER.equals(new String(data, 0, HEADER.length(), StandardCharsets.US_ASCII)))
            throw new IOException(bad);
        int n = 0, start = HEADER.length();
        hz = data[start] == '6' ? 60 : 30;
        for (int i = start; i < data.length; ++i) {
            if (data[i] != '\n') continue;
            if (++n > LIMIT || i - start >= 224 || data[start] != data[HEADER.length()] ||
                    !ROW.matcher(new String(data, start, i - start, StandardCharsets.US_ASCII)).matches())
                throw new IOException(bad);
            start = i + 1;
        }
        count = n;
        // The picker may outlive the activity. Only export the same complete recording.
        CRC32 crc = new CRC32();
        crc.update(data);
        session = ((long)data.length << 32) | crc.getValue();
    }

    private static Path path(File root) {
        Path dir = root.toPath().resolve("trace06"), csv = dir.resolve("ticks.csv");
        return Files.isDirectory(dir, NO_LINK) && Files.isRegularFile(csv, NO_LINK) ? csv : null;
    }

    private static FileLock lock(FileChannel file) throws IOException {
        try {
            FileLock held = file.tryLock(0, Long.MAX_VALUE, true);
            if (held != null) return held;
        } catch (OverlappingFileLockException busy) {
            // An export in this process already holds the recording.
        }
        throw new IOException("Finish the test or export first.");
    }

    static synchronized void clearPrevious(File root) throws IOException {
        Path csv = path(root);
        if (csv == null) return;
        try (FileChannel file = FileChannel.open(csv, StandardOpenOption.READ, NO_LINK);
             FileLock held = lock(file)) {
            Files.delete(csv);
        }
    }

    private static synchronized byte[] snapshot(File root) throws IOException {
        Path csv = path(root);
        if (csv == null) throw new IOException("No game update trace.");
        try (FileChannel file = FileChannel.open(csv, StandardOpenOption.READ, NO_LINK);
             FileLock held = lock(file)) {
            long size = file.size();
            if (size < HEADER.length() || size > MAX_SIZE) throw new IOException("Invalid trace size.");
            ByteBuffer bytes = ByteBuffer.allocate((int)size);
            while (bytes.hasRemaining())
                if (file.read(bytes) <= 0) throw new IOException("Short trace.");
            return bytes.array();
        }
    }

    static TickArchive inspect(File root) throws IOException {
        return new TickArchive(snapshot(root));
    }

    static void write(File root, OutputStream dest, long expected, String version, String model, int api)
            throws IOException {
        byte[] data = snapshot(root);
        TickArchive trace = new TickArchive(data);
        if (trace.session != expected) throw new IOException("Test changed. Open Last performance again.");
        String metadata = "version=" + version + "\nmodel=" + model.replaceAll("\\p{Cntrl}", " ")
                + "\napi=" + api + "\nhz=" + trace.hz + "\nupdates=" + trace.count + "\n";
        try (ZipOutputStream zip = new ZipOutputStream(new BufferedOutputStream(dest, 65536))) {
            zip.setLevel(Deflater.BEST_SPEED);
            zip.putNextEntry(new ZipEntry("metadata.txt"));
            zip.write(metadata.getBytes(StandardCharsets.UTF_8));
            zip.closeEntry();
            zip.putNextEntry(new ZipEntry("ticks.csv"));
            zip.write(data);
            zip.closeEntry();
        }
    }
}
