package moe.n4tsu.ash;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;

/** The shutdown watchdog asks only whether eight guest processes are alive.
 * Recheck those same processes first and stop looking as soon as we know.
 * Used on the boot thread, independently of the user's performance overlay.
 */
final class GuestLiveness {
    private final File proc;
    private final File[] live = new File[8];
    private final byte[] scratch = new byte[1536];
    private int count;

    GuestLiveness(File proc) { this.proc = proc; }

    boolean enough() {
        if (count == live.length) {
            for (File f : live) if (!guest(f)) {
                count = 0;
                break;
            }
            if (count == live.length) return true;
        }
        count = 0;
        String[] entries = proc.list();
        if (entries == null) return false;
        for (String name : entries) {
            if (name.isEmpty() || !Character.isDigit(name.charAt(0))) continue;
            File f = new File(new File(proc, name), "cmdline");
            if (!guest(f)) continue;
            live[count++] = f;
            if (count == live.length) return true;
        }
        return false;
    }

    private boolean guest(File f) {
        // A real guest invocation has four or more fields. The daemon and
        // short-lived housekeeping commands have only three. Never retain
        // command lines or build strings for the contents of /proc.
        try (FileInputStream input = new FileInputStream(f)) {
            int n = input.read(scratch);
            if (n < 8 || scratch[0] != 'm' || scratch[1] != 's' ||
                    scratch[2] != 'h' || scratch[3] != 0) return false;
            int separators = 1;
            for (int i = 4; i < n; i++) {
                if (scratch[i] == 0) separators++;
                else if (separators >= 3) return true;
            }
        } catch (IOException | SecurityException ignored) { }
        finally { java.util.Arrays.fill(scratch, (byte)0); }
        return false;
    }
}
