package org.laststory.nativeport;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.zip.ZipFile;

public final class TickArchiveTest {
    private static final String HEADER =
            "hz,tick,elapsed_us,work_us,field,cinematic,event,actor,x,y,z,yaw,inertia,buttons,lx,ly\n";
    private static final String SAMPLE = ",123,2050000,15200,1,0,0,1,56.75,-3.5,0,0.123456789,7.2e-06,0,0,1\n";

    private static void check(boolean ok) {
        if (!ok) throw new AssertionError();
    }

    private interface Operation { void run() throws IOException; }
    private static void reject(Operation op) throws IOException {
        try { op.run(); }
        catch (IOException expected) { return; }
        throw new AssertionError("Accepted invalid or busy trace");
    }

    public static void main(String[] args) throws Exception {
        File root = new File(args[0]);
        Path path = root.toPath().resolve("trace06/ticks.csv");
        if (args.length > 1) {
            reject(() -> TickArchive.inspect(root));
            reject(() -> TickArchive.clearPrevious(root));
            check(Files.isRegularFile(path));
            return;
        }
        TickArchive.clearPrevious(root);
        Files.createDirectory(path.getParent());
        for (int hz : new int[]{30, 60}) {
            String csv = HEADER + hz + SAMPLE;
            Files.writeString(path, csv);
            TickArchive trace = TickArchive.inspect(root);
            check(trace.hz == hz && trace.count == 1);
            Path out = root.toPath().resolve("trial" + hz + ".zip");
            TickArchive.write(root, Files.newOutputStream(out), trace.session, "0.6.0-dev2", "Phone\nModel", 37);
            try (ZipFile zip = new ZipFile(out.toFile())) {
                check(zip.size() == 2);
                check(Arrays.equals(zip.getInputStream(zip.getEntry("ticks.csv")).readAllBytes(),
                        csv.getBytes(StandardCharsets.US_ASCII)));
                String meta = new String(zip.getInputStream(zip.getEntry("metadata.txt")).readAllBytes(),
                        StandardCharsets.UTF_8);
                check(meta.equals("version=0.6.0-dev2\nmodel=Phone Model\napi=37\nhz=" + hz + "\nupdates=1\n"));
            }
            Files.writeString(path, csv.replace("15200", "15201"));
            ByteArrayOutputStream changed = new ByteArrayOutputStream();
            reject(() -> TickArchive.write(root, changed, trace.session, "0.6.0-dev2", "Phone", 37));
            check(changed.size() == 0);
        }
        for (String bad : new String[]{HEADER, "unrelated\n", HEADER + "60" + SAMPLE.trim(),
                HEADER + "30" + SAMPLE + "60" + SAMPLE, HEADER + "60" + SAMPLE.replace("56.75", "=attack()"),
                HEADER + "60" + SAMPLE.replace("56.75", "NaN"), HEADER + "60,broken\n"}) {
            Files.writeString(path, bad);
            reject(() -> TickArchive.inspect(root));
        }
        try (java.io.RandomAccessFile large = new java.io.RandomAccessFile(path.toFile(), "rw")) {
            large.setLength(8 * 1024 * 1024 + 1);
        }
        reject(() -> TickArchive.inspect(root));
        TickArchive.clearPrevious(root);
        check(!Files.exists(path));
        Path other = Files.writeString(root.toPath().resolve("other"), HEADER + "30" + SAMPLE);
        Files.createSymbolicLink(path, other);
        reject(() -> TickArchive.inspect(root));
        TickArchive.clearPrevious(root);
        check(Files.isRegularFile(other));
        Files.delete(path);
        Files.writeString(path, HEADER + "60" + SAMPLE);
    }
}
