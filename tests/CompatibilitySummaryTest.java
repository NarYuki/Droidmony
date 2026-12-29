import java.util.Map;
import moe.n4tsu.ash.CompatibilitySummary;
public class CompatibilitySummaryTest {
 public static void main(String[] args) {
  String wifi=CompatibilitySummary.summarize(Map.of(
    "hilog.txt","WifiUtils : failed to enable wifi\nscan service does not started!",
    "kmsg","Service wifi_hal_service start failed!"));
  if(!wifi.contains("- Wi-Fi enable failed")||!wifi.contains("- Wi-Fi scanning unavailable")
      ||!wifi.contains("- Wi-Fi HAL service start failed"))throw new AssertionError(wifi);
  String boot=CompatibilitySummary.summarize(Map.of(
    "kmsg","Open default namespace failed, err=13\nChild process samgr(pid 42) exit with signal : 11",
    "sysfreeze-render_service-1.log","libdisplay_composer_hdi_impl_1.5.z.so",
    "rt.log","msh binder: ioctl 40086202"));
  if(!boot.contains("- Guest sandbox namespace access denied")||!boot.contains("- samgr exited with signal 11")
      ||!boot.contains("- RenderService report mentions display composer 1.5")
      ||!boot.contains("- Runtime logged ioctl 40086202"))throw new AssertionError(boot);
  String wrong=CompatibilitySummary.summarize(Map.of("app.log","failed to enable wifi"));
  if(wrong.contains("- Wi-Fi enable failed")||!wrong.contains("No known markers"))throw new AssertionError(wrong);
  System.out.println("Compatibility summary tests passed");
 }
}
