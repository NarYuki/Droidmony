# Droidmony open-issue digest — 2026-12-30 / Droidmony 未关闭 issue 汇总（2026-12-30）

## Scope / 统计口径

**EN.** All issues with `state = open` in `NarYuki/Droidmony`, read on 2026-12-30 (UTC) through the GitHub API, newest first. **75 open issues** were returned; GitHub's repo badge reports 102 open, which counts pull requests as well. Issue numbers below are written without a leading `#` so that reporters are not pinged. Figures are a snapshot.

**中文.** 数据取自 `NarYuki/Droidmony`，条件 `state = open`，读取时间 2026-12-30（UTC），按创建时间从新到旧。**共取到 75 条未关闭 issue**；仓库页显示的 102 个 open 还包含 Pull Request。文中编号一律写纯数字、不加井号，避免给报告者发通知。数字是快照。

## Labels / 标签分布

Labels overlap, so the column does not sum to 75. 标签可重叠，合计数不等于 75。

| Label / 标签 | Count / 条数 |
|---|---|
| `bug` | 27 |
| `phone report` | 18 |
| `enhancement` | 7 |
| `needs triage` | 34 |
| `needs info` | 3 |
| `wontfix` | 1 |
| no label at all / 完全无标签 | 23 |

**EN.** 34 of 75 still sit in `needs triage`, and 23 have no label at all — nearly half the backlog has not been classified yet.

**中文.** 75 条里有 34 条仍挂在 `needs triage`，另有 23 条完全没有标签——接近一半的待办还没被分类过。

## Themes / 主题归类

Mutually exclusive; together they equal 75. 互斥归类，合计 75。

| # | Theme / 主题 | Count / 条数 | Representative issues / 代表编号 |
|---|---|---|---|
| 1 | GPU / PanVK / Turnip rendering and drivers / GPU 渲染与驱动 | 13 | 220, 213, 194, 167, 159, 124, 110, 92, 71, 54, 35, 31, 4 |
| 2 | Boot failure — stuck at a percentage, at the logo, or driver refused / 启动失败 | 13 | 219, 215, 199, 197, 153, 144, 137, 111, 76, 64, 46, 33, 97 |
| 3 | Insufficient information / 信息不足 | 11 | 221, 202, 161, 148, 117, 115, 82, 26, 23, 21, 12 |
| 4 | Device and feature support requests / 设备与功能支持请求 | 12 | 205, 174, 157, 156, 102, 101, 75, 68, 67, 39, 22, 7 |
| 5 | System and hardware services / 系统与硬件服务 | 6 | 211, 206, 203, 73, 65, 5 |
| 6 | Whole-device crash, kernel panic, session reclaimed / 整机崩溃与内存回收 | 5 | 208, 201, 95, 83, 69 |
| 7 | Single-app crash or black screen / 单个应用崩溃或黑屏 | 4 | 204, 172, 116, 44 |
| 8 | Desktop and system UI layout / 桌面与系统 UI 布局 | 3 | 143, 100, 86 |
| 9 | Audio and video / 音视频 | 3 | 216, 34, 25 |
| 10 | Performance / 性能 | 2 | 78, 40 |
| 11 | Network / 网络 | 1 | 10 |
| 12 | App store and downloads / 应用市场与下载 | 1 | 85 |
| 13 | Input method / 输入法 | 1 | 112 |

## Theme by theme / 逐主题

### 1. GPU rendering and drivers — 13 / GPU 渲染与驱动（13 条）

**EN.** Every GPU report names its silicon and the driver path, and the failures are specific rather than "looks wrong": PanVK subqueue timeouts on Tensor G3 (220), `unknown gpu_id 0xf0000203` with a render_service SIGSEGV on Mali-G2 Ultra NX (110), `mshvk import -1000072003` refusing the buffer on Mali-G610 so the wizard decodes but never presents (124), Turnip reporting `VK_ERROR_INCOMPATIBLE_DRIVER` on Adreno 845/850v2 (33, 46), the Mali G2-Ultra NX of Xring O3 simply not working (71), plus flicker, scanlines and glitches (159, 167, 194, 54, 35, 31, 92, 4). 213 is the useful counter-example: Tensor G3 reaches the desktop with `PANVK_KBASE_TILER_IR=0`.

**中文.** 每条 GPU 报告都点了硅片型号和驱动路径，而且失败描述得很具体，不是笼统的「画面不对」：Tensor G3 上 PanVK subqueue 超时（220）、Mali-G2 Ultra NX 上 `unknown gpu_id 0xf0000203` 伴随 render_service SIGSEGV（110）、Mali-G610 上 `mshvk import -1000072003` 拒绝缓冲，导致开机向导能解码却不上屏（124）、Adreno 845/850v2 上 Turnip 报 `VK_ERROR_INCOMPATIBLE_DRIVER`（33、46）、玄戒 O3 的 Mali G2-Ultra NX 完全不可用（71），其余是闪烁、扫描线、渲染错乱（159、167、194、54、35、31、92、4）。213 是一条很有价值的反例：Tensor G3 加上 `PANVK_KBASE_TILER_IR=0` 能进桌面。

### 2. Boot failure — 13 / 启动失败（13 条）

**EN.** The percentage-stuck reports are the clearest: 8 % (215), 88 % (137, 76), 94 % (199), 99 % (153), 66 % (31), and 53 % during firmware download (97). Then logo-level failures: nearlink_service looping on Kirin 9000E (219), first boot never leaving the HarmonyOS logo on Adreno 825 (64), Turnip refusal stalling at the HUAWEI mark (33, 46), `init ended unexpectedly (signal 4)` on SM4250 (111), and a container that cannot start at all because `init.msh.cfg`'s HDF host number disagrees with firmware, putting composer/allocator/foundation into a signal-9 loop (144). 197 and 111 are the same story from different angles: the app says the chip is supported, the guest disagrees.

**中文.** 卡百分比的几条最清楚：8%（215）、88%（137、76）、94%（199）、99%（153）、66%（31），以及固件下载到 53% 就退（97）。再往下是卡在 logo：Kirin 9000E 上 `nearlink_service` 循环（219）、Adreno 825 上首次开机出不了鸿蒙 logo（64）、Turnip 被拒卡在 HUAWEI 标志（33、46）、SM4250 上 `init ended unexpectedly (signal 4)`（111），以及 `init.msh.cfg` 的 HDF 主机编号与固件不一致、composer/allocator/foundation 陷入 signal 9 循环导致容器根本起不来（144）。197 与 111 是同一件事的两面：应用层说芯片支持，客机不同意。

### 3. Insufficient information — 11 / 信息不足（11 条）

**EN.** Titles that are a single word or a device name: "Flicker" (221), "browser 无法显示" (172), "oppo k13 pro 无法运行" (202), "Vivo X300 Pro report" (148), "Samsung a05s" (117), "Tecno pova curve 2" (115), "卓易通" (82), "Matebook pro bug" (26), "HUAWEI Pura 70 Standard" (23), "Not booting" (21), "Redmi note 13 4G" (12). Several carry no body at all.

**中文.** 标题只有一个词或一个机型：「Flicker」（221）、「browser 无法显示」（172）、「oppo k13 pro 无法运行」（202）、「Vivo X300 Pro report」（148）、「Samsung a05s」（117）、「Tecno pova curve 2」（115）、「卓易通」（82）、「Matebook pro bug」（26）、「HUAWEI Pura 70 Standard」（23）、「Not booting」（21）、「Redmi note 13 4G」（12），其中几条连正文都没有。

### 4. Device and feature support requests — 12 / 设备与功能支持请求（12 条）

**EN.** Kirin coverage dominates: overseas Kirin variants (174), MatePad Mini (157), Mate 40 Pro (156, already marked `wontfix`), Kirin 9050 Pro (22). Then GPU/SoC asks: Mali-G710 (67), Exynos 2200 (102). Feature asks are bigger: a PC mode for everyone (101), exposing Android location to HarmonyOS for weather (205), wiring up AppGallery downloads with a real Huawei device (7), the optional root-assisted performance and power mode (68), auto-recovery on boot (39), and folding firmware support for Pura X Max (75).

**中文.** 麒麟覆盖是主线：海外版麒麟（174）、MatePad Mini（157）、Mate 40 Pro（156，已标 `wontfix`）、麒麟 9050 Pro（22）。接着是 GPU/SoC：Mali-G710（67）、Exynos 2200（102）。功能类的胃口更大：让所有人都有 PC 模式（101）、把 Android 定位开放给鸿蒙做天气（205）、有华为真机时打通应用市场下载（7）、可选的 Root 性能与功耗增强模式（68）、开机自动恢复（39），以及折叠屏固件 Pura X Max（75）。

### 5. System and hardware services — 6 / 系统与硬件服务（6 条）

**EN.** Sensors and services rather than rendering: compass stuck at 0 µT because the guest sensor HDF service is unavailable (211), Petal Maps staying blank after a HUKS attestation error (206), a signature-profile handoff failing for development apps (203), 1 TB of host storage misread as 4 TB (73), the first Bluetooth-in-container experiment (65), and "harmony pc cannot create a user" (5).

**中文.** 这一组不是渲染，而是服务：指南针恒为 0 µT，因为客机 sensor HDF 服务不可用（211）；Petal Maps 在 HUKS 证明失败后一直空白（206）；开发调试应用传递签名配置文件失败（203）；宿主机 1T 被识别成 4T（73）；容器内蓝牙的第一次实验（65）；以及「harmony pc 无法创建用户」（5）。

### 6. Whole-device crash, kernel panic, session reclaimed — 5 / 整机崩溃与内存回收（5 条）

**EN.** Xiaomi 14T Pro rebooting with a kernel panic after browsing (208), the Mali kernel driver panicking when the browser opens on vivo V2359A/MT6989 (95), OPPO Find X7 restarting with the browser (69), HarmonyOS being killed by Android within two minutes on 6 GB phones (83), and the leftover-process sweep missing app-spawned runtimes because `argv[0]` is the `libmsh.so` path rather than "msh" (201).

**中文.** 小米 14T Pro 浏览后内核 panic 重启（208）；vivo V2359A/MT6989 上打开浏览器把 Mali 内核驱动打崩（95）；OPPO Find X7 配合浏览器重启（69）；6GB 内存机型上鸿蒙两分钟内被 Android 杀掉（83）；残留进程清理漏掉应用自己拉起的运行时，因为 `argv[0]` 是 `libmsh.so` 路径而不是 "msh"（201）。

### 7. Single-app crash or black screen — 4 / 单个应用崩溃或黑屏（4 条）

**EN.** Cangjie runtime pages dying with SIGSEGV inside `libcangjie-runtime.so FillInStackTrace`, e.g. `@cangjie-tpc/prism_hybrid` (204); Flutter-built HarmonyOS apps opening to a black screen with an error (44); `NoSuchMethodError: readAllBytes` on Android 12 plus a 28 fps black screen on Adreno 642L (116); the browser not displaying (172).

**中文.** 加载仓颉运行库的页面在 `libcangjie-runtime.so FillInStackTrace` 里 SIGSEGV，例如 `@cangjie-tpc/prism_hybrid`（204）；Flutter 打包的鸿蒙应用打开即黑屏并报错（44）；Android 12 上 `NoSuchMethodError: readAllBytes`，以及 Adreno 642L 上 28 FPS 的黑屏（116）；浏览器无法显示（172）。

### 8. Desktop and system UI layout — 3 / 桌面与系统 UI 布局（3 条）

**EN.** Tablet container desktop cropped first horizontally then vertically, traced to `const.window.phyrotation.offset` plus the DPI mapping, with a verified workaround attached (143); the PC container failing on tablets in portrait because Android 16+ ignores the orientation request (100); the "run extensions from non-AppGallery sources" toggle silently reverting after identity verification (86).

**中文.** 平板容器桌面先左右后上下被裁剪，定位到 `const.window.phyrotation.offset` 加 DPI 映射，并附了已验证的绕过配置（143）；PC 容器在平板上竖屏失败，原因是 Android 16+ 忽略方向请求（100）；「运行非应用市场来源的扩展」开关在身份验证后无声地又关回去（86）。

### 9. Audio and video — 3 / 音视频（3 条）

**EN.** Video playback showing corrupted frames (216), audio stutter with occasional ripple artifacts (34), and GLES (Zink) lacking `GL_EXT_YUV_target`, so mpv and friends fail or crash when OHCodec Surface hardware decoding is enabled (25).

**中文.** 视频播放画面异常（216）、音频卡顿并偶现波纹（34）、GLES（Zink）缺 `GL_EXT_YUV_target`，导致 mpv 这类应用开启 OHCodec Surface 硬解时失败或闪退（25）。

### 10. Performance — 2 / 性能（2 条）

**EN.** OPPO Find X9 Pro (Dimensity 9500 / Mali-G1 Ultra) boots but the UI is badly laggy (78), and a Redmi K90 tuning recipe claims 10 → 120 fps (40).

**中文.** OPPO Find X9 Pro（天玑 9500 / Mali-G1 Ultra）能启动但界面严重卡顿（78）；另有一份红米 K90 的调优方案，实测 10 FPS → 120 FPS（40）。

### 11. Network — 1 / 网络（1 条）

**EN.** Flutter apps time out on network requests and hang while the browser browses fine (10) — guest networking works at the socket layer but not through the app's stack.

**中文.** Flutter 应用网络请求超时卡死，而浏览器能正常上网（10）——客机在 socket 层能通，但走应用自己的网络栈就不通。

### 12. App store and downloads — 1 / 应用市场与下载（1 条）

**EN.** Honor 200 Pro cannot download themes or apps (85).

**中文.** 荣耀 200 Pro 主题与应用都无法下载（85）。

### 13. Input method — 1 / 输入法（1 条）

**EN.** MetasequoiaIME fails to open because fd-relative lookups cross a bind mount (112) — a container filesystem detail, not an IME bug.

**中文.** MetasequoiaIME 打不开，原因是 fd-relative 查找跨过 bind mount（112）——这是容器文件系统细节，不是输入法本身的 bug。

## Observations / 观察到什么

1. **EN.** GPU is the single biggest bucket (13/75) and the reports are unusually actionable: SoC, driver, exact error token. / **中文.** GPU 是最大的一类（13/75），而且报告的可操作性异常高：型号、驱动、具体错误串都给齐了。
2. **EN.** Boot failure is equally large (13/75), and the percentage-stuck reports cluster at 8/53/66/88/94/99 %, which suggests a small number of stall points rather than 13 unrelated bugs. / **中文.** 启动失败同样占 13/75，卡点集中在 8/53/66/88/94/99%，更像是少数几个停滞点，而不是 13 个互不相干的 bug。
3. **EN.** Driver coverage requests (Kirin variants, Mali-G710, Exynos 2200) outnumber feature ideas, and one of them is already `wontfix` — the support matrix, not the roadmap, is what users are pushing on. / **中文.** 驱动覆盖类请求（麒麟各版本、Mali-G710、Exynos 2200）多于功能点子，其中一条已标 `wontfix`——用户真正在推的是支持矩阵，不是路线图。
4. **EN.** Nearly half the backlog is unclassified: 34 `needs triage` plus 23 unlabelled, and 11 titles carry no symptom at all. / **中文.** 近一半待办没分类：34 条 `needs triage` 加 23 条无标签，另有 11 条标题完全无症状。
5. **EN.** Whole-device failures (kernel panic, Android reclaim) are few but severe — two of them reboot the phone and one kills the guest in two minutes on 6 GB. / **中文.** 整机级故障数量少但严重——两条直接重启手机，一条在 6GB 机型上两分钟就把客机杀掉。

## Suggestions / 建议（按成本从低到高）

1. **EN.** Close the 11 empty titles as `needs info` with one canned reply listing device, Android version, GPU, Droidmony build and `logcat`. / **中文.** 用一条固定话术（机型、Android 版本、GPU、Droidmony 构建号、`logcat`）把那 11 条空标题一次性归为 `needs info`。
2. **EN.** Record the 8/53/66/88/94/99 % stall points as named stages in the boot log, so each percentage report maps to one component instead of a number. / **中文.** 把 8/53/66/88/94/99% 这些卡点在启动日志里命名成阶段，让每个百分比报告都能对应到一个组件，而不只是一个数字。
3. **EN.** Start a GPU support matrix page (SoC × driver × working flag × workaround), seeded with 213 (`PANVK_KBASE_TILER_IR=0`), 110, 124, 33, 46, 71 — it would answer most of theme 4 in one link. / **中文.** 建一张 GPU 支持矩阵（SoC × 驱动 × 是否可用 × 绕过方法），先用 213（`PANVK_KBASE_TILER_IR=0`）、110、124、33、46、71 打底，主题 4 里大半问题一个链接就能回答。
4. **EN.** Split `needs triage` into `gpu`, `boot`, `soc-support`, `phone-report`, so the 34-item queue becomes four short ones. / **中文.** 把 `needs triage` 拆成 `gpu`、`boot`、`soc-support`、`phone-report`，34 条的队列就变成四条短队列。
5. **EN.** Give theme 6 (kernel panic / Android reclaim) its own tracking issue — two reboots and one 2-minute kill are the reports most likely to lose users. / **中文.** 为主题 6（内核 panic／被 Android 回收）单开跟踪 issue——两次重启加一次两分钟被杀，是最容易流失用户的那一批。

---

*Data read from the public API; every number above is a real issue in `NarYuki/Droidmony`. If the figures are stale, re-read with `state=open`. / 数据由公开 API 读取，文中每个编号都是 `NarYuki/Droidmony` 里真实存在的 issue；若数字已过时，用 `state=open` 重读即可。*
