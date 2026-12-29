package moe.n4tsu.ash;

import java.util.LinkedHashMap;
import java.util.Map;

/** Observed markers only. This is not a diagnosis of causation. */
public final class CompatibilitySummary {
    private CompatibilitySummary() {}
    public static String summarize(Map<String, String> logs) {
        Map<String, Boolean> observations = new LinkedHashMap<>();
        observations.put("Wi-Fi enable failed", false);
        observations.put("Wi-Fi scanning unavailable", false);
        observations.put("Wi-Fi HAL service start failed", false);
        observations.put("Guest sandbox namespace access denied", false);
        observations.put("samgr exited with signal 11", false);
        observations.put("RenderService report mentions display composer 1.5", false);
        observations.put("Runtime logged ioctl 40086202", false);
        for (Map.Entry<String, String> e : logs.entrySet()) {
            String name=e.getKey(), t=e.getValue().toLowerCase(java.util.Locale.ROOT);
            if (name.equals("hilog.log") || name.equals("hilog.txt")) {
                set(observations,"Wi-Fi enable failed",t.contains("failed to enable wifi"));
                set(observations,"Wi-Fi scanning unavailable",t.contains("scanning service is not enabled") || t.contains("scan service does not started"));
            } else if (name.equals("kmsg")) {
                set(observations,"Wi-Fi HAL service start failed",t.contains("service wifi_hal_service start failed"));
                set(observations,"Guest sandbox namespace access denied",t.contains("open default namespace failed, err=13"));
                set(observations,"samgr exited with signal 11",java.util.regex.Pattern.compile("child process samgr\\(pid [0-9]+\\) exit with signal : 11").matcher(t).find());
            } else if (name.equals("rt.log")) {
                set(observations,"Runtime logged ioctl 40086202",t.contains("msh binder: ioctl 40086202"));
            } else if (name.startsWith("sysfreeze-render_service")) {
                set(observations,"RenderService report mentions display composer 1.5",t.contains("libdisplay_composer_hdi_impl_1.5.z.so"));
            }
        }
        StringBuilder out=new StringBuilder("Compatibility observations from available logs\n");
        boolean any=false;
        for (Map.Entry<String,Boolean> e:observations.entrySet()) if(e.getValue()){
            out.append("- ").append(e.getKey()).append('\n'); any=true;
        }
        if(!any)out.append("- No known markers found.\n");
        out.append("Markers do not establish a cause. Missing or rotated logs may hide events.\n");
        return out.toString();
    }
    private static void set(Map<String,Boolean> map,String key,boolean value){if(value)map.put(key,true);}
}
