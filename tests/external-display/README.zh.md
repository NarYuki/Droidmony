# 外接显示器：直接合成路径的独立测试

本模块仅测试 Android 外屏窗口、显示尺寸、Surface 切换与触控输入；不运行 HarmonyOS、完整应用或固件。

## 运行

- `bash tests/external-display/test-native.sh`: 主机 C++ 冷启动显示模式约束及现有 viewport 几何测试。
- `bash tests/external-display/test-robolectric.sh`: 指定 Android SDK 的 `ANDROID_JAR`、Robolectric 4.14.1 依赖目录 `ROBO_LIBS`、解包 AndroidX 测试 AAR 的 classes.jar 所在目录 `ANDROIDX_JARS`、API 34/35 framework jar 目录 `ROBO_FRAMEWORK` 与 Kotlin 编译器目录 `KOTLIN_HOME`。
- `bash tests/external-display/build-probe.sh`: 指定 Android SDK 34+ 的 `ANDROID_JAR`、相应 `BUILD_TOOLS`，可选 `R8_JAR`。只编译独立测试器，使用独立测试包和临时本机测试签名。不会覆盖正式应用，也不含完整运行时。

测试器实际分配测试 Bitmap，并显示源画布和当前输出 Surface 的宽高。外屏连接后默认选择唯一的公开 Presentation；多个显示器需手动选。长按切换按钮可关闭自动选择。Android 可公开有线和已连接的无线演示显示器，程序不会跨多个屏幕自动挑选。

手机为相对触控板时：单指移动、轻点左键、长按拖动、双指轻点右键、双指滚动。外屏真实键鼠事件走相同宿主接口。测试画布仅验证模块，不是 guest 帧内容。

## 验收边界

独立 Robolectric 测试通过提取本次修改的 Main 显示回调/输入适配器，使用原版 Panel，替换 JNI/guest I/O 为参数探针。主机 C++ 测试只测试显示几何，不是硬件合成。不应把这些测试当成真机 HarmonyOS 启动成功。正式合并前应使用已授权的正常 PC 来宾测试外屏冷启动 1080p/1440p/4K、手机触控板、实体输入、拔线回退、多个外屏和旋转。

新显示尺寸只允许在已停止的 PC 来宾启动前发布；热插拔保留当前来宾模式，只切换 Surface。已运行 guest 的尺寸不能被普通显示路由修改。
