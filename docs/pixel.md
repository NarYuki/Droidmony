# Droidmony Pixel · Tensor G4 实验版

本分支基于 [NarYuki/Droidmony](https://github.com/NarYuki/Droidmony/tree/ec408a954bc2c5ca2b1f7ed4fb267c3b0e2dabbd)。安装包显示为 **Droidmony Pixel**，应用 ID 为 `moe.n4tsu.ash.pixel`，可与上游应用共存。两个应用的容器互相独立。

## 使用

1. 在 Tensor G4 手机上安装本地签名的 `Droidmony-Pixel-*.apk`。已安装同签名的 Pixel 版时直接覆盖安装。卸载应用会删除其中的容器。
2. 创建手机容器或使用现有容器。APK 不含 HarmonyOS 固件。新建时由应用下载，或导入你有权使用的固件。首次设置会显示进程数和电池限制。相机、麦克风、位置、通知都可暂时跳过。
3. 在容器列表中选择 **启动**，首次启动需要安装系统应用。屏幕停在开机标志时请保持前台，不要反复点启动。出现鸿蒙欢迎页后自行选择语言、地区及后续设置。
4. 从屏幕上方用三指下滑打开 Droidmony 菜单，可返回容器列表或关闭系统。若与安卓手势冲突，可在 Droidmony 设置中切换到屏幕按钮。
5. 在 **容器 → 设备详情 → 系统编辑 → 显示** 中可以切换图形驱动、渲染分辨率、绘图引擎和背景模糊。正常关闭容器再启动后生效。实测配置为 **Mali · Android Vulkan**、**面板原生分辨率**、**DDGR · Vulkan** 和开启背景模糊。
6. 在鸿蒙 **设置 → 显示和亮度** 中关闭智能分辨率，并将屏幕刷新率设为「高」。不同固件的选项可能不同。Pixel 的 Android 桌面仍可使用原来的分辨率。

## 图形实现

- 实测设备为 Google Pixel 9 Pro XL，Tensor G4，Android 17，4 KiB 内存页。测试容器为 Pura 70 Pro+，HarmonyOS 7.0.0.107 SP8。
- 前台窗口请求 1344 × 2992、120 Hz 的显示模式，鸿蒙渲染和触控使用同一组尺寸。Android 仍可因省电、发热、分屏或应用切换调整显示模式。面板刷新率与应用实际呈现的独立帧数是两个指标。
- 输入适配跟踪 [Android 触点编号](https://developer.android.com/develop/ui/views/touch-and-input/gestures/multi)，表内位置变动时仍为每根手指保留对应的 [Linux 多点触控槽位](https://docs.kernel.org/input/multi-touch-protocol.html)。手机窗口同时传递最多十个触点，失去焦点时释放触点。仅当最后一个抬起事件遇到管道已满时，按 8 毫秒间隔重试，最多六次。
- 鸿蒙 Vulkan 驱动将命令和资源编号传给同一应用内的 Android 子进程，由系统 Vulkan 加载器调用 Mali 驱动。OpenGL ES 通过 Zink 转到 Vulkan。缓冲区的共享内存与图像资源分别管理。同步用的互斥量和元数据位于单独的普通内存文件，远离显示像素。
- 显示驱动使用 Android 合成器的释放信号和 Vulkan 时间线信号量管理缓冲区复用。在本次固件测试中停用局部重绘能避免滚动结束后残留黑块。自定义系统参数仍可覆盖默认值。
- 在新图层开始显示时，前三帧分别指定目标显示时间，其后让 Android 自动排队。队列使用 [Android 12 起的缓冲区背压接口](https://developer.android.com/ndk/reference/group/native-activity#asurfacetransaction_setenablebackpressure)。[SurfaceFlinger 源码](https://android.googlesource.com/platform/frameworks/native/%2B/master/services/surfaceflinger/SurfaceFlinger.cpp)在判断当前图层是否已有排队缓冲区时，会检查事务是否使用自动时间戳。
- 实测手机固件会复制显示服务返回的同步文件，保留原描述符。显示驱动在帧完成且 16 个帧槽轮换后，用内核 [F_DUPFD_QUERY](https://github.com/torvalds/linux/blob/v6.12/fs/fcntl.c) 比较打开的文件对象，再回收仍属于该帧的副本。这样可以避免长时间滚动后耗尽描述符。没有该功能的内核会回退到同步等待，可能降低帧率。
- CPU 兼容模式使用 Mesa Lavapipe 和 LLVM，在不支持实测 GPU 路径的场景可用于诊断。其动画和三维性能有限。骁龙设备保留 KGSL 和 Turnip 路径，未做骁龙实机回归。
- 早期试验包曾在图形初始化时导致 Pixel 整机重启。请勿使用旧测试包。当前构建启动前校验五个图形库，手机容器另校验三个外设驱动，使用 Android 提供的 Vulkan 接口，不直接打开 Mali 内核设备。出现异常退出或新显示服务崩溃时会停止自动启动。重要数据请另行备份。
- 上游 [尚未支持的功能](../README.zh.md#尚未支持) 仍有限制，其中包括应用市场下载、通话短信、部分外设和相机模式。请把实测结果限定在列出的设备、固件和场景。

## 前台定位、传感器和触感

关闭容器后，点设备卡片进入 **系统编辑**。在 **定位、传感器和触感** 中可以分别启用 **卫星定位**、**运动传感器**、**环境传感器** 和 **触感反馈**。四项默认关闭，启用后在下次启动时生效。每次启用时都校验对应服务库的文件大小、SHA-256 和主机启动参数。鸿蒙 7.0.0.107 SP8 的传感器事件长 80 字节，时间戳、向量和数据长度位于偏移 32、48 和 72。其他固件可能沿用相同的库名却改变内存布局。匹配失败时会跳过相应服务，电脑镜像不包含这三个驱动。

- 卫星定位只使用 Android 的 [GPS_PROVIDER](https://developer.android.com/reference/android/location/LocationManager#GPS_PROVIDER)。只有主动开启此开关且已授予 [精确位置权限](https://developer.android.com/develop/sensors-and-location/location/permissions) 才会启用通道。单独授权获取 Wi-Fi 名称不会打开此开关。鸿蒙应用也需有相应权限。请仅对信任的容器开启此功能，容器中的系统服务和获准应用可能保存或使用收到的位置。
- 桥接程序只响应前台订阅，每秒最多请求一次更新。失焦、关闭鸿蒙屏幕或断开连接会撤销订阅。恢复前台后丢弃旧回调、旧位置和重复时间戳。没有读取历史位置、使用网络定位、后台位置权限或记录坐标的代码。未接入辅助定位、地理围栏、卫星列表及原始测量。只在无定位权限的隔离应用中使用模拟数据验证过服务加载与收发，真实搜星速度、精度、应用授权流程和地图导航尚未验证。
- 定位接口参考 OpenHarmony 的 [GNSS 适配接口](https://github.com/openharmony/drivers_peripheral/blob/448a669f3555f90d042e3f7dd02972a9478381da/location/gnss/hdi_service/location_vendor_lib.h) 和 [HDI 类型](https://github.com/openharmony/drivers_interface/blob/master/location/gnss/v2_0/GnssTypes.idl)。适配库放在 `vendor/lib64/` 下，保留固件 `vendor/lib64/hw/` 下的设备库。
- 运动开关提供加速度、陀螺仪、重力、线性加速度和游戏旋转矢量。环境开关提供光照、磁场、气压和距离感应。两个开关都打开时还会提供包含地磁参考的旋转矢量。只列出 Android 实际具备的传感器。传感器读数只在已订阅、鸿蒙窗口可交互、屏幕亮起且 Android 已解锁时转发。失去焦点后暂停，恢复前台后按当前订阅继续。连续采样上限为 100 Hz，按状态变化上报的传感器保留最后一次变化。桥接程序不将传感器读数写入文件。
- 传感器格式按 [SensorTypes.idl](https://github.com/openharmony/drivers_interface/blob/master/sensor/v3_0/SensorTypes.idl)、[Sensor Agent](https://github.com/openharmony/sensors_sensor/blob/8ebc4cb9b1316697776711513713e8dd1963a32f/interfaces/inner_api/sensor_agent_type.h) 和 [Android SensorEvent](https://developer.android.com/reference/android/hardware/SensorEvent) 转换。气压单位为 hPa，磁场为 μT，照度为 lx。没有色温和红外亮度读数时相应字段固定为零。距离感应使用近和远两种状态。四元数按 x、y、z、w 排列。鸿蒙应用仍需有相应权限。
- 触感只映射短按、长按等有限的界面反馈，使用 Android 的系统触感设置。未实现自定义波形、强度调制、长时间振动或闹钟唤醒。
- 接口参考 OpenHarmony 的 [传感器 VDI](https://github.com/openharmony/drivers_peripheral/blob/448a669f3555f90d042e3f7dd02972a9478381da/sensor/interfaces/v1_0/isensor_interface_vdi.h)、[回调](https://github.com/openharmony/drivers_peripheral/blob/448a669f3555f90d042e3f7dd02972a9478381da/sensor/interfaces/v1_0/isensor_callback_vdi.h)、[振动 VDI](https://github.com/openharmony/drivers_peripheral/blob/448a669f3555f90d042e3f7dd02972a9478381da/vibrator/interfaces/v1_1/ivibrator_interface_vdi.h) 和 [驱动模块结构](https://github.com/openharmony/drivers_hdf_core/blob/master/interfaces/inner_api/host/uhdf/hdf_load_vdi.h)。Android 侧使用 [运动传感器](https://developer.android.com/develop/sensors-and-location/sensors/sensors_motion) 和 [View 触感反馈](https://developer.android.com/develop/ui/views/haptics/haptic-feedback)。

## 从源码构建

在 Linux 上按[上游构建步骤](building.zh.md)先准备 sysroot、Turnip、GLES 和 chip。建议使用 JDK 21、Android SDK 37.1、Android NDK r29 和 bsdtar。Pixel 构建还需要以下输入。

1. 让 `$SYSROOT/vulkan/vulkan/` 下的头文件和 `VK_XML` 指向的 Vulkan 注册表来自同一版本。测试版本为 1.4.341。实测 `vk.xml` 的 SHA-256 为 `006807a47518e9ab23ecf7f4c95d936aab477a20d27a9a7ac23cedefb7210178`。生成器会从注册表生成两端共用的编解码代码。
2. 为 CPU 兼容模式准备包含提交 `3d8cf514edb55209111fbda3dbc6d6cb48717af0` 的 Mesa Git 仓库、libdrm 2.4.134 源码、Meson、Ninja、Clang 和 LLVM 21.1.8。构建机上需要可执行的 `llvm-config`，配置时可通过 `LLVM_CONFIG` 指定。
3. 准备 AArch64 musl 静态库目录。实测使用 Alpine 3.25 的 `usr/lib` 布局。包括 `llvm21`、GCC 15 的头文件与静态库、libstdc++、libffi、libxml2、zlib、zstd、libunwind 和 liblzma。若 libunwind 和 liblzma 位于另一目录，设置 `LVP_EXTRA`。精确路径见 [prepare-lavapipe.py](../drivers/mesa/prepare-lavapipe.py)。

```sh
# 将路径改成本机构建目录，建议在未压缩、区分大小写的文件系统上构建。
export LVP_MESA=/path/to/mesa LVP_DRM=/path/to/libdrm
export LVP_LIBS=/path/to/aarch64-musl/usr/lib
export VK_XML=/path/to/vulkan/registry/vk.xml
sh drivers/mesa/lavapipe.sh
PIXEL=1 sh build.sh all
sh tests/pixel/check.sh --payload
sh tests/pixel/build.sh
```

应用输出在 `build/droidmony.apk`。使用自己管理的签名密钥时沿用上游的签名配置。保留同一签名才能覆盖安装。仅运行 Gradle 可能重复打入旧的本地库，修改驱动后请重新构建和打包。不要将本地密钥、固件、容器目录或设备日志加入 Git。

## 验证显示

`tests/pixel/check.sh` 在构建机检查刷新节奏、重复提交、跨进程句柄传递、独立元数据、后台重试、外设订阅和资源回收。增加 `--payload` 会解开实际资源包，验证面板、触控、进程检查和驱动校验清单。`tests/pixel/build.sh` 编译额外的组件测试，不会连接手机。独立图形测试需要由测试者依法提供匹配的运行库和字体，测试目录不含系统启动程序，不能用正式容器替代。

独立测试应用需要编译 `tests/pixel/Main.java`、`tests/pixel/TouchInputCheck.java` 和应用的 `PixelGraphics`、`PixelDevices`、`PixelLocation`、`PixelPanel`、`PixelTouch`、`PixelTouchInput`。它用模拟的双指手势和独立管道检查缩放、换指、失焦和抬起重试。做外设测试时，需要在测试应用私有的 `files/root/vendor/lib64/` 中提供匹配的 `libsensor_interface_service_3.1.z.so` 和 `libvibrator_interface_service_2.0.z.so`。测试只核对这两个文件的摘要，振动回调由测试窗口接收。可选的 `motion-client` 和 `touch-client` 供匹配的鸿蒙容器前台测试使用，分别统计重力事件和[查询触感能力](https://github.com/openharmony/sensors_miscdevice/blob/master/interfaces/inner_api/vibrator/vibrator_agent.h)，均不随正式 APK 安装。

### 同步文件、绘图命令和外设检查

- 在隔离测试目录运行 `timeline stress` 可使用系统 Vulkan 驱动连续导出并按序释放 48,000 个同步文件。主机端的 `tests/fence_copies_test.cc` 把自身描述符上限设为 256，检查 10 万帧、同号复用和交付给其他进程的副本。
- 在生成 Vulkan 桥接代码后编译 `tests/command_record_test.cc`。它用内存中的接收端检查跨线程录制、批次溢出和超大命令。独立程序 `record` 接受 `bench` 或 `bench ui` 两种微基准参数。结果以微秒计，不能用来推算系统帧率。
- `decode` 在独立线程中核对 Android 端解码后的句柄、嵌套输出和数组。它使用测试用的本地回调，不需要访问图形设备。可加参数 `bench` 测试 60 万次调用的耗时。
- `tests/pixel/Main.java` 的 `devices` 模式使用没有定位权限的独立测试应用。除上述运行库外，需在隔离目录提供对应的传感器、振动和 GNSS 服务库及本项目三个外设驱动。程序将触感事件送给测试视图，将模拟位置交给独立 GNSS 测试进程，不给正式容器注入任何位置。测试应用不应申请定位权限。

### 独立的字形与图形检查

以下测试在手机的临时测试目录运行。需要与被测手机固件版本匹配的运行库和字体。不要复制个人数据、系统启动程序或账号信息。运行前关闭正式容器。

- 准备一个独立的 `/data/local/tmp/` 子目录，放入 `build/msh`、`build/lib/` 下的 `libscreen.so`、`libpixelspawn.so`、`libpixelvk.so`，以及 `build/tests/pixel/pixel-allocator` 和 `tests/pixel/isolated.sh`。保留可执行文件的权限。
- 在子目录的 `root/` 中准备固件对应的动态链接器、系统库、图形库、字体和字体配置，沿用固件原有目录结构。将 APK 资源包内的图形驱动放在相同的 `root/vendor/lib64/` 相对路径下。测试程序来自 `build/tests/pixel/bin/`，放在 `root/system/bin/`。测试脚本拒绝有 `init` 或 `data` 的目录。
- 测试系统合成器专用的资源复用时，另建 `renderer/`，复制 `libscreen.so`、`libpixelspawn.so`，把 `build/tests/pixel/pixel-render` 放在此目录并命名为 `libpixelvk.so`。此程序只负责给测试进程提供独立的缓存目录。正式 APK 不含这个测试程序。

在上述临时目录中运行以下 Android shell 命令。每条命令都重新启动测试进程，异常超时只影响这组组件。

```sh
sh isolated.sh gralloc-guest
sh isolated.sh --renderer subpass-check --icd --screen 1344 2992
sh isolated.sh gles-test libEGL_impl.so libGLESv2_impl.so --offscreen
sh isolated.sh --renderer text-check 1344 2992 68 44
sh isolated.sh --renderer text-check 1344 2992 12 44 paragraph
for set in cjk symbol emoji tools sc-all symbol-all emoji-all; do
    sh isolated.sh --renderer text-check 1344 2992 4 34 "$set" || break
done
```

`text-check` 的四个数字依次是宽、高、每页帧数和像素字号。第 5 个参数可选，指定后每个字形单独排版。前四个范围分别为 U+4E00–9FFF、U+F0000–F3FFF、U+1F300–1FAFF 和 U+2000–2BFF。后三项分别扫描简体中文、符号、表情字体的全部非零 Unicode 标量，每项检查 1,112,063 个候选码位。程序先统计当前字体有映射的码位，再将这些字形分别绘制在 GPU 和 CPU 画布上。明暗两种背景各自复测，比较同一背景的重复绘制结果和两种画布的着色范围。单个码位的测试未覆盖所有字体切换、组合字符或应用界面。

第五个参数是 `paragraph` 时，程序会在有[共享字体集](https://github.com/openharmony/docs/blob/master/zh-cn/application-dev/reference/apis-arkgraphics2d/capi-drawing-font-collection-h.md)和[段落布局接口](https://github.com/openharmony/docs/blob/master/zh-cn/application-dev/reference/apis-arkgraphics2d/capi-drawing-text-typography-h.md)的固件上绘制 15 组自制短句。保持固件字体回退设置，补齐其 `system/usr/icu/` 中对应的 ICU 数据。每组使用两种字重和两种颜色，覆盖中文换行、不同书写方向、组合附加符号、带肤色或零宽连接符的表情。检查布局后未解析字形数、每段是否有字、CPU 与 GPU 的着色范围和 GPU 重绘一致性。CPU 与 GPU 使用相同布局，一致的结果无法排除共同的选字或排版问题。

### 视频格式和 GPU 取色

`media-check` 使用内存里的彩色测试图，支持 24（NV12）、25（NV21）、35 和 36 两种 10 位格式。35 和 36 仅色度顺序不同，解码器都要请求 Android 的 [P010](https://developer.android.com/reference/android/media/MediaCodecInfo.CodecCapabilities#COLOR_FormatYUVP010) 格式。图像行距按设备实际报告的 [stride](https://developer.android.com/reference/android/media/MediaFormat#KEY_STRIDE) 处理。

在临时测试目录内运行以下命令，仅验证图形路径。程序用鸿蒙原生缓冲区接口导入合成图像，经 Vulkan 的 YCbCr 采样器转为 RGB，逐像素比较 BT.709 有限范围的 CPU 参考值。

```sh
sh isolated.sh --renderer media-check 2 24 648 362
sh isolated.sh --renderer media-check 2 36 1344 2992
```

需要测试 Android 编解码器时，在独立测试应用的 `files/root/system/bin/` 放入 `media-check`，其余运行库与图形测试一致。启动独立应用时传入以下参数。每一组使用一个新进程，结束后退出该测试应用。

```sh
adb shell am start -W -n moe.n4tsu.ash.pixel.displaytest/moe.n4tsu.ash.Main \
  --ez video true --ei codec 1 --ei format 35 --ei width 1920 --ei height 1080
```

`codec` 为 0 时测 H.264，为 1 时测 H.265。以 `PixelDisplayCheck` 的 `VIDEO COMPLETE` 为完成标志。程序自行生成 12 帧，检查重编码后解码所得的图像、时间戳、行尾填充、色块和流结束标志，并比较首个解码画面的 GPU 采样结果。没有使用相机或用户相册。检测不涵盖 HDR 色调映射、受保护内容、播放器界面和音画同步。

### 静音播放

在独立测试应用的 `files/root/system/bin/` 放入 `pcm-check`，包含 `libaudio_primary_impl.z.so` 和图形测试所用的运行库。启动参数为 `--ez native true --ez pcm true`。测试向播放设备提交全零的 44.1 kHz 单声道、48 kHz 双声道 16 位 PCM 和 48 kHz 双声道浮点 PCM，检查位置推进、暂停、恢复和播完。以三组 `resume and drain OK` 和最后的 `PCM COMPLETE` 为成功标志。不会请求录音或调节系统音量。这个测试不评价音质、延迟和蓝牙输出。

### 相机图像转换

`camera-check` 是独立的 Android 命令行程序，无需申请相机权限。它把合成的 YUV 数据交给相机预览和拍照共用的转换代码。检查三平面、NV12、NV21、末行没有填充、180° 旋转、色度偏移、RGBA 转换和工作线程启动失败。尺寸从 2 × 2 到 4096 × 3072。测试还会验证各平面长度，避免把截断的图像作为完整画面处理。行距和像素间距来自 [Android NDK 图像接口](https://developer.android.com/ndk/reference/group/media#aimage_getplanedata)。测试不涉及相机设备和真实照片。

### 测量真实呈现间隔

在已授权的测试机上，保持鸿蒙窗口在前台，在一个可滚动的页面连续滑动。以下示例在一个独立的测试目录里取样，使用 Android 合成器实际呈现的时间戳。命令按 Linux 主机写法给出。

```sh
testdir=$(adb shell mktemp -d /data/local/tmp/dm-frames.XXXXXXXX | tr -d '\r')
case "$testdir" in /data/local/tmp/dm-frames.????????) ;; *) exit 1 ;; esac
adb push build/tests/pixel/frame-clock tests/pixel/measure.sh "$testdir/"
adb shell chmod 700 "$testdir/frame-clock"
adb shell sh "$testdir/measure.sh" 9 > sample.txt
python3 tests/pixel/frames.py sample.txt
adb shell rm "$testdir/frame-clock" "$testdir/measure.sh"
adb shell rmdir "$testdir"
```

每段运动单独记录。如果只需计算部分时间段，可在 `END_NS` 之前加入一行 `WINDOW_NS 起点 终点`，时间为同一单调时钟的纳秒值，含两端。分析时仍检查文件中所有采集记录的连续性。使用 `measure.sh` 的标记格式时，相邻两次历史记录必须至少有一条相同的呈现记录，且两次采集的时间差不得超过 500 毫秒。缺失、顺序错误或中断时请重新采集。脚本去除重复轮询的行，按不同的实际显示时间计算帧率，保留区间内的所有长间隔。只在静止界面采样时，鸿蒙可能不提交新画面。连续滚动、切换页面、启动和待机应该分开看。图层的呈现次数可以衡量帧间隔，仍需用重复绘制、截图和实机观察检查字形、闪点和花屏。

### 抽查黑白闪点

在独立的 Android 测试目录中放入 `build/tests/pixel/spots` 并设置执行权限。只在可公开的测试页面使用，在设备终端运行以下命令。截图直接送入检查程序，程序只输出统计量和校验值。

```sh
./spots --check
screencap | ./spots
```

当前程序读取带有四个 32 位字段头部的 RGBA 或 RGBX 原始数据。按竖屏设置列表的布局取水平 2.5% 到 95%、垂直 23% 到 92% 区域。检查周围 8 个像素都明亮的极暗点和周围都暗的极亮点。对比多次取样的校验值，可以区分静止和变化的画面。这项检测会遗漏多像素缺陷和两次取样之间的闪烁，图标、细字也可能命中，需要结合截图判断。截图会影响帧率，所以与上面的呈现测量分开进行。

### 逐帧验证闪点检测

用 `PIXEL_FRAME_CHECK=1 sh native/build.sh` 编译测试库，并重新构建独立测试应用。将刚编译的 `gralloc-guest` 放进独立应用的 `files/root/system/bin/`，在测试手机上运行以下命令。

```sh
adb shell am start -W -n moe.n4tsu.ash.pixel.displaytest/moe.n4tsu.ash.Main --ez native true --ez scan true
adb logcat -d -s PixelCheck:I PixelDisplayCheck:I
```

此模式只用于测试，默认构建不链接检查模块。在 1344 × 2992 面板上，测试图有效高度为 2989 行，另外三行用于检查存储填充。移动条纹总共 360 帧，其中有 60 帧包含刻意注入的标记。应看到 `inspected=360 skipped=0 failed=0` 和 `black=30 white=40 marked=60 peak=2`。程序在本应用的 GPU 完成信号到达并提交显示事务后，通过 [AHardwareBuffer 的 CPU 读取接口](https://developer.android.com/ndk/reference/group/a-hardware-buffer#ahardwarebuffer_lock)检查一个图层，忽略行填充和透明度，只输出计数。多图层、受保护或不支持的格式会跳过。相邻帧亮度统计相等不一定代表画面完全相同。此法读取本应用已交给 Android 的原始图层，无法检测屏幕面板或合成后的闪烁。扫描会延长逐帧处理时间，测帧率时请关闭。

### 检查列表是否真的在移动

仍使用上面的独立检查库，将启动参数 `--ez scan true` 改为 `--ez scroll true`。测试程序使图案上下移动 5 轮，每次移动 7 像素，在折返点保留一帧相同的画面。360 帧之间共 359 个间隔，应得到 `up=175 down=175 still=9 unsure=0 max=7 total=0`。日志标签 `PixelShift` 使用三列数字，分别对应图层的帧号、相对前一帧的纵向位移和匹配质量。正数向下，负数向上。首帧没有前一帧可供比较，因此没有位移记录。

检查程序只在测试时读取未受保护的单层图像。对高度 26% 到 90% 范围内每行的四小段像素做亮度统计，与上一帧按不同纵向偏移逐一比较。位移搜索范围为 ±128 像素。质量值是最小误差相对于相隔至少三行的次优误差的降幅百分数，低于 50 时标记为不确定。空白区域、重复图案、大幅跳转、缩放和混合方向运动可能无法判断。该方法适用于竖屏测试列表，不用于测量游戏帧率。检查模块只输出间隔统计，不保存画面。完成后会清空两帧的临时亮度统计。

### 用显示完成时间交叉检查

在专门用于测量的构建中，可运行 `PIXEL_PRESENT_TRACE=1 sh native/build.sh` 后重新打包。默认构建不包含这个采集模块。它使用 Android [呈现信号](https://developer.android.com/ndk/reference/group/native-activity#asurfacetransactionstats_getpresentfencefd) 与 [libsync](https://developer.android.com/ndk/reference/group/sync) 获取每次事务的实际完成时间。日志里只有会话号、帧序号、合成器接收时间和呈现时间。与只看窗口刷新率相比，这种方式能够发现同一次刷新内提交的多幅画面。

```sh
# 测试构建中的鸿蒙已在前台。只读取对应进程在本次运动期间的 PixelPresent 日志。
pid=$(adb shell pidof moe.n4tsu.ash.pixel | tr -d '\r')
case "$pid" in ''|*[!0-9]*) exit 1 ;; esac
adb logcat -d --pid="$pid" -v raw -s PixelPresent:I > present.log
python3 -B tests/pixel/present.py --start-ns "$START" --stop-ns "$STOP" present.log
```

`START` 和 `STOP` 为同一设备单调时钟的纳秒值，可以用前述 `frame-clock` 在操作前后分别记录。最后一帧之后等至少 200 毫秒再读取。首帧按合成器接收时间筛选，末帧按实际呈现时间筛选。脚本检查帧序号连续性和重复合并，区间内的长间隔全部计入。若合成器不提供呈现时间，改用前述 SurfaceFlinger 方法。

要复算多段滑动，在同一会话内准备两个纯数字文本文件。把 `PixelPresent` 的每条记录按帧序号排好，四列用空格分开，写入 `sample.frames`。每行依次为会话号、帧序号、接收时间和呈现时间。在 `sample.windows` 中每行记录一段滑动的开始、结束时间，单位均为单调时钟纳秒。窗口不能重叠，前后应当各留一帧界定范围。运行 `python3 -B tests/pixel/gestures.py sample`。可以传入多个文件名前缀。加 `--diagnostic` 可以复盘带有未确认帧的样本。若 Android 在首末有效帧之间返回两个零时间戳，脚本会单独报告未确认数，计算帧率时保留前后完整的时间间隔。缺失帧号、时间倒退、边界不清的样本仍会报错。

`first_mean_ms` 是从窗口起点到首次符合条件的画面呈现之间的平均耗时。若用 `frame-clock` 在 `adb shell input` 前后记时，此数值包含注入命令的时间。确认呈现帧数不会扣除显示内容相同但独立呈现的两帧。滑动期间的帧率按每段首末呈现帧之间的总间隔数除以总时长计算。超过一个半刷新周期的间隔单独计数，120 Hz 时阈值为 12.5 毫秒。

### 离线逐帧报告

在数据目录放入上述记录和一个 `report.json`，运行 `python3 -B tests/pixel/report.py 数据目录 帧间隔.html`。输出可直接离线打开，在不同速度、同一场景的多段采集之间切换。以下清单中，`surface` 对应 `scroll-up.sf` 和 `scroll-down.sf`，都使用 `measure.sh` 的标记格式。`fence` 对应 `test.frames` 和 `test.windows`。仅保留实际采集过的组。

```json
{
  "device": "设备与显示模式",
  "build": "版本",
  "groups": [
    {
      "label": "安装包 · 滑动",
      "scope": "在设置列表单独采集上下滑动，每段从命令发出计至返回。",
      "source": "surface",
      "traces": ["scroll-up", "scroll-down"]
    },
    {
      "label": "诊断包 · 滑动",
      "scope": "用实际触摸事件的按下和抬起时间作为边界。",
      "source": "fence",
      "traces": ["test"]
    }
  ]
}
```

每个场景应使用同一测试口径。图表按 120 Hz 面板标注。测试命令前后的计时会包含注入和返回的开销，不用于衡量触摸到实际出光的延迟。若记录了控制台或截图，请检查并移除账号、定位和通知等信息。报告需要的只有清单和数值记录。
