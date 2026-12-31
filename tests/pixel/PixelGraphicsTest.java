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
        for (int i = 0; i < 5; ++i) {
            byte[] bad = data.clone();
            bad[i * 65] = (byte)(bad[i * 65] == '0' ? '1' : '0');
            if (check(root, bad)) throw new AssertionError("stale driver " + i);
        }
        if (check(root, Arrays.copyOf(data, 4 * 65))) throw new AssertionError("truncated list");
        if (check(root, Arrays.copyOf(data, data.length + 1))) throw new AssertionError("extra data");
        Files.delete(new File(root, "vendor/lib64/passthrough/vulkan.g4.so").toPath());
        if (check(root, data)) throw new AssertionError("missing Vulkan driver");
        System.out.println("Verified graphics drivers and rejected stale, truncated and missing inputs.");
    }
}
