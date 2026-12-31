package moe.n4tsu.ash;

import java.io.*;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;

/** Do not start an old display driver after an incomplete in-place update. */
final class PixelGraphics {
    private static final String[] drivers = {
        "libdisplay_composer_vdi_impl.z.so",
        "passthrough/indirect/libdisplay_buffer_vdi_impl.z.so",
        "passthrough/vulkan.msh.so",
        "passthrough/vulkan.lvp.so",
        "passthrough/vulkan.g4.so"
    };

    private static boolean matches(File file, String expected, byte[] buf) throws IOException {
        if (!file.isFile() || expected == null || !expected.matches("[0-9a-f]{64}")) return false;
        MessageDigest hash;
        try {
            hash = MessageDigest.getInstance("SHA-256");
        } catch (NoSuchAlgorithmException impossible) {
            throw new AssertionError(impossible);
        }
        try (InputStream src = new FileInputStream(file)) {
            for (int n; (n = src.read(buf)) != -1;) hash.update(buf, 0, n);
        }
        byte[] b = hash.digest();
        for (int i = 0; i < b.length; i++)
            if ((b[i] & 255) != Integer.parseInt(expected.substring(i * 2, i * 2 + 2), 16)) return false;
        return true;
    }

    static boolean installed(File root, InputStream manifest, boolean phone) throws IOException {
        byte[] buf = new byte[131072];
        File vendor = new File(root, "vendor/lib64");
        try (BufferedReader lines = new BufferedReader(new InputStreamReader(manifest, "UTF-8"))) {
            for (String name : drivers) {
                String expected = lines.readLine();
                if (!matches(new File(vendor, name), expected, buf)) return false;
            }
            return lines.readLine() == null;
        }
    }

    private PixelGraphics() {}
}
