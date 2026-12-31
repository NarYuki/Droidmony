package moe.n4tsu.ash;

public final class PixelPanelTest {
    private static void expect(boolean ok) { if (!ok) throw new AssertionError(); }
    public static void main(String[] args) {
        PixelPanel p = PixelPanel.full(1008, 2244, 1344, 2992);
        expect(p.width == 1344 && p.height == 2992 && p.dpi(360) == 480);
        expect(p.x(504) == 672 && p.y(1122) == 1496);
        PixelPanel switched = p.relativeTo(1344, 2992);
        expect(switched.width == 1344 && switched.height == 2992);
        expect(switched.x(672) == 672 && switched.y(1496) == 1496 && switched.dpi(480) == 480);
        expect(PixelPanel.point(1343, 1344, 1344) == 1343);
        expect(PixelPanel.point(-4, 1344, 1344) == 0);
        for (String s : new String[] {"100", "native", "67", "50"}) {
            PixelPanel q = PixelPanel.create(1008, 2244, s);
            expect(q.width * 2244 == q.height * 1008);
            int last = -1;
            for (int i = 0; i < 1008; i++) {
                int x = PixelPanel.point(i, 1008, q.width);
                expect(x >= last && x < q.width && x <= last + 1);
                last = x;
            }
            expect(last == q.width - 1);
        }
        String custom = "persist.sys.graphic.GpuApitype=2\nother=123";
        String merged = PixelPanel.parameters("skia", false, custom, true);
        expect(merged.endsWith(custom) && !merged.contains("GpuApitype=1"));
        String full = PixelPanel.parameters("ddgr", true, custom, true);
        expect(full.endsWith(custom) && full.contains("rosen.uni.partialrender.enabled=0\n"));
        expect(!full.contains("blurEnabled=0"));
        String user = "rosen.uni.partialrender.enabled=2\n";
        expect(!PixelPanel.parameters("ddgr", true, user, true).contains("uni.partialrender.enabled=0"));
        String hwc = "persist.rosen.hardwarecomposer.enabled";
        expect(full.contains(hwc + "=0\n") && merged.contains(hwc + "=0\n"));
        expect(!PixelPanel.parameters("ddgr", true, "", false).contains(hwc));
        String explicit = " " + hwc + " =1\n";
        String override = PixelPanel.parameters("ddgr", true, explicit, true);
        expect(override.endsWith(explicit) && !override.contains(hwc + "=0"));
        System.out.println("Panel mode, density switch, touch bounds and parameter overrides OK");
    }
}
