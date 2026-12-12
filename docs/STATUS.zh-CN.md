# 功能状态与验证边界

> [对比上游公开快照](UPSTREAM-DIFF.zh-CN.md) · [查看完整启动参数](BOOT-ARGS.zh-CN.md) · [复现实机流程](RUNBOOK.zh-CN.md) · [查看 Wi-Fi 分支](WIFI-HANDOFF.zh-CN.md)

## 2026-12-12 · PKG110 实机交接

本轮代码为 [`b3f9ebd`](https://github.com/cheng343/HackiOS-Ace5-lab/commit/b3f9ebd9ec66ead07577525133ef03527eec5259)。[ARM64 构建 48908924426](https://github.com/cheng343/HackiOS-Ace5-lab/actions/runs/48908924426) 完成按键、平台守卫和显示电源主机测试，并生成 XNU 内核和两种 loader。实测内核 `mach.ace5` 的 SHA-256 为 `58997c6a8cfe81d9ca29b96cba5a598dc6b132287cc9fb98c9fc3ab2d336d9e5`。重新构建时请核对当次清单。

在一台 ColorOS 17 的一加 Ace 5 上，原厂 Fastboot 确认机型和解锁状态后临时启动。loader 自检通过，XNU 使用 `--bootcpu 1 --cpus 7`、`--touch --buttons` 和 60 Hz 软件节拍，A750 完成 stage 20。使用本地准备的 iOS 16.5 镜像进入桌面。测试后正常退出，确认同一台手机已进入新的 Android 启动会话。此次未启用 Wi-Fi 诊断或 `--display-power`。

### 按键输入与用户可见结果

下表统计退出时取回的同一份日志。每组均有按下和松开，内核与 `backboardd` 的数量一致。没有叠加启动期间的滚动快照。

| 物理按键 | XNU 记录组数 | iOS HID 事件组数 | 实际观察 |
| --- | ---: | ---: | --- |
| 电源 | 6 | 6 × `Lock` | 用户确认有反应，iOS 日志有锁屏与唤醒状态变化 |
| 音量加 | 4 | 4 × `VolumeIncrement` | 按键事件送达系统，未看到音量调节 |
| 音量减 | 13 | 13 × `VolumeDecrement` | 按键事件送达系统，未看到音量调节 |

- **输入采样**。前 3,750 次轮询里有一次读取失败，驱动记录 `error=4 status=0x8`。之后仍有成对事件。后续应复测长按、快速连按与间歇性读取失败后的松键。
- **音量反馈**。`backboardd` 已将事件分发给 SpringBoard。日志还出现 `com.apple.audio.AudioSession` 和 `com.apple.audio.SystemSoundServer-iOS` 查找失败。需分别验证服务启动、输出路由、音量值变化与音量条显示，尚未确认唯一原因。
- **面板控制**。本轮只验证了系统对电源键的响应。`--display-power` 让 [帧缓冲驱动](../xnu/files/iokit/Kernel/MiniIOMobileFramebuffer.cpp) 通过 [DSI0](../xnu/files/iokit/Kernel/giulia_display_power.h) 控制面板，当前只有主机模拟测试结果。应独立检查实体面板关屏、亮屏及恢复送帧。
- **日志核对**。输入路径为 [SPMI 采样](../xnu/files/bsd/dev/giulia_buttons_hw.h) → [按键驱动](../xnu/files/bsd/dev/giulia_buttons.c) → `/dev/redwood-touch` → [用户空间 HID](../userland/src/inject.c)。`printf` 的内核消息在正常退出时追加到日志，实时快照可能只有用户空间事件。统计时以一次会话的最终日志为准，并注意环形缓冲区可能覆盖早期记录。

## 2026-10-24 上游基线与历史测试

以下表格描述上游最初公开的单核快照，环境为 Android 16、KernelSU root。后续各轮实测独立记录，设备为 PKG110 / giulia、SM8650、Adreno 750v2 和 Synaptics S3910。[原始发布记录](RELEASE.zh-CN.md)说明该快照的范围。

| 项目 | 证据 / 当前边界 |
| --- | --- |
| UEFI、XNU、iOS 16.5 | 可到锁屏和桌面；有限时长 RAM 会话，退出返回 loader |
| 触摸 | 已收到真实 S3910 报告，用户确认“触摸正常，位置准确”；多指与长时间覆盖有限 |
| CPU | 仅一个 XNU 核心；`--bootcpu 1` 留 CPU 0 观察 USB；不声明多核可用 |
| GPU 初始化 | GMU、ZAP、SMMU、直接 CP 队列、fence 和渲染已验证 |
| UI 合成与送屏 | Mesa Freedreno 的 FD750，GPU 缩放、清除和面板缓冲写入已验证 |
| Metal | 部分 compute、fragment、索引/深度、drawable 与 CAMetalLayer；非完整兼容层 |
| 默认壁纸 | 15 个图层本地转 PNG，保留 CAML；尺寸、alpha 和 sRGB 像素对比匹配 |
| Wi‑Fi | 未适配；能打开某个设置页面不等于可联网 |
| 蓝牙、蜂窝、音频、相机、充电管理 | 未完成 Ace 5 适配，不用 redwood 的状态代替 |
| 持久化安装 | 本版本不提供；设备系统分区没有在这些验证中刷写 |

面板缓冲为 1264×2780，stride 5056；iOS 的渲染尺寸是 1125×2436。GPU 对输出做缩放。GPU 固定 231 MHz，无完整 DVFS 和原生 DPU page flip。

## 2026-10-23 GPU / Metal 历史实测

2026-10-23 的 10 分钟显示压力会话记录：

- 4,440 次 GPU 送屏，0 次 CPU 送屏回退，合成路径未记录 CPU 拷出。
- 600 帧 Metal 应用绘制，0 次读回失败；fence 27,777 / 27,777 完成。
- 送屏驱动阶段加权平均约 1.7789 ms；这不含整帧的应用逻辑、合成与调度。
- 像素读回覆盖恒等、最近邻/线性放大、裁剪、面板尺寸及清除等 8 种情形。
- fragment 扫描输入 271 个：263 个完成绘制，2 个不能创建 pipeline，6 个无法提供其声明的纹理；不能将 271 个全部计为支持。

测试 recipe、读回程序和判定器保留在 `tools/ace5/`。原始设备日志、截图、系统文件不公开；这里的统计是历史验证摘要，不是第三方独立复测或完整 Metal 一致性认证。

## 历史单核桌面优化

固定脚本交替滑动桌面和操作 Settings，对照 backboardd 的 Mesa 默认线程与 inline 命令生成：

| 指标 | 默认线程 | inline 首次 | inline 重复 |
| --- | ---: | ---: | ---: |
| 桌面面板缓冲完成次数/秒 | 51.29 | 54.30 | 53.35 |
| 桌面间隔 >25 ms 比例 | 15.10% | 9.12% | 10.61% |
| Settings 完成次数/秒 | 55.06 | 54.18 | 53.30 |

这些是日志中的缓冲完成间隔，不是相机/光学测量的真实面板刷新率。Settings 有小幅回退；桌面仍受单核 CPU 约 93–94% 占用、GPU 固定低频、CPU 缓存同步和当前显示实现限制。“GPU 在工作”和“所有动画流畅”是不同问题。

两轮均通过 8 项送屏读回、263 项 fragment 绘制和 2 次全尺寸 drawable 验证。下一步应测量 CPU、GPU 和呈现阶段各自耗时，再决定多核、频率或 DPU 的改造，不把未验证试验算作成果。

## 已知问题

- 用户曾报告桌面、Wi‑Fi 页面、飞行模式后卡死；sleepd/configd 补齐修复了一个重复的系统服务等待路径，其他死机原因仍未完全排除。
- GPU 没有完整每进程隔离和 hang recovery，异常命令可能导致 CrashDump 或 USB 消失。
- 部分 Metal API、shader/纹理格式、应用和系统服务未覆盖；不承诺 App Store/Apple ID 可用。
- RAM 会话不是日用系统；重启会丢失 RAM 文件变化。
- 早期快照未包含后续的 Wi-Fi PCIe 诊断。当前主线已有诊断代码，尚未实现可用的 Wi-Fi 连接。

不要用一个总进度百分比替代这些功能与验证范围。

## 机型守卫修复（主机验证）

旧 Wi-Fi、音频 DSP 初始化只用 SoC 外设基地址判断机型，但 redwood 与 giulia 的这个地址都是 `0x00400000`；相机入口原来没有板型检查。因此，误用上游启动参数可能进入 POCO 的硬件访问路径。

修复改用 loader 已写入的 `/arm-io/device_type`，只允许精确匹配 `redwood` 的设备启动这些旧硬件驱动；同样保护了原本没有板型检查的扬声器探测、振动和闪光灯入口。缺失、损坏和未知身份均拒绝；`giulia` 不会因为基地址相同而放行。QEMU 仅保留 `wifi_step=N wifi_lx=1` 模拟检查和 `cam=5 cam_fake=1` 假相机画面；假相机线程退出后也显式返回，避免继续访问 MMIO。

这项修复阻止错误驱动启动，不增加 Ace 5 的 Wi-Fi、音频或相机功能，也不证明整个启动链不会死机。没有改动 GPU、SIM/蜂窝、存储写入策略或分区流程。主机回归测试入口见[架构与开发](DEVELOPMENT.zh-CN.md)；仍需完整 XNU 构建与实机验证。

## GPU 与启动失败处理修复（主机回归）

- GPU 服务发布期间收到的停止请求会保留，避免随后被“就绪”状态覆盖，导致退出等待超时。发布服务仍在 owner 锁外执行。
- 空命令、过滤后没有命令，以及超出 CP 间接缓冲长度限制的提交会在公共入口拒绝，避免把参数错误误判为 GPU 卡死并永久停用当前后端。
- loader 在分配内核窗口和复制段之前检查 XNUP 长度、文本终止、条目填充、Mach-O 命令与段范围、入口点。USB 短传使旧 payload 失效；取消系统 RAM 镜像上传也取消下一次下载模式，重复会话会清除旧 UFS 请求状态。
- `phone.py` 仅接受本次命令对应的成功结果，先保存失败诊断再报错；轮询失败时尽力保存已暂存日志，修正 CPU 0 等待导致的超时预算重复计算。
- 主机 GMU 固件检查器与实际内核解析器对齐：最多 32 块、元数据先于数据、单次预留不超过 1 MiB。

以上为源码和合成输入、调用桩、受控线程交错的主机验证。未使用真实固件或手机，未完成整套项目构建，不增加 Wi-Fi、SIM/蜂窝或相机支持；这些改动也没有改变 Ace 5 的分区写入策略。

## 2026-11-14 GPU 卡顿审计与待验证测量

本节与上面的历史基线分开记录。本轮两次单核 RAM 会话仍能复现卡顿；日志确认 Mesa 使用 FD750，GPU stage 20 与最终 fence 完成，未记录显示路径 CPU 回退或 GPU 等待超时。这些证据说明 GPU 在工作，不代表帧率、触摸延迟或稳定性已经达标。

- 两轮 EAGL 采样帧分别有 207/213、153/159 帧没有从 IOSurface 重传纹理。日志只采样首次及周期性帧，不能把它当成全部帧统计；反复上传也不能据此认定为持续卡顿的主要原因。
- 首次复杂帧分别出现约 5.87 秒、3.35 秒的整帧墙钟时间。它包含 CPU、GL 调用与调度，不是 GPU 执行时间；没有上传的后续帧也存在超过 100 ms 的尖峰。当前日志不足以将这些尖峰归因于编译或某个驱动阶段。
- 显示端活跃统计窗口约为 33–57 次缓冲完成/秒，GPU 等待均值约 0.8–1.3 ms，软件节拍等待约 7.6–8.6 ms。它们不是光学面板刷新测量；空闲窗口不能当成交互帧率。EAGL 的 `waiting` 字段还包含镜像 blit、flush 与提交，不能替代显示端的 GPU 等待计数。
- 源码中需要继续区分的成本包括首次 shader/program 编译、`glFinishObjectAPPLE` 使用全局 `glFinish`、未共享 IOSurface 每帧首次绑定时的整图指纹，以及单核调度。没有为了试验移除同步、图像更新检查或软件显示节拍。

源码新增 **`glslow_ops=1000`**，仅围绕 shader 编译、program 链接和 `glFinish` 计时，耗时至少 1000 微秒时打印 `redwood-gl: slow-op`。它覆盖内部按需创建的 plain/vblur 程序，并保留原有状态查询、调用顺序和同步语义。默认值为 0，不读取计时时钟或增加这类日志；无需打开逐帧 trace。`compile`/`link` 记录包括原调用已有的状态查询，仍不等于独立 GPU 执行时长。它也不覆盖所有可能推迟至首次 draw 的编译工作。

**这次新增的是测量，不是已证实的性能修复。** 本地只做了差异与调用覆盖检查，没有进行本地 C 编译。源码提交 `a900b14fcd51ea0c9ff71d548bafbe8d32b818bc` 已通过 [runtime 云端构建 43584699668](https://github.com/cheng343/HackiOS-Ace5-lab/actions/runs/43584699668)；下载后核对了全部 68 个组件文件的长度和 SHA-256，并确认 EAGL 产物包含新测量入口。真机冷/热页面对照仍未执行。

Mesa 25.0.7 的磁盘 shader cache 当前仍禁用：Darwin 路径原来缺少 ELF build-id，而自制 RAMFS 没有 Mesa 文件缓存所需的 advisory-lock vnode 操作。库的 Mach-O UUID 可以作为构建身份候选，但不能只打开缓存开关就宣称有命中。现有进程内 shader variant 缓存已经存在；本轮没有修改 Mesa 缓存或文件系统。当前 RAM 启动会重建 `/private/var`，即便加入可写缓存目录，也不等于重启后保留缓存。
