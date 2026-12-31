package moe.n4tsu.ash;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.charset.StandardCharsets;

public final class GuestLivenessTest {
    private static void write(Path dir, int id, String line) throws Exception {
        Path p = Files.createDirectories(dir.resolve(Integer.toString(id)));
        Files.write(p.resolve("cmdline"),line.getBytes(StandardCharsets.UTF_8));
    }
    private static void check(boolean expected, GuestLiveness probe) {
        if (expected != probe.enough()) throw new AssertionError("expected " + expected);
    }
    public static void main(String[] args) throws Exception {
        Path proc = Files.createDirectory(Path.of(args[0], "proc"));
        GuestLiveness probe = new GuestLiveness(proc.toFile());
        check(false,probe);
        String client = "msh\0/container\0/system/bin/sample\0sample\0";
        for (int i = 0; i < 7; i++) write(proc, i, client);
        write(proc, 7, "msh\0-d\0/container\0");
        write(proc, 8, "msh-helper\0/container\0/system/bin/other\0other\0");
        Files.createDirectory(proc.resolve("self"));
        check(false,probe);
        write(proc, 9, client);
        for (int i = 0; i < 1000; i++) check(true,probe);
        write(proc, 9, "");
        check(false,probe);
        write(proc, 10, client);
        check(true,probe);
        Files.delete(proc.resolve("0/cmdline"));
        write(proc, 11, client);
        check(true,probe);
        write(proc, 10, "msh\0-d\0/container\0");
        for (int i = 0; i < 8; i++) check(false,probe);
        System.out.println("Watchdog OK: daemon, eight guests, PID change, exit and recheck");
    }
}
