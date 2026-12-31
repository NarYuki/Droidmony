package moe.n4tsu.ash;

// These dimensions belong only to the container. Android still sees its
// original panel, and SurfaceControl scales all child layers in one operation.
final class PixelPanel {
    final int width, height;
    private final int physicalWidth, physicalHeight;

    private PixelPanel(int w, int h, int renderWidth, int renderHeight) {
        if (w <= 0 || h <= 0) throw new IllegalArgumentException("invalid panel");
        physicalWidth = w;
        physicalHeight = h;
        width = Math.max(1, renderWidth);
        height = Math.max(1, renderHeight);
    }

    static PixelPanel full(int w, int h, int nativeWidth, int nativeHeight) {
        if (nativeWidth < w || nativeHeight < h) throw new IllegalArgumentException("bad display mode");
        return new PixelPanel(w, h, nativeWidth, nativeHeight);
    }

    static PixelPanel create(int w, int h, String scale) {
        // A very small window still needs a usable 360-unit phone layout.
        int narrow = Math.min(w, h);
        if ("native".equals(scale) || "100".equals(scale) || narrow < 540) return new PixelPanel(w, h, w, h);
        if ("67".equals(scale) || narrow < 720) return new PixelPanel(w, h, Math.round(w * 2f / 3), Math.round(h * 2f / 3));
        return "50".equals(scale) ? new PixelPanel(w, h, (w + 1) / 2, (h + 1) / 2) : new PixelPanel(w, h, w, h);
    }

    // A window-specific Android mode switch can change logical size and
    // density together. Always scale from the current logical bounds.
    PixelPanel relativeTo(int w, int h) {
        return w == physicalWidth && h == physicalHeight ? this : new PixelPanel(w, h, width, height);
    }

    int x(int edge) { return Math.round((float)edge * width / physicalWidth); }
    int y(int edge) { return Math.round((float)edge * height / physicalHeight); }
    int dpi(int dpi) { return Math.max(80, x(dpi)); }

    static int point(float coord, int input, int output) {
        // Map a pixel centre, including in resized views, into [0, output).
        int i = (int)Math.floor((coord + 0.5f) * output / Math.max(1, input));
        return Math.max(0, Math.min(output - 1, i));
    }

    static String parameters(String engine, boolean blur, String custom, boolean androidGpu) {
        // Leave the guest's original firmware files intact. User-defined
        // parameters at the end of msh.para take precedence over our defaults.
        StringBuilder defaults = new StringBuilder();
        // The Android display bridge scans out RGB buffers. Let Rosen blend
        // YUV with the UI on the GPU before commit. Offering an overlay and
        // handing it back to the client during PrepareDisplayLayers can
        // leave all of the player's output buffers waiting for release.
        if (androidGpu) defaults.append("persist.rosen.hardwarecomposer.enabled=0\n");
        // DDGR's partial rendering depends on a vendor-specific extension
        // to retain tiles between disconnected damage rectangles. Force a
        // complete redraw on changed frames, including the last idle frame.
        defaults.append("rosen.uni.partialrender.enabled=0\n");
        defaults.append("rosen.partialrender.enabled=0\n");
        if ("skia".equals(engine)) {
            defaults.append("persist.sys.graphic.GpuApitype=1\n");
            defaults.append("persist.rosen.disableddgr.enabled=1\n");
        }
        if (!blur) {
            defaults.append("persist.sys.graphic.blurEnabled=0\n");
            defaults.append("persist.sys.graphic.motionBlurEnabled=0\n");
            defaults.append("persist.sys.graphic.maskLinearBlurEnabled=0\n");
            defaults.append("persist.sys.graphic.SDFBlurEnabled=0\n");
        }
        StringBuilder result = new StringBuilder();
        for (String entry : defaults.toString().split("\n")) {
            int at = entry.indexOf('=');
            if (at < 0) continue;
            String key = entry.substring(0, at);
            boolean provided = false;
            for (String line : custom.split("\n")) {
                int equals = line.indexOf('=');
                if (equals > 0 && key.equals(line.substring(0, equals).trim())) {
                    provided = true;
                    break;
                }
            }
            if (!provided) result.append(entry).append('\n');
        }
        return result.append(custom).toString();
    }
}
