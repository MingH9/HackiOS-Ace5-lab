# phone.py 启动参数手册

本文对应 `main` 合入的按键版 [phone.py](../tools/ace5/phone.py)。覆盖 6 个子命令和 57 个不同的长选项。想直接上手，请先读[实机操作顺序](RUNBOOK.zh-CN.md)。本页解释各参数在什么条件下有用。所有开关以当前 checkout 的解析器、校验函数和内核实现为准，默认关闭的实验不要一次全开。

## 1. 先分清三种输入

1. **主机命令**承担临时启动、USB 传输、等待及保存日志。比如 `--kernel` 是电脑上的路径，不会出现在 XNU 命令行内。
2. **XNU boot-args** 由脚本和 [loader](../xnuloader/loader.c) 拼接。`--buttons` 产生 `ace5_buttons=1`。不能把原始的 `fb_gpu=1` 直接写成一个无前缀的 Python 参数。
3. **镜像内容和启动任务**取决于小 root、系统树及 `etc/rc.jobs`。`--metal` 不能补一个缺失的 Metal 插件。`--touch` 也不能替换错误的内核。更改任务通常要重打小 root。

### 离线核对当前版本

以下只显示帮助，不连接设备。`--serial` 是全局参数，必须放在子命令之前。示例里的 `HELP_ONLY` 只用于帮助页。真正操作要填 ADB/原厂 Bootloader 的原序列号。

```bash
python3 tools/ace5/phone.py --help
python3 tools/ace5/phone.py --serial HELP_ONLY enter --help
python3 tools/ace5/phone.py --serial HELP_ONLY run --help
python3 tools/ace5/phone.py --serial HELP_ONLY selftest --help
```

| 命令 | 作用和默认值 | 成功证据与常见误读 |
| --- | --- | --- |
| `enter --stage diagnostic` | `--stage` 默认 diagnostic。检查临时镜像和 manifest，若在已授权 Android 则核对 PKG110，重启到原厂 Fastboot | 原厂 `pineapple` 和 `unlocked=yes`，之后 `xnuloader/giulia`。诊断模式禁止执行内核 |
| `enter --stage kernel` | 使用 `out/giulia-kernel/hackios-giulia-kernel.img` | 还要核对 `build-stage=kernel`。与 XNU Mach-O 是不同文件 |
| `selftest --kernel ...` | 显式选择内核，自测使用 15 秒等待参数和单核，无需大系统 | 要有本次 `selftest-ok`。只看 `OKAY` 不够 |
| `ramdisk --image ...` | 常驻大系统，缺省为 `userland/system.apfs`。非空且小于 `0xffffffff` 字节 | `oem ramdisk` 只将下一次下载定向到系统区。完成上传不代表启动 |
| `run --kernel ... --root-image ...` | 每次打包内核、启动串与小 root。小镜像默认 `userland/root.apfs`，最大 32 MiB | 有时限看 `returned`，无时限看持续运行证据 |
| `screenshot` | 通过 loader 取得 framebuffer 并转成 PNG | 保存到 `logs/giulia`。不要与传输、取日志、正在等待的脚本并发 |
| `reboot` | 核对 loader，若仍在运行则先请求停止、取日志并查错 | 收到重启回执后再验证新的 Android boot ID |

`run` 和 `selftest` 没指定 `--kernel` 会寻找 `prebuilt/mach.development.bcm2837`，公开目录没有随附内核。触摸、物理按键、GPU、电量等还要求显式路径。两次 run 都会用到 `out/giulia-kernel/run-payload.bin`，不能同时跑两个会话。

## 2. 我们实际跑过的参数

以下为 2026-12-12 进入 iOS 的实测组合，路径换成[构建教程](FORK-BUILD.zh-CN.md)的名称。大系统必须已通过 `ramdisk --image` 传完。本轮原始系统为本地 Sileo 变体。实际内核和结果见[实测记录](STATUS.zh-CN.md)。

```bash
python3 tools/ace5/phone.py --serial "$ACE5_SERIAL" run \
  --seconds 0 --bootcpu 1 --cpus 7 --touch --buttons \
  --gpu-probe 20 --gpu-direct --gpu-keep --metal --gpu-display \
  --fb-filter bilinear --fb-hz 60 \
  --kernel local/cloud/arm64/artifacts/mach.ace5 \
  --root-image local/root-daily.apfs
```

把相同选项交给 `phone.py` 后，生成的核心字段如下。此处为了阅读分行，`<epoch>` 每轮会变。不要照抄为额外命令，loader 还会按启动方式补充根设备和调试字段。

```text
cpus=7 loader_return_after=0 epoch=<epoch> sb_delay=8
touchscreen=0 buttons=0 cpufreq=0 gpu=0 wifi=0 adsp=0
ace5_touch=1 ace5_buttons=1 ace5_gpu_direct=1 ace5_gpu_keep=1
metal=1 fb_filter=1 fb_hz=60 fb_gpu=1
ace5_gpu_probe=20 ace5_gpu_step_delay=0 bootcpu=1
```

第一组零值关闭的是旧板级路径。`gpu=0` 与 `ace5_gpu_keep=1`、`buttons=0` 与 `ace5_buttons=1` 可以同时出现。不要改成 redwood 的 `gpu=1 wifi=1 adsp=1`。两块板的外设基址可能相同，驱动还要核对 `/arm-io/device_type`。loader 的 `BOOT_LINE_LENGTH` 为 608 字节，需预留前缀和结尾 NUL，过长或重复字段会使诊断不可信。

## 3. CPU、计时和日志

| 选项 | 默认和范围 | 实际行为 |
| --- | --- | --- |
| `--seconds N` | 默认 120，0 至 3600 秒 | 1 至 3600 为有限会话，包含用户空间启动过程。0 有专门条件，见下文 |
| `--bootcpu 0` | 默认 0，仅可选 0 或 1 | 由 XNU 使用引导核，电脑会先等约 N+5 秒再查结果。不适合持续观察 USB |
| `--bootcpu 1` | 显式启用 | 让 CPU0 留给 loader 观察，XNU 从 CPU1 开始，支持多核配置及部分诊断 |
| `--cpus N` | 默认 1，范围 1 至 7 | `cpus=N` 是 XNU 核数。大于 1 要求 `--bootcpu 1`，不可与 `--cpu-khz` 或 Wi-Fi/AOP/RPMh/CRM/PDC 硬件探测混用 |
| `--verbose` | 关闭 | 增加 `-v`。是否在面板持续滚动还受输出路径和图形接管影响 |
| `--live-log` | 关闭 | 要求 CPU1 和有限时长。保存电脑侧的重叠快照，不是屏幕滚动的开关 |
| `--live-interval S` | 默认 10，0.1 至 60 秒 | 指请求快照的间隔，传输本身要耗时。不能单独开启快照 |
| `--frame-timing` | 关闭 | `touch_lat=1 cpuload=1000`，用于分析输入、合成与呈现 |
| `--render-trace` | 关闭 | 要求 `--gpu-keep`，写入 `glslow=20000 glframes=1`，逐帧日志会影响测量 |
| `--thread-trace NAME` | 关闭 | 采样指定进程。配置为 `ustacks_at=25`、每 5000 ms、最多 60 轮、每轮最多 16 个线程，附 CPU 负载 |

线程目标仅支持 `SpringBoard`、`backboardd`、`Preferences`、`wifid`、`mediaserverd`、`PosterBoard`、`CollectionsPoster`，名称大小写敏感。小 root 没有启动对应服务就看不到它的采样。

- **有限时长**。等待预算从发起运行后计算，约为时限加 60 秒。固件需要独占总线的诊断会暂时停止 USB 轮询。正常返回先保存最终日志、核对结果，再尝试截图。返回 loader 后仍需单独 reboot。
- **无倒计时**。必须同时满足 `--seconds 0 --bootcpu 1 --gpu-probe 20 --gpu-direct --gpu-keep`、GPU 步进延迟为 0、关闭 `--live-log`。`--cpus 7`、`--metal`、`--gpu-display` 和按键是本轮选择，并非无倒计时的所有必要条件。
- **观察窗口**。无倒计时时约每 2 秒采一次启动快照，最长观察约 120 秒。检查到 `stage 20 complete`、`persistent startup ready=1` 且 `result` 仍为 `running` 才确认。超时不意味着内核已停，不能据此重新发送启动命令。


## 4. 触控、实体键、电量和调频

| 主机选项 | 对应字段 | 前提、结果与边界 |
| --- | --- | --- |
| `--touch` | `ace5_touch=1` | 需要 `--kernel`，启用 Synaptics S3910。屏幕亮不表示触摸服务就绪 |
| `--buttons` | `ace5_buttons=1` | 需要 `--kernel`，通过 SPMI 观察 PON/GPIO 并向输入队列递交。默认关闭。不要和无线或电源总线诊断混用 |
| `--display-power` | `ace5_display_power=1` | 独立开关，需 `--kernel`。DSI0 面板 DCS 关/开显示，实机未验。电源键有锁屏反应不证明这个路径通过 |
| `--battery` | `ace5_battery=1` | 需显式内核和 CPU1，当前代码允许 1 至 7 核。旧单核实测可读电量计，不覆盖全部并发、电气状态或充电管理 |
| `--cpu-khz N` | `ace5_cpu_khz=N` | 默认 0 表示不请求。非零为 600000 至 1804800 kHz，需要显式内核、单个符合条件的 A520。通过硬件 LUT 向下选档，可能降低原有频率投票 |

若发现旧报错仍提到 `single-core`，以 [giulia_battery.c](../xnu/files/bsd/dev/giulia_battery.c) 中的 CPU 检查和当前脚本实际条件为准。电量计采样、状态栏显示、是否插入充电器、充电控制要分开测试。电源接口未知时保留未知，不能把 `external=-1` 解释成没插电。图形对照默认不指定频率。另见[电量计](ACE5-BATTERY-PORT.md)和[EPSS](ACE5-EPSS.md)。

## 5. A750、Metal、送屏和卡顿

| 选项 | 对应字段或默认值 | 说明 |
| --- | --- | --- |
| `--gpu-probe N` | `ace5_gpu_probe=N`，默认不启用 | 需显式内核。范围 1 至 20。阶段 3 起要 CPU1。阶段 18 起要 direct。只有探测成功不保证后端持续可用 |
| `--gpu-step-delay MS` | `ace5_gpu_step_delay=MS`，默认 0 | 0 至 3000 ms，跟踪寄存器访问时使用。大延迟不能配 keep。阶段 17 起的限时至少为 `10 + ceil(240 × MS / 1000)` 秒 |
| `--gpu-direct` | `ace5_gpu_direct=1` | 要求阶段 ≥13，使用主机管理的 CP 环 |
| `--gpu-keep` | `ace5_gpu_keep=1` | 要求阶段 20、direct、延迟 0。让 A750 后端继续提供服务 |
| `--metal` | `metal=1` | 要求 keep，匹配的驱动、AIR、RedwoodMetal.bundle 和运行任务也必须存在。部分 Metal 调用可用 |
| `--gpu-cached` | `gpu_cached=2` | 要求 keep，实验性的缓存缓冲区所有权同步。与 GitHub 编译缓存、Mesa 着色器磁盘缓存是三件事 |
| `--gpu-display` | `fb_gpu=1` | 要求 keep。启用 A750 对面板缓冲区缩放、写入等操作，仍需统计实际回退 |
| `--fb-filter bilinear` 或 `nearest` | `fb_filter=1` 或 `0` | 内核默认双线性。最近邻可能出现锯齿。只改变筛选策略，不能证明 GPU 已启用 |
| `--fb-hz N` | `fb_hz=N` | 默认 0 表示不传，由内核用 60 Hz。显式值 1 至 240。设置的是软件节拍，不能据此声称面板切到相同物理刷新率 |

### GPU 探测阶段速查

| 编号 | 依次涉及的子系统 |
| --- | --- |
| 1–5 | 1 GCC，2 GPUCC，3 CX 电源，4 XO 时钟与 GMU，5 TCM |
| 6–10 | 6 流映射，7 固件，8 SMMU，9 工作时钟，10 GMU 启动 |
| 11–15 | 11 HFI 查询，12 功耗表，13 核心固件，14 调度器内存，15 GX 电源 |
| 16–20 | 16 GPU SMMU 与固件，17 CP 初始化，18 ZAP，19 CP DMA，20 BR/BV 间接命令缓冲 |

**怎样做图形对照**。从同一台设备、同一内核、同一对镜像、同一 workload 开始，先测 `--cpus 1` 与 `--cpus 7`，其余参数保持不变。再固定核心数，只切换 `--gpu-display`。只测试滤镜时保持送屏路径一致。每轮记录冷启动和第二次打开“设置”的差异。帧间隔、超过 25 ms 的比例、GPU fence、回退次数和触摸到画面的延迟比单看 FPS 更有用。不要把带逐帧追踪的结果和无追踪结果直接相减。

选择 60 Hz 是为了保留本次可复现的节拍。早期尝试提高软件节拍时出现抖动，未取得面板切换到 120 Hz 的证据。`fb_threads` 属于[内核显示实现](../xnu/files/iokit/Kernel/MiniIOMobileFramebuffer.cpp)的内部参数，默认 3，随可用 CPU 数量限制。当前 `phone.py` 没有 `--fb-threads`。同理 `glslow_ops` 是代码里的诊断字段，不要虚构同名 CLI 选项。历史帧率、固定低频与读回测试的边界见[状态页](STATUS.zh-CN.md)。


## 6. Wi-Fi 研究选项索引

**下表供阅读源码和旧日志，不能作为打开 Wi-Fi 的启动菜单。** 默认桌面都不带这些选项。曾出现黑屏、总线卡死、USB 消失和必须用物理键恢复的情况。没有匹配当前硬件的 DT、固件证据、独立复位和回收计划，不进行带电源或控制器访问的实验。主线和 [M 分支](WIFI-HANDOFF.zh-CN.md)的参数集合不同。

### 入口与时限

这些实验应使用隔离的单核、`--bootcpu 1`、显式内核及有限会话。不要同时打开按键、DSI、GPU、触摸、调频或电量等其他硬件实验。以下区分脚本硬性限制和建议隔离的做法。具体检查在 `ace5_*_arguments` 与 `check_*_log` 中。

| 选项 | 作用与约束 |
| --- | --- |
| `--wifi-probe 1..5` | 只读交接检查。1 基线，2 CESTA/CRM 头，3 AOP 头，4 完整 SM/CRM 快照，5 HLOS ARC 投票。模式 5 还要单独核对固件布局。有限时长 |
| `--aop-channel-test` | 只开关 AOP 主机通道，10 至 300 秒，不能并行其他探测 |
| `--aop-cx-vote-test` | 从共享内存查看 CX 投票，要求已核对的固件布局。10 至 120 秒，不用实时轮询 |
| `--rpmh-read-test` | XO、CX、7 路 VRM 的资源读取。要求核对当前 DT，10 至 120 秒，无 live-log，结束后需冷重启 |
| `--crm-channel-test` / `--crm-bandwidth-test` | 互斥，分别测试空表通道和固定带宽配置。10 至 120 秒，无 live-log，随后需冷重启 |
| `--wlan-pdc-table FILE` | 当前手机 DT 中的 508 字节 PDC 属性。供 PDC 或 bring-up 使用。文件大小通过不代表内容正确 |
| `--wlan-pdc-test` | 投递 10 条厂商表消息，10 至 120 秒，无 live-log，随后需冷重启。消息获确认不代表无线已启动 |
| `--wifi-bringup-test` | 板级启动诊断，需要同机表、10 至 120 秒、无 live-log，不混其他硬件。结束核实清理和冷复位 |
| `--wifi-bringup-stage N` | 0 至 10，**默认 0 是尝试完整流程，不是零操作**。1 至 10 是停止上限，详见[阶段表](WIFI-HANDOFF.zh-CN.md) |
| `--wifi-crm-all-states` | 诊断中写入 5 个 CRM 状态，不能与要求默认 CRM 的 Stage 4 分支一起用 |

### Stage 4 的互斥子模式

以下十个参数由同一 argparse 互斥组管理。都需要适用的 Stage 4 和默认 CRM。部分路径主动触发复位、访问 DBI 或训练链路，不能仅凭外层写着 4 就认定不会接触更深硬件。

| 选项 | 用途 |
| --- | --- |
| `--wifi-sm-diag` | 读 PHY 起动后的 CESTA 状态 |
| `--wifi-sm-tables` | 核对程序表初态和 PERST 保持状态 |
| `--wifi-sm-stage FILE` | 暂存并撤回 80 字节原厂 CESTA 配置，不发 START |
| `--wifi-watchdog-status` | 查看 Gunyah 看门狗空闲状态 |
| `--wifi-watchdog-expiry` | 看门狗到期试验，需要至少 75 秒和外部恢复观察 |
| `--wifi-cold-reset-test` | 单独测试 loader 冷复位时限，60 至 120 秒 |
| `--wifi-cesta-start FILE` | 在已保护的复位路径下启动 CESTA，不访问 DBI |
| `--wifi-cesta-perf FILE` | 核实 CESTA 后的实际 CRM 性能等级 |
| `--wifi-cesta-dbi-id FILE` | 满足状态前提后尝试读根端 DBI ID，历史卡点之一 |
| `--wifi-cesta-endpoint FILE` | 在独立复位保护下尝试训练和核对 CFG0 端点 ID，仍未证明可联网 |

CESTA 文件由脚本同时核对长度与固定摘要。后四项要求冷复位模式，时限 60 至 120 秒。缺失、不匹配或来源不明时停止。不可用全零表或其他设备的数据代替。

### 受条件限制的端点对照

| 选项 | 含义与额外依赖 |
| --- | --- |
| `--wifi-pcs-first` | 端点试验中调整 PCS 与 PIPE 的先后 |
| `--wifi-native-width` | 保留原生宽度字段，目标速率仍以该模式为准 |
| `--wifi-native-x1-id` | 依赖 native-width，仅为读身份接受稳定的 x1 或 x2 |
| `--wifi-preserve-speed-cap` | 依赖 PCS-first 和 native-width，保留原始速度能力。目标 Gen1 与能力上限是两件事 |
| `--wifi-pre-phy-clocks` | 依赖 PCS-first，检查提前保持时钟的影响 |
| `--wifi-stock-train-lanes` | 依赖 native-width，试验原厂训练字段 |
| `--wifi-stock-startup-perf CURRENT_DTB` | 从本机当前 DTB 核对 PCIe0 启动资源级别和三行 bw-scale，不接受任意配置 |
| `--wifi-log-reboot RUN_ID` | 仅适用于受保护的 PERF 或 endpoint 模式，要求 loader 支持、全新 16 位小写十六进制运行号。**退出码 75 仅表示已接收启动请求**，还要匹配新 Android 会话和本次 logdump |

运行失败时优先保留证据。若有 `power-reset-required=yes`、`crm-reset-required=yes`、清理失败或归还状态不明，停止再次上传，按[恢复说明](RECOVERY.zh-CN.md)核实手机状态。不能通过改参数跳过复位，或把正常回到 Android 记成 Wi-Fi 成功。
