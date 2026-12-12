# HackiOS on OnePlus Ace 5

在一加 Ace 5 **PKG110 / giulia / Snapdragon 8 Gen 3（SM8650）** 上，通过临时 UEFI 和 XNU loader 在 RAM 中运行 iOS 16.5。项目基于 [YiKongk/HackiOS-Ace5](https://github.com/YiKongk/HackiOS-Ace5)，包含内核补丁、引导器、用户空间源码、主机工具和云编译流程。

> **维护说明 · 2026-12-12**
> 维护者计划停止日常维护，后续更新和问题响应没有固定安排。欢迎 fork 接手。从[与 YiKongk 上游的区别](docs/UPSTREAM-DIFF.zh-CN.md)了解改过什么，再看[实机记录和待解决问题](docs/STATUS.zh-CN.md)。

**这是实验性移植。** 在一台 PKG110 上已进入 iOS 桌面，能用触摸和电源键，也已验证正常退出回到 Android。音量键能产生系统事件，实测没有看到音量调节。Wi-Fi 尚不能联网。项目不提供日用 ROM 或持久安装包。

Apple 系统文件、SDK、设备固件、DTB、分区备份和预编译系统镜像不随源码分发。请先备份重要数据并阅读[恢复说明](docs/RECOVERY.zh-CN.md)。临时引导仍会向 `logdump` 写诊断记录，实验代码可能导致黑屏、死机或 USB 失联。

## 从这里开始

| 你的目标 | 阅读顺序 |
| --- | --- |
| 想看我们比原版多做了什么 | [上游对比和 Git 统计](docs/UPSTREAM-DIFF.zh-CN.md) → [实测结果](docs/STATUS.zh-CN.md) |
| 自己 fork、云编译、组装镜像 | [从空目录到两份 APFS](docs/FORK-BUILD.zh-CN.md) · 包含工作流选择、下载及哈希校验、IPSW 离线提取、私有 DTB 与固件、重建清单 |
| 手机已接好，准备测试 | [实机手册](docs/RUNBOOK.zh-CN.md) · Bash 与 PowerShell、备份、Si 自检、传输、有限会话、退出及核对 Android |
| 想复现上次的运行参数 | [全部 57 个长选项](docs/BOOT-ARGS.zh-CN.md) · 原始按键组合、CPU、GPU、显示、日志及互斥条件 |
| 遇到报错、黑屏或无法退出 | [按症状定位与恢复](docs/TROUBLESHOOTING.zh-CN.md) · 先分清原厂 Fastboot、临时 loader、Android 和 900e |
| 想接手 WCN7850 | [无线诊断分支与下一步](docs/WIFI-HANDOFF.zh-CN.md) · 各阶段证据、J/K/M 分支与尚未证实的部分 |

**最近一次按键实测**使用 `--bootcpu 1 --cpus 7 --touch --buttons`、`--gpu-probe 20 --gpu-direct --gpu-keep --metal --gpu-display`、`--fb-filter bilinear --fb-hz 60` 和 `--seconds 0`。这是配置摘要。完整命令还需要本地内核和小 root，并预先上传系统。新设备建议先按实机手册完成一次有限时长测试。`--seconds 0` 会让手机在脚本退出后继续运行。

## 架构与历史文档

| 文档 | 内容 |
| --- | --- |
| [GitHub Actions 云编译](docs/CLOUD.zh-CN.md) | ARM64 内核、loader、UEFI 与用户空间的构建入口和产物范围 |
| [构建与启动教程](docs/BUILD.zh-CN.md) | 依赖、XNU、Mesa/Metal、系统镜像、RAM 启动 |
| [UEFI 项目与完整教程](docs/UEFI.zh-CN.md) | Mu-Silicium 链接、固定版本、giulia 编译与打包、诊断/内核模式 |
| [功能与验证记录](docs/STATUS.zh-CN.md) | 真机结果、测试边界、帧率数据与已知问题 |
| [操作与恢复](docs/RECOVERY.zh-CN.md) | 备份、日志、退出 iOS、USB 丢失、CrashDump |
| [架构与开发](docs/DEVELOPMENT.zh-CN.md) | 源码分层、测试入口、提交规范 |
| [原始发布记录](docs/RELEASE.zh-CN.md) | 2026-10-24 上游快照的范围与排除内容 |
| [历史适配笔记](docs/ACE5.md) | 早期试验、寄存器和诊断过程；历史阶段不代表当前功能 |
| [署名和许可证](NOTICE.md) | HackiOS、XNU、Mu-Silicium、Mesa 等来源 |

## 本版本实际支持什么

| 功能 | Ace 5 状态 |
| --- | --- |
| 临时 UEFI / XNU 启动、iOS 锁屏和桌面 | 已实机验证，RAM 启动 |
| Synaptics S3910 触摸 | 已验证点击与滑动；用户确认位置准确；长期/多指覆盖仍有限 |
| Adreno 750v2 桌面渲染 | 已验证 OpenGL ES 合成、GPU 缩放/清除/写入面板缓冲 |
| Metal | 已验证部分 compute、绘制、深度格式、CAMetalLayer；不等于完整 API 支持 |
| iOS 16 默认壁纸 | 已验证，保留 CAML 动画，HEIC 图层在本地转 PNG |
| 桌面滑动优化 | 已验证减少单核线程等待；仍有顿挫 |
| CPU | 默认单核。按键实测使用 `--bootcpu 1 --cpus 7` 启动，未做持续多核压力测试 |
| 电源键 | `--buttons` 下已观察到锁屏和唤醒。独立的 `--display-power` 面板控制尚未实测 |
| 音量键 | 音量加减的按下和松开均已送达 iOS。音量条与实际输出音量仍需验证 |
| 电量计 | [早期独立实测](docs/ACE5-BATTERY-PORT.md)读到电量和容量等数据，充电状态和控制仍不完整 |
| Wi‑Fi / 蓝牙 / 蜂窝 / 音频 / 相机 / 正常充电管理 | 未完成 Ace 5 适配 |
| App Store、Apple ID、受保护内容 | 不作为可用功能承诺 |
| 持久化安装、日常数据保留 | 本版本采用 RAM 会话，不提供 Ace 5 刷机安装流程 |

上游 POCO X5 Pro（redwood）的 Wi‑Fi、音频、相机或 8 核测试结果**不能**直接当成 Ace 5 的支持情况。不要把上游 `gpu=1 wifi=1 adsp=1` 启动串套用到本设备。

## 接手开发

- **按键与音频**。从 [`giulia_buttons.c`](xnu/files/bsd/dev/giulia_buttons.c) 跟到 [`inject.c`](userland/src/inject.c) 的 `send_button`。下一步应检查 SpringBoard、音频会话和输出路由。保留电源键与音量键分开的验收结果。
- **Wi-Fi**。`main` 保留 [WCN7850 适配记录](docs/ACE5-WIFI-PORT.md)。较新的 [GPIO18/19 唤醒转发实验](https://github.com/cheng343/HackiOS-Ace5-lab/blob/6be36bc0370d072e73109e8219d24625d82214a4/docs/ACE5-WIFI-GIULIA-PDC-WAKE.md) 在独立分支 `wifi/ace5-giulia-pdc-wake`，仅验证路由配置。接手时先区分 GPIO、PCIe 链路、设备枚举和联网四个阶段。
- **图形**。结合[性能记录](docs/STATUS.zh-CN.md)分别测量应用绘制、合成与送屏耗时。部分页面仍会卡顿。

## 历史性能数据与限制

在固定工作负载中，单核桌面优化将面板缓冲更新频率从约 **51.29 次/秒**提升至 **53.35–54.30 次/秒**，超过 25 ms 的间隔比例由 **15.10%** 降到 **9.12–10.61%**。
这是缓冲完成时间统计，不是光学测得的面板刷新率；设置页面同期约有 1–2 次/秒的回退。

一次 10 分钟验证记录了 **4,440 次 GPU 送屏、0 次 CPU 回退、600 帧 Metal 应用绘制零读回错误**。送屏驱动阶段平均约 1.78 ms，不代表整帧只需 1.78 ms。GPU 仍固定在 231 MHz，原生 DPU page flip、DVFS、完整 GPU 隔离/恢复及更广应用兼容仍未完成。

曾出现桌面、Wi‑Fi 页面和飞行模式操作后卡住的报告。补齐 sleepd/configd 解决了一个可重复的系统服务阻塞原因，不能据此认为所有死机都已解决。

## 开始之前

适用机型是已解锁、可运行 root Android 的 **PKG110**；其他 SKU、OnePlus 13R 等相近设备未验证。保留可回到 Android 的启动链和自己的分区备份。

```sh
git clone https://github.com/cheng343/HackiOS-Ace5-lab.git
cd HackiOS-Ace5-lab
```

接着阅读 [构建教程](docs/BUILD.zh-CN.md) 和 [UEFI 教程](docs/UEFI.zh-CN.md)。源码树中的 `common/setup.sh` 只检查工具，不会再拉取第二个用户空间仓库。公开 Git 树不附带 `prebuilt/`。可使用自己的 Actions 构建，也可在 Linux ARM64 上准备工具链。

这套流程使用 `fastboot boot` 临时启动，默认禁用普通分区写入；loader 仍会使用 **logdump** 保存诊断。它不是“完全没有存储写入”。本次 Ace 5 验证没有刷写系统分区、重新分区或清空用户数据。

## 上游原始快照与后续来源

- 上游快照的内核和 Ace 5 工具来自 `86e5296f2e94f0ee6ec2ef00d0950572a49b7095`，桌面线程优化完成后的基线。
- 上游快照的用户空间来自 `b10b761ba73bea408841de3ae4d2550d97a0f1e3`。
- XNU：`xnu-8796.121.2`，Darwin 22.5.0 / iOS 16.5。
- UEFI：[Project-Silicium/Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium)，固定 `42fe563791e51bf5500c2e470ed294ca0c94b97c`。
- 起点：[OOSEX GANG HackiOS kernel](https://github.com/oosexgang/hackios-xnu-kernel) 与 [userland](https://github.com/oosexgang/hackios-xnu-userland)。Ace 5 适配不代表上游官方支持。

[RELEASE.json](RELEASE.json) 记录 2026-10-24 的上游快照来源。此后的修改见 [main 提交历史](https://github.com/cheng343/HackiOS-Ace5-lab/commits/main/)。物理按键和面板控制移植自 [tycykp/UniXNU-OnePlus-Ace5](https://github.com/tycykp/UniXNU-OnePlus-Ace5/tree/aaa100d19f6fb14e5897a7e496edf7838d4d4e9f)。

## 贡献与许可

请先提供机型、Android 固件版本、公开源码提交、启动参数、能否回到 Android 和脱敏后的错误片段。不要把系统镜像、固件、设备序列号、账号或网络密码上传到 issue。

开发默认 **只 commit，不自动 push**；维护者明确要求发布时再同步远端。

XNU 衍生部分保留 [APSL 2.0](LICENSE)，用户空间保留 [MIT](LICENSES/userland-MIT.txt)，其他组件以原文件头和 [NOTICE.md](NOTICE.md) 为准。本项目与 Apple、OnePlus 或 Qualcomm 无官方关联。
