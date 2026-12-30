package moe.n4tsu.ash;

import java.io.*;
import java.nio.file.Files;
import java.util.Arrays;

// Run on an unpacked msh.bin and its adjacent msh.bin.pixel, no Android needed.
public final class PixelGraphicsTest {
    private static boolean check(File root, byte[] manifest) throws IOException {
        return PixelGraphics.installed(root, new ByteArrayInputStream(manifest), true);
    }

    public static void main(String[] args) throws IOException {
        File root = new File(args[0]);
        byte[] data = Files.readAllBytes(new File(args[1]).toPath());
        if (!check(root, data)) throw new AssertionError("matching files rejected");
        for (int i = 0; i < 8; ++i) {
            byte[] bad = data.clone();
            bad[i * 65] = (byte)(bad[i * 65] == '0' ? '1' : '0');
            if (check(root, bad)) throw new AssertionError("stale driver " + i);
        }
        if (check(root, Arrays.copyOf(data, 7 * 65))) throw new AssertionError("truncated list");
        if (check(root, Arrays.copyOf(data, data.length + 1))) throw new AssertionError("extra data");
        Files.delete(new File(root, "vendor/lib64/vendorGnssAdapter.so").toPath());
        if (check(root, data)) throw new AssertionError("missing GNSS driver");
        Files.delete(new File(root, "vendor/lib64/libhdi_sensor_impl.z.so").toPath());
        if (!PixelGraphics.installed(root, new ByteArrayInputStream(data), false))
            throw new AssertionError("PC profile needs a phone driver");
        try {
            if (check(root, data)) throw new AssertionError("missing phone driver");
        } catch (FileNotFoundException expected) { }
        File tmp = Files.createTempDirectory("pixel-service").toFile();
        File service = new File(tmp, "libsensor_interface_service_3.1.z.so");
        try {
            if (PixelGraphics.knownService(service)) throw new AssertionError("missing service");
            Files.write(service.toPath(), new byte[238264]);
            if (PixelGraphics.knownService(service)) throw new AssertionError("wrong service of the same size");
        } finally {
            Files.deleteIfExists(service.toPath());
            Files.deleteIfExists(tmp.toPath());
        }
        System.out.println("Verified 8 phone and 5 PC drivers. Rejected missing, stale and malformed files.");
    }
}
