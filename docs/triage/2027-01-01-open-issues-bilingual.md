# Droidmony — Open Issue Digest / Droidmony 未关闭 Issue 汇总

Snapshot 2027-01-01 (UTC), **NarYuki/Droidmony**, `state=open`. Counts come from the issue list returned by the API at that moment.

快照时间 2027-01-01（UTC），仓库 **NarYuki/Droidmony**，`state=open`。数字取自当时 API 返回的 issue 列表。

## At a glance / 一眼看全

| | EN | 中文 |
|---|---|---|
| Open issues | **84** | **84** 条 |
| Themes | **9** | **9** 个主题 |
| Boot or firmware failure | **23** | **23** 条 |
| Device reports | **14** | **14** 条 |
| Support requests | **11** | **11** 条 |
| Newest report in set | 339, 2026-12-31 | 339，2026-12-31 |
| Oldest still open | 4 | 4 |

Label scheme as filed: `bug`, `enhancement`, `phone report`, `needs triage`, `needs info`. A large share of the open list is tagged `phone report` — a device that boots and a list of what works, which is coverage rather than a bug.

标签按报告原样：`bug`、`enhancement`、`phone report`、`needs triage`、`needs info`。未关闭清单里有相当一部分标的是 `phone report`——一台机器起来了，外加一份「哪些能用」的清单；那是覆盖面，不是 bug。

## Themes / 主题

One issue, one theme, so the counts sum to the open total. A report counts as `boot` if the container never reaches a desktop, however far it gets; a named GPU or driver fault is `render`; a bare device report is `dev`.

每条 issue 只归一个主题，故合计等于未关闭总数。只要容器没进到桌面就算 `boot`，不管卡在第几个百分比；点明 GPU/驱动的算 `render`；只是机型报告的算 `dev`。

### 1. Boot, init and firmware failures / 启动、init 与固件失败 — 23

The largest theme and the most repetitive: container init dies with SIGILL / signal 4 (303, 329, 328, 312), or the boot simply stops at a percentage and stays there — 53%, 66%, 88%, 93%, 94%, 95%, 99% (97, 31, 137, 279, 199, 306, 153). The best report in the set explains the mechanism: init uses PAC instructions and crashes on ARMv8.0 cores that lack them (303).

数量最多、也最重复的一类：容器 init 以 SIGILL / signal 4 死掉（303、329、328、312），或者启动就停在某个百分比不动——53%、66%、88%、93%、94%、95%、99%（97、31、137、279、199、306、153）。全组里最好的一条把机制讲清楚了：init 用了 PAC 指令，在缺少该指令的 ARMv8.0 核心上直接崩（303）。

- 303 — init 在缺少 PAC 的 ARMv8.0 核心上以 SIGILL（signal 4）崩溃
- 279 — 卡在 GPU 加载 93–94%
- 306 — 卡在 95%
- 64 — 红米 Turbo 4 Pro 首次开容器卡在鸿蒙开机标志
- 46 — Adreno850v2 卡在「正在启动 init」，Turnip 报 VK_ERROR_INCOMPATIBLE_DRIVER
- 97 — 固件下载到约 53%（3.7GB / 6GB）时应用自动退出

All numbers / 全部编号: 329, 328, 325, 322, 312, 306, 303, 279, 225, 202, 199, 197, 153, 137, 116, 111, 97, 76, 64, 46, 39, 33, 21

### 2. Device compatibility reports / 设备兼容性报告 — 14

Labeled `phone report`: a device boots or does not, and the reporter says what works. Useful as coverage, weak as bugs — A52s runs with graphical glitches (92), Edge 70 runs with horizontal scanlines (54), K20 Pro sticks at 66% until a config edit gets it to the desktop (31).

标签为 `phone report`：一台机器能不能起来，报告者说明哪些功能可用。当覆盖面看很有用，当 bug 看很弱——A52s 能用但画面有瑕疵（92）、Edge 70 能用但有横向扫描线（54）、K20 Pro 卡在 66%，改配置后能进桌面（31）。

- 339 — Redmi note 15 4G
- 92 — Galaxy A52s 5G：可用，有画面瑕疵
- 54 — Motorola Edge 70：可用，只有横向扫描线问题
- 31 — Redmi K20 Pro：原版卡 66%，改配置后可进桌面，Telegram Web 渲染异常
- 226 — HiSilicon Kirin + Mali-G77 报告

All numbers / 全部编号: 339, 318, 238, 226, 161, 159, 148, 117, 115, 92, 54, 31, 23, 12

### 3. Rendering, GPU drivers and artifacts / 渲染、GPU 驱动与画面瑕疵 — 13

Adreno 660 ghosting and double rendering (311), Mali driver panics when a browser opens (95), render_service SIGSEGV in panvk with an unknown gpu_id (110), the mshvk render-buffer import refused so the setup wizard decodes but never reaches the screen (124), and an Xring O3 GPU that does nothing at all (71).

Adreno 660 上重影与双重渲染（311）、打开浏览器就把 Mali 内核驱动打 panic（95）、panvk 里 render_service SIGSEGV 且 gpu_id 未知（110）、mshvk 渲染缓冲导入被拒导致开机向导能解码但画面不上屏（124），以及一颗完全不工作的玄戒 O3 GPU（71）。

- 311 — Adreno 660：界面严重重影、双重渲染、转场时帧缓冲损坏
- 124 — 渲染缓冲导入被拒（mshvk … -1000072003），开机向导能解码但画面不上屏（Kirin 8000 / Mali-G610）
- 110 — OPPO Find X10 Pro Max：render_service 在 panvk 里 SIGSEGV，gpu_id 0xf0000203 未知
- 71 — 玄戒 O3 的 GPU（Mali G2-Ultra NX）完全不工作
- 4 — 缺 GPU 驱动：UI 一直闪、没有壁纸

All numbers / 全部编号: 311, 245, 221, 194, 167, 124, 110, 95, 71, 69, 35, 25, 4

### 4. Support and feature requests / 支持范围与功能请求 — 11

Eleven requests, and they are mostly about reach: a PC mode so a phone behaves like a HarmonyOS PC (101), MatePad Mini (157) and the foldable Pura X Max (75), Mali-710/G710 (67) and Exynos 2200 (102), an optional root-assisted performance and power mode (68), and opening Huawei's app market to sideloaded packages (7).

11 条请求，主要是关于「覆盖到哪」：让手机变成鸿蒙 PC 的 PC 模式（101）、MatePad Mini（157）与折叠屏 Pura X Max（75）、Mali-710/G710（67）与 Exynos 2200（102）、可选 Root 性能与功耗增强模式（68），以及把华为应用市场对侧载包打通（7）。

- 101 — 给 Droidmony 加 PC 模式，让每台手机都变成鸿蒙电脑
- 157 — 请支持 MatePad Mini
- 75 — 请求支持折叠屏固件 Pura X Max（HOP-AL00）
- 67 — 请支持 Mali-710/G710 图形
- 68 — 可选 Root 性能与功耗增强模式（调度 / cgroup freeze / binderfs）
- 7 — 有华为真机时能否打通应用市场下载（参考 iDroid 导入授权）

All numbers / 全部编号: 317, 262, 157, 102, 101, 75, 68, 67, 65, 22, 7

### 5. App-level failures / 应用层失败 — 11

The browser is the recurring one — blank pages (172), and not working even after sideloading another browser (295). Then Petal Maps staying blank behind a HUKS attestation error (206), Honor 200 Pro unable to download themes or apps (85), HarmonyOS PC refusing to create a user (5), and a 1 TB host disk recognised as 4 TB (73).

最反复的是浏览器——白页（172），侧载另一个浏览器也照样不行（295）。其余是 Petal Maps 卡在 HUKS 认证错误后一直空白（206）、Honor 200 Pro 下不了主题和应用（85）、鸿蒙 PC 建不了用户（5），以及 1TB 宿主盘被识别成 4TB（73）。

- 172 — 浏览器无法显示
- 295 — 浏览器不能用，侧载 Aira 浏览器也一样
- 206 — Petal Maps 在 HUKS 认证错误后一直空白
- 85 — Honor 200 Pro：主题和应用都下载不了
- 5 — 鸿蒙 PC 无法创建用户
- 73 — 容量识别错误：宿主 1TB 被识别成 4TB

All numbers / 全部编号: 314, 295, 206, 203, 172, 86, 85, 73, 44, 10, 5

### 6. Performance, heat and memory pressure / 性能、发热与内存压力 — 5

Five issues, but two carry numbers worth keeping: Redmi K90 going from 10 fps to 120 fps with a tuning recipe (40), and 6 GB phones where Android kills HarmonyOS within two minutes (83). The rest is heat and stutter after a few minutes of play (313, 78).

五条，但其中两条带着值得留下的数字：红米 K90 用一套调优方案从 10fps 跑到 120fps（40）；6GB 内存的机器上鸿蒙两分钟内就被 Android 杀掉（83）。其余是玩几分钟后发热掉帧（313、78）。

- 40 — 红米 K90 卡顿优化方案（实测 10 FPS → 120 FPS）
- 83 — 6GB 内存机型：鸿蒙两分钟内被 Android 结束
- 313 — 玩一会发热、卡顿、掉帧严重
- 34 — 音频播放卡顿，渲染偶现波纹

All numbers / 全部编号: 313, 83, 78, 40, 34

### 7. Desktop layout and orientation / 桌面布局与方向 — 3

A tablet container desktop cropped left-right then top-bottom, with a verified workaround included (143), a portrait container that fails because Android 16 ignores the orientation request (100), and layout glitches on a Galaxy A23 5G (255).

平板上的容器桌面先左右后上下被裁，并附了已验证的绕过配置（143）、竖屏容器失败因为 Android 16 忽略方向请求（100），以及 Galaxy A23 5G 上的布局瑕疵（255）。

- 143 — 平板上容器桌面被裁剪（先左右后上下），附已验证的绕过配置
- 100 — MateBook Pro：竖屏启动时容器画面不转向（Android 16+ 忽略方向请求）
- 255 — Galaxy A23 5G：部分布局瑕疵

All numbers / 全部编号: 255, 143, 100

### 8. Input and keyboards / 输入与键盘 — 2

Both reports are keyboards: keyboards not working at all (316), and MetasequoiaIME failing to open when fd-relative lookups cross a bind mount (112) — the one issue here with a root cause already identified.

两条都是键盘：键盘完全不能用（316），以及 MetasequoiaIME 在 fd 相对查找跨 bind mount 时打不开（112）——这是本组里唯一一条已经定位到根因的。

- 316 — 键盘不能用
- 112 — MetasequoiaIME 在 fd 相对查找跨 bind mount 时打不开

All numbers / 全部编号: 316, 112

### 9. Insufficient information / 信息不足 — 2

Two: a single word 卓易通 (82) and a bare Matebook pro bug (26).

两条：只有一个词「卓易通」（82），以及一句「Matebook pro bug」（26）。

- 82 — 标题只有「卓易通」
- 26 — 标题只有「Matebook pro bug」

All numbers / 全部编号: 82, 26

## Observations / 观察

- **Boot percentage is the single most common sentence in this tracker.** Seven reports stop at 53%, 66%, 88%, 93%, 94%, 95% or 99% and say nothing more. Printing the stage name next to the percentage would turn most of these into one bug with seven duplicates.
- **The PAC/SIGILL finding (303) explains a whole cluster.** Any init crash reported as signal 4 on older ARMv8.0 cores should be checked against it before anything else.
- **Coverage requests outnumber defects.** 11 of 84 are support asks — PC mode, tablets, foldables, Mali-710 — which is a roadmap signal, not a backlog.
- **Two reports come with a fix already attached**: the tablet-desktop cropping workaround (143) and the Redmi K90 tuning recipe (40). Worth pulling into docs rather than leaving in the tracker.

- **「卡在百分之几」是这份 tracker 里最常出现的一句话。** 七条分别停在 53%、66%、88%、93%、94%、95%、99%，然后就没了。在百分比旁边打印阶段名，能把它们合并成一个 bug 加七个重复。
- **PAC/SIGILL 那条（303）解释了一整簇现象。** 凡是老 ARMv8.0 核心上报 signal 4 的 init 崩溃，都应先对照它。
- **覆盖请求比缺陷还多。** 84 条里 11 条是支持诉求——PC 模式、平板、折叠屏、Mali-710——那是路线信号，不是积压。
- **两条报告自带修复**：平板桌面被裁的绕过配置（143）与红米 K90 的调优方案（40）。该收进文档，而不是留在 tracker 里。

## Method / 统计口径

- Source: `list_issues`, `NarYuki/Droidmony`, `state=OPEN`, `orderBy=CREATED_AT DESC`, 100 per page, one page; `totalCount` 84, `hasNextPage=false`.
- Every number appears in exactly one theme; the generating script asserts this and the 84 total before writing.
- Titles are paraphrased or shortened in the representative lines; full original titles stay in the tracker. Parenthetical notes are this digest's.

- 数据来源：`list_issues`，`NarYuki/Droidmony`，`state=OPEN`，`orderBy=CREATED_AT DESC`，每页 100 条、单页取完；`totalCount` 84，`hasNextPage=false`。
- 每个编号只出现在一个主题里；生成脚本在写入前断言这一点以及 84 的总数。
- 代表条目对原标题做了简写，原题仍以 tracker 为准；括号内注解由本汇总添加。
