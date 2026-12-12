# 故障定位与复盘 · 先看最后一个成功的阶段

先确认当前手机状态。**如果你只想退出，直接读下一节。** 如果还在电脑上构建，不需要连接或重启手机。这里的真机记录来自有限的 PKG110 实验，不保证所有系统版本、数据线或内存规格都相同。

## 1. 最短恢复路径

先看当前终端是否还在上传、取日志或等待有限会话。不要并发运行多个控制脚本。结束后先用 `adb devices -l` 和 `fastboot devices` 查看身份。

| 手机或电脑显示 | 如何处理 | 恢复判据 |
| --- | --- | --- |
| Android 已在桌面 | 不再发重启命令。核对原序列号、机型和启动完成属性 | `PKG110`、`sys.boot_completed=1`，有之前记录时还需新 boot ID |
| 原厂 Fastboot，序列号是自己的原序列号 | 确认只有自己的设备、`fastboot -s "$ACE5_SERIAL" getvar product` 返回 `pineapple`。要退出可用菜单 Start，或 `fastboot -s "$ACE5_SERIAL" reboot` | 等待同一台 Android 启动。不要对 `xnuloader` 套用此行 |
| Si / XNU / iOS，电脑只列出 `xnuloader` | 确认本次 giulia loader，等旧脚本退出后运行下方的 `phone.py reboot` | 若前一状态是 running，要先确认正常停止，再核实 Android |
| 没有设备、错误 43、黑屏 | 分开检查手机画面和 Windows 枚举。若正在切换等待本次脚本结束。无传输时检查数据线、接口与供电 | USB 消失没有证明重启成功，也不能据此断定主板损坏 |
| Qualcomm `05c6:900e` 或 CrashDump，ADB 和 Fastboot 都不可用 | 不能当作正常 loader 发送命令。之前这台手机在确认已无可用退出通道后，长按电源键＋音量上键约 15–20 秒，出现重启迹象后松开 | 若仍反复 CrashDump、发热异常或不能正常开机，停测并寻求原厂恢复支持 |

```bash
python3 tools/ace5/phone.py --serial "$ACE5_SERIAL" reboot
```

只有在 **giulia loader** 正常响应时才用上面这条。`Graceful kernel stop was not confirmed` 或 `No reboot was sent` 表示工具没有确认正常停机，不能假定手机已经退出。不要为了取图或另一个日志覆盖待取回的最终日志。停在恢复菜单时不要选清除数据。恢复说明另见[实机手册](RUNBOOK.zh-CN.md)和[恢复文档](RECOVERY.zh-CN.md)。

## 2. 构建和附件

| 现象 | 先检查什么 | 下一步 |
| --- | --- | --- |
| fork 后没有新的运行 | 查看自己 fork 的 Actions、当前分支和 push 的 paths | 手动选择相应工作流和 ref。runtime 与 Windows 工具为手动触发 |
| Actions 有 ZIP 但没有内核 | 对照 run 和 job 的结论，再看 `build-manifest.json` | 失败时也会上传诊断。找第一个失败步骤与第一条编译错误，不能用旧 `mach.ace5` 填补 |
| 第一次慢，或重复构建仍慢 | 看 `capacity-*.json`、依赖下载、`ccache-restore.json` 和 `ccache-after.txt` | 编译缓存不缓存整个工作区。查看 cacheable 调用中的 direct + preprocessed hits，区分下载、测试、链接与排队时间 |
| 只有几 GB 空间或 `No space left on device` | 到对应 runner 步骤看 `df -h`，区分总量与空闲，留意端侧和主机是两套磁盘 | 无需将 IPSW 放入云端工作流。减少无关产物，重新在干净环境构建，保留个人备份 |
| `apply.sh: ... already exists` | 生成树 `xnu-src/xnu-8796.121.2` 已存在 | 如有手工改动先做补丁备份，使用新的源码副本。不要在同一目录重复套补丁 |
| 找不到 XNU 私有头或 IOKit 头 | 看首次错误的路径、XNU 基点、`--stage1 → apply → --stage2` 的顺序 | 按键移植早期提交 `9c5372f` 后还有修正 `b3f9ebd`。不要只取第一笔或删除报错的驱动 |
| `ld64` 不见、脚本突然找 prebuilt | 脚本找不到链接器时可能切到预编译分支 | 走本地路线检查 `THEOS`、工具路径和已生成的 host 目录。走云端路线导入完整 programs |
| `cp: cannot stat 'obj/hello'` | 老 runtime 缺少 `programs/hello`，或下载目录套了额外一层 | 使用含 `30a451b` 的 runtime workflow，校验两个 hello。不要把不同程序改名替代 |
| `Permission denied`、`Exec format error` | 对照 `file`、`uname -m`、执行位、当前挂载点 | 手机程序为 ARM64 Mach-O，Linux 主机工具为 ARM64 ELF，Windows 是 PE。恢复执行位不能解决架构不兼容 |
| `tomllib` 或 `hashlib.file_digest` 不存在 | 看实际执行的是哪个 Python | 使用 Python 3.11+。PowerShell 用 `python -X utf8`，避免拿到旧解释器 |
| `^M`、脚本路径结尾带 `\r` | Windows 自动换行转换后把源树带到 Linux | 重新在 Linux 获取保持 LF 的工作副本，不批量修改个人目录或历史镜像 |

关于缓存，设此次有 990 个 direct hit、5 个 preprocessed hit、5 个 miss，编译命中率为 `(990+5)/(990+5+5)=99.5%`。总时长还包括准备工具链、主机回归、补丁、链接、上传等。恢复到一个缓存键，不能说明这一轮实际命中了多少。请以本次运行自己的统计为准，不承诺固定分钟数或可用磁盘容量。

## 3. 提取与组装

| 现象 | 常见原因或下一项检查 |
| --- | --- |
| IPSW 打得开，DMG 解不开 | ZIP 与 APFS 是不同层。先看 BuildManifest、三个成员与 CRC，再检查 `7z i` 是否有 APFS |
| Range 失败、解出 HTML、下载大小错误 | 先确认源站和代理是否支持分段下载。若已有完整兼容 IPSW，按[离线提取步骤](FORK-BUILD.zh-CN.md)处理 |
| `Unsupported Method`、零长度文件、遗留 `:com.apple.*` | 检查 LZBITMAP 的资源和 `unzbm`。不能直接忽略错误。核对 43 个缓存项、Cryptex 和系统文件，检查提取日志 |
| 缺少文件、奇怪文件名、符号链接损坏 | Windows 的路径规则与 POSIX 不同。用区分大小写的 Linux 文件系统重新提取，保留原始 manifest。不要用系统资源管理器复制已展开的树 |
| `Invalid cross-device link`、`output already exists` | 使用新目录且与输入在同一文件系统。不要在基线下面输出，不要用符号链接冒充硬链接副本 |
| `missing input`、缺 metallib、`display_test` 或 `triangle_app` | 核对 runtime 的 `components/`，不能误用 `programs/` 或 UEFI 同名目录。检查 rootfs、stage0、`--metal --app --display-test` 和 jobs 是否成套 |
| 小 root 超过 32 MiB | 先分清小 root 与大系统。检查误带固件和大资源，保留 `--plain fw`。不要放宽限制来掩盖布局问题 |
| `Unexpected UEFI component identity/layout` 或 `Component hash mismatch` | 检查 UEFI 的 `components/components.json`、固定 Mu 提交和解压结果。不要在旧目录里拼不同版本的 payload |
| `Bad FDT header` 或打包器拒绝 DTB | 检查 ADB Shell 的 root 授权、真实机型、FDT 大小和魔数。二进制用 `adb exec-out` 经 Python 按字节写出，避免文本重定向损坏 |
| `Image manifest or SHA-256 mismatch` | 重新比对同一阶段的 img、JSON、DTB 和来源。保留旧文件，在新目录重新组装。禁止只手改 JSON 迎合哈希 |


## 4. 接机、Si 与 XNU

| 现象或关键词 | 先判断 | 处理 |
| --- | --- | --- |
| ADB `unauthorized`、`offline`、空列表 | USB 调试授权、驱动、线材、供电和连接模式 | 在 Android 解锁屏幕检查授权。先让 `adb -s 原序列号 get-state` 稳定返回 `device` |
| `Root required` | ADB Shell 能否获得 root | 用 `adb -s "$ACE5_SERIAL" exec-out su -c id` 核实。Bootloader 解锁和 ADB Shell root 是不同条件 |
| “未确认引导器已解锁” | 旧启动器可能只看了 Android 的属性。曾出现系统属性和当前 bootconfig 状态不一致 | 先核实自己的真实解锁状态。以原厂 Fastboot 的 `product=pineapple` 和 `unlocked=yes` 为硬条件。不要因一个属性就重复解锁或改写属性 |
| `only been validated on the 16 GB RAM Ace 5 variant` | 这是旧 `share.py` 的兼容性限制，检查的是 Android `MemTotal` | 原脚本还绑定机型、固件版本、设备树和包清单。它不能证明其他规格一定能或不能运行。不要冒用别人的 DTB、改报内存或直接跳过检查 |
| “包校验通过”后仍停止 | 文件相符与硬件条件是两组检查 | 分开看 package、设备身份、root、bootloader 和可用空间。公开源码目录和旧的一键包结构不同 |
| `Unexpected or locked bootloader` | 官方 Fastboot 返回值不符或处于 userspace fastbootd | 记录实际产品和模式。不能确认时返回 Android，不要尝试 flash 兜底 |
| `Device ... did not appear` | 分清 Android → 原厂 Fastboot 与 Fastboot → Si 两次切换 | 上一条 boot 成功后先观察。Windows 可能短时保留旧设备。不要连续重发 boot。可以确认唯一 loader 后再决定继续或退出 |
| Si 图标不动，代号变成 `xnuloader` | 此时临时 loader 可能只是在等下一条命令 | 看 `getvar product/platform/build-stage/storage-writes` 的实际结果，分开执行每个 getvar。diagnostic 只能检查和返回 |
| `Diagnostic loader cannot execute XNU` | `enter` 默认 diagnostic | 先回 Android，再使用已组装的 kernel 阶段。改文件名不会改变 loader 权限 |
| 大系统很慢、短传、卡在下载 | 检查平台工具、USB 连接及目标文件大小 | 先等待当前进程结束。重启后大系统必传。失败的上传不能当作可复用的完整 RAM 镜像 |
| `Missing or ambiguous loader result` | 返回内容缺少唯一有效的 `result` | 保留本次保存的 staged 数据，检查当前手机画面。不要把旧日志里的成功标志算到这轮 |
| 苹果标志很久、脚本已显示 GPU ready | 内核、图形后端和用户空间有独立启动时序 | 看有无 SpringBoard、backboardd 和服务启动记录，确认大小镜像、stage0、dyld 与任务列表一致。120 秒是观察窗口，桌面可能更晚才出现 |
| 30 秒诊断没有桌面 | 有些硬件测试根本不加载 iOS 系统 | 看自测或诊断的目标标志和失败阶段。要测桌面改用[有限时长桌面配置](RUNBOOK.zh-CN.md)，不要把无线实验的时限放大 |

## 5. 桌面和外设

**很卡，如何判断 GPU 有没有工作？** 核对 `ace5-gpu: stage 20 complete` 和 `ace5-gpu: persistent startup ready=1`，再看 FD750、实际提交和 fence 是否持续前进，区分图形渲染、合成、缩放、屏幕缓冲更新。`fb_gpu=1` 是请求，CPU 回退计数和读回结果才有助判断。有一次上游长测的送屏阶段约 1.78 ms，只是整帧的一部分。不要把它换算成整机 FPS。首次进入复杂页面的 shader 编译、同步等待和 CPU 占用都可能造成卡顿。

**滑动不跟手或停在同一画面。** 分别观察 S3910 是否产出触点，`backboardd` 是否继续收到输入，以及渲染或 fence 是否仍前进。触点到达但屏幕不更新，应继续看合成和显示，不能直接归为触控驱动损坏。先对照同一套镜像只改核数的结果，再单独测试滤镜或送屏，见[启动参数](BOOT-ARGS.zh-CN.md)。

**设置、飞行模式、Wi-Fi 页面卡住。** 检查 root 是否包含 `com.apple.sleepd`、`com.apple.configd` 和正确的 `LaunchDaemons`。历史上系统服务查找等待导致过重复卡顿。补齐它们并不保证所有页面都流畅，也不能修好无线网卡。

**只有电源键有效。** 按顺序查 `giulia-buttons: ready`、按下/松开、`read error`、`forced release`、`backboardd` 的 HID 投递和系统界面。若按下松开已成对到达，下一步检查系统消费、音频会话和路由。无音量条不代表硬件键没采到，按键事件通过也不意味着扬声器已可用。`--display-power` 另有黑屏风险，别与这组输入验证混淆。

**黑背景、桌面图标重排、自动点击。** 黑背景可能来自 HEIC 图层或 PosterBoard。RAM 会话会重建用户目录和应用注册信息。请核对实际加载的 `etc/rc.jobs`，`gpudisplay`、`uiperf`、`settings` 和历史 Sileo 等任务可能产生自动操作。不能仅凭图标位置推断 Android 桌面数据如何变化。先确认看到的是哪个系统。

**关于本机显示 2 GB 或容量异常。** 对照 Android 的真实物理内存、loader 传给 XNU 的内存布局、iOS 用户空间显示值和 APFS 卷容量。四者不要混用。不能根据 iOS 显示值推断 Android 分区被缩小，也不要据此扩大装载窗口或更改分区。

**电量、温度或充电状态不符。** 默认按键组合没有开电量驱动。可参考[电量计记录](ACE5-BATTERY-PORT.md)。读到容量和百分比仍不能识别全部充电状态。不要自行放宽频率、温控或关机保护。

**Wi-Fi 能不能开？** [无线交接页](WIFI-HANDOFF.zh-CN.md)记录了阶段 5 黑屏、后续根端识别、时钟试验和独立 M 路线。主线无联网验收。设置页面可以显示、Sileo 可以停留、Recovery 中有 Linux 驱动，这三件事都不能替代 XNU 的端点枚举与数据收发。

## 6. 日志怎么读，什么可以发给别人

| `logs/giulia/` 中的文件 | 最合适的用途 |
| --- | --- |
| `*-selftest.log` | 判断本轮内核自检。USB 成功与 XNU 成功分开 |
| `*-run.log` | 有限会话返回时取到的日志 |
| `*-live-*.log` | 有限会话重叠快照，可能覆盖前一轮内容 |
| `*-run-startup-*.log` | 无倒计时的启动观察，不能用来证明桌面已完成操作 |
| `*-stop.log` | 正常停止运行中内核时的最后日志，应优先核对按键和清理结果 |
| `*-poll-failure-staged.log`、`*-startup-unconfirmed-staged.log` | 异常时尽量抢救的片段，可能不完整 |
| `*-screen.png` | 单张画面，只表示取图时的 framebuffer。可能包含个人信息 |

`printf` 的一部分内核记录可能到退出时才完整出现。不要在脚本取回 staged 内核日志之前调用 `fastboot oem log`。同一次启动的相邻快照重叠，不要简单相加统计按键次数和帧数。以下只对电脑上的日志操作，把路径换成自己的文件。保留原件，输出选择新文件名。

```bash
python3 tools/ace5/summarize-ui-log.py --help
# 仅用于相同会话、按顺序的快照，最好带有 rc.jobs.uiperf 的标志
python3 tools/ace5/summarize-ui-log.py --snapshots \
  --merged-output local/recovered.log logs/giulia/同一次启动前缀-live-*.log
# 需要 --frame-timing 产生的 tl: 数据
python3 tools/frames.py local/recovered.log
# 只用于完成了对应 gpudisplay 压力任务的日志
python3 tools/ace5/check-metal-log.py --gpu-display local/gpudisplay-run.log
```

若只有 `rc.jobs.daily` 的短自检，不要用完整压力脚本的缺项来判定 GPU 挂了。要复测历史工作负载，先打开 [daily](../tools/ace5/rc.jobs.daily)、[桌面](../tools/ace5/rc.jobs.desktop)、[图形压力](../tools/ace5/rc.jobs.gpudisplay) 或 [UI 性能](../tools/ace5/rc.jobs.uiperf) 的任务文件确认行为，另建小 root，避免人工操作与脚本同时驱动界面。

### 可复制的反馈模板

```text
机型、内存规格、ColorOS 版本、主机系统、platform-tools 版本
源码提交、分支、构建 run ID 和 attempt
内核 SHA-256、UEFI/loader 版本、使用的任务文件
run 参数（去掉序列号、本机目录和设备专属材料）
最后一个成功阶段、第一条出错信息、手机屏幕现象
这轮相对上一轮只改了什么，是否可以复现
退出方式、是否确认 Android 新启动、是否必须强制重启
脱敏的前后几行日志，明确是快照还是最终日志
```

不要发整包日志、完整 bootconfig、截屏中的个人信息、账号、密钥、网络名及密码、序列号、完整 boot ID、私有目录、设备树、厂商固件、IPSW、系统镜像或分区备份。日志不完整时写“不确定”，不要补写假想的末行。
