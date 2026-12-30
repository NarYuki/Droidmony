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
        "passthrough/vulkan.g4.so",
        "libhdi_sensor_impl.z.so",
        "libhdi_vibrator_impl.z.so",
        "vendorGnssAdapter.so"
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

    // The service names and their C++ layouts can change independently.
    // Unknown firmware should still boot with just the display drivers.
    static boolean knownService(File file) {
        String expected;
        long length;
        switch (file.getName()) {
            case "libsensor_interface_service_3.1.z.so":
                expected = "0302ba025075d96d68666f67115046a87660125da7a04bb1e934e019a5b43235";
                length = 238264;
                break;
            case "libvibrator_interface_service_2.0.z.so":
                expected = "b3963149ff65aaba0c4c32ea483d3cbcbc0675846107a8f1c90deb93e86421a9";
                length = 34544;
                break;
            case "libgnss_interface_service_2.0.z.so":
                expected = "3fcef356ecdeccb16e5fda4001a204945e68850c1d71336b0b6fc5e59bec344c";
                length = 55584;
                break;
            default:
                return false;
        }
        try {
            return file.isFile() && file.length() == length && matches(file, expected, new byte[32768]);
        } catch (IOException ignored) {
            return false;
        }
    }

    static boolean installed(File root, InputStream manifest, boolean phone) throws IOException {
        byte[] buf = new byte[131072];
        File vendor = new File(root, "vendor/lib64");
        try (BufferedReader lines = new BufferedReader(new InputStreamReader(manifest, "UTF-8"))) {
            for (String name : drivers) {
                String expected = lines.readLine();
                if (!phone && (name.equals("libhdi_sensor_impl.z.so") || name.equals("vendorGnssAdapter.so"))) {
                    if (expected == null || !expected.matches("[0-9a-f]{64}")) return false;
                    continue;
                }
                if (!matches(new File(vendor, name), expected, buf)) return false;
            }
            return lines.readLine() == null;
        }
    }

    private PixelGraphics() {}
}
