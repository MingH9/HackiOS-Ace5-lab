# 一加 Ace 5 实机手册 · 从第一次接线到回到 Android

适用范围是 **OnePlus Ace 5 / PKG110 / giulia / SM8650**，目标用户是准备自己构建并测试 HackiOS 的开发者。2026-12-12 的按键测试用了 ColorOS 17、已解锁的 Bootloader、可用的 ADB Shell root，以及本机的 iOS 16.5 RAM 镜像。没有验证所有 ColorOS 小版本、内存规格、Ace 5 Pro 或海外机型。先看[真机证据](STATUS.zh-CN.md)，遇到异常直接查[排错表](TROUBLESHOOTING.zh-CN.md)。

**先决定做到哪一步。** 只想读源码或验证构建，完成[从 fork 到本地镜像](FORK-BUILD.zh-CN.md)的云端部分就够了，无需接手机。只想确认 USB 和 Si 能否工作，做到第 3 节的 diagnostic 往返即可。想看桌面，才需要两份私有 APFS。开发无线驱动请另读 [Wi-Fi 交接](WIFI-HANDOFF.zh-CN.md)，不要把诊断参数塞进桌面命令。

## 1. 先把退出路径留好

本手册使用原厂引导器的临时 `fastboot boot`。它不要求刷入某个 Android 底包，也不执行解锁、刷写系统分区、清空用户数据或切换槽位。**仍有存储写入和死机风险**。loader 可以写 `logdump`，iOS 的改动通常只在本轮 RAM 内有效。实验内核可能卡在总线访问、黑屏、断开 USB 或进入 CrashDump。没有办法承诺一定自动恢复。

- 先独立备份照片、聊天记录和重要文件，检查备份能打开。保留与当前系统匹配的原厂恢复材料。`backup.py` 的 22 个分区只覆盖启动链。
- 本文以已经解锁的设备为前提。如果 Fastboot 不承认已解锁，就停在这里。不要把解锁、重锁、刷入其他机型镜像当作教程的一步。
- 确保电量充足、机身温度正常，确认实体电源键和音量上键在 Android 下有效。不要依赖 iOS 的电量图标或充电管理。首次实验人在场，使用能传数据的稳定 USB 端口。
- 只接一台手机。关闭可能自动发命令的手机助手、旧脚本和其他 fastboot 窗口。所有命令都在同一份源码根目录执行。所有文件都用新的私有目录，避免覆盖上一次测试。
- 本页命令使用 **Bash**，Windows 原生 PowerShell 例子在第 7 节。只在能够直接访问该手机 USB 的主机执行设备命令。Linux 构建机和 Windows 操作机可以分开。

| 现在看到的状态 | 对应的身份 | 下一步 |
| --- | --- | --- |
| ColorOS，USB 调试已授权 | `adb devices` 中的原序列号，状态 `device` | 记录基线、备份、读取本机文件 |
| 原厂 Bootloader | `fastboot devices` 中的原序列号，产品 `pineapple` | `enter` 核对 `unlocked=yes` 后临时引导 |
| Si / Silicium，电脑显示 `xnuloader` | UEFI 已运行 XNU loader，仍是同一台手机 | 查看 `platform` 与 `build-stage`，不要再跑一次 `enter` |
| 苹果标志或桌面 | XNU 在运行，`--bootcpu 1` 可保留 loader 观察通道 | 等待本次命令结束。桌面和 USB 分开判断 |
| `result: returned` 或 `selftest-ok` | 已回到 loader | 正常退出还要执行 `phone.py reboot` |
| 再次出现同一台 PKG110 | ADB 已恢复 | 核对 `sys.boot_completed=1`、新的 boot ID 以及手机画面 |

Si 界面和 `xnuloader` 可以同时存在。原厂 Bootloader 把临时镜像放进内存执行，后续 USB 请求由 loader 应答，原厂 Fastboot 并没有被这一步永久替换。

## 2. Android 基线、启动链备份和本机材料

准备 Python 3.11 或更新版、Android platform-tools，确保命令行能找到 `adb`、`fastboot`，且 fastboot 帮助中有 `stage`、`get_staged`。`--serial` 永远填原 ADB 序列号。脚本在连接临时 loader 时会自行切换目标。

```bash
adb version
fastboot --version
adb devices -l
fastboot devices
```

看到唯一一台已授权的本地 USB 设备后设置变量。以下检查代码中任一项失败就停下，不要继续执行下一段。不要把真实序列号和完整系统指纹贴到公开 issue。

```bash
export ACE5_SERIAL='替换为自己的ADB序列号'
a5adb() { adb -s "$ACE5_SERIAL" "$@"; }
phone() { python3 tools/ace5/phone.py --serial "$ACE5_SERIAL" "$@"; }
prop() { a5adb shell getprop "$1" | tr -d '\r'; }
test "$(prop ro.product.model)" = PKG110 && test "$(prop sys.boot_completed)" = 1
prop ro.build.display.id
prop ro.boot.slot_suffix
prop ro.boot.flash.locked
prop ro.boot.vbmeta.device_state
a5adb exec-out su -c id
before=$(a5adb shell cat /proc/sys/kernel/random/boot_id | tr -d '\r')
test -n "$before"
```

请确认第一个 `test` 成功、`id` 包含 `uid=0`、`before` 非空。SukiSU 等管理器中需要授权的是 ADB Shell。Android 的锁状态属性曾与开机配置不一致，root 权限也不能证明 Bootloader 已解锁。是否允许临时引导由原厂 Fastboot 实际核对。两个属性不一致时先人工复核，不要伪造返回值。

```bash
python3 tools/ace5/backup.py --serial "$ACE5_SERIAL" --output local/backups/initial
python3 - <<'PY'
from pathlib import Path
import json, hashlib
d = Path("local/backups/initial")
m = json.loads((d / "manifest.json").read_text())
parts = m["partitions"]
assert m["model"] == "PKG110" and len(parts) == 22
for name, item in parts.items():
    f = d / (name + ".img")
    assert f.stat().st_size == item["bytes"], name
    assert hashlib.file_digest(f.open("rb"), "sha256").hexdigest() == item["sha256"], name
print("22 local images match the completed manifest")
PY
```

保留 `manifest.json` 与镜像的独立副本。只有 `manifest.partial.json` 或任何 `.part` 说明备份尚未完成。已存在备份时先核对版本，另选新目录。此时回到[构建教程的本机材料和镜像步骤](FORK-BUILD.zh-CN.md)，读取 DTB、GPU 固件并组装。换系统后重做基线和本机材料核对。

## 3. 先试一次能否回到 Android

可选但推荐。这里只用 diagnostic 镜像，不上传内核或两份 APFS。需要 `out/giulia/hackios-giulia-diagnostic.img` 及配套 JSON。**从本节开始会重启手机**。逐行运行，前一条不满足预期就停。

```bash
phone enter --stage diagnostic
fastboot devices
fastboot -s xnuloader getvar product
fastboot -s xnuloader getvar platform
fastboot -s xnuloader getvar build-stage
fastboot -s xnuloader getvar storage-writes
```

依次应为 `xnuloader`、`giulia`、`diagnostic`、`disabled`。`disabled` 指普通存储写入被禁用，仍有 `logdump` 例外。此模式不能执行内核。完成以下退出后，按第 6 节验证新的 Android 会话，再更新 `before`。

```bash
phone reboot
```

## 4. 加载内核和系统

以下路径采用[云端构建及打包示例](FORK-BUILD.zh-CN.md)。Linux 本地编译时改 `KERNEL` 指向自己的 `mach.ace5-public`。使用壁纸版就把 `SYSTEM` 改成已校验的 `local/system-wallpaper.apfs`。**严禁把两个 APFS 对调**。先检查文件，避免到了 Si 才发现目录不对。

```bash
KERNEL=local/cloud/arm64/artifacts/mach.ace5
SYSTEM=local/system-metal.apfs
SMALL=local/root-daily.apfs
export KERNEL SYSTEM SMALL
python3 - <<'PY'
import os, hashlib
from pathlib import Path
for name in ("KERNEL", "SYSTEM", "SMALL"):
    f = Path(os.environ[name])
    size = f.stat().st_size
    with f.open("rb") as inp:
        head = inp.read(40)
        assert head[:8] == bytes.fromhex("cffaedfe0c000001") if name == "KERNEL" else head[32:36] == b"NXSB", name
        inp.seek(0)
        print(name, size, hashlib.file_digest(inp, "sha256").hexdigest())
    if name == "SMALL":
        assert 0 < size <= 32 * 1024 * 1024
    if name == "SYSTEM":
        assert 0 < size < 0xffffffff
PY
```

这里只做格式和大小初筛。对照构建清单及自己的 APFS 校验记录。先确认 `out/giulia-kernel/hackios-giulia-kernel.img` 和配套 JSON 已生成。Android 已完全启动、`before` 已重新记录后，再执行下列步骤。

```bash
phone enter --stage kernel
```

看见 `Giulia loader ready` 后再做自检。若电脑已经只有 `xnuloader`，先确认其来源、`platform=giulia`、`build-stage=kernel`、`storage-writes=disabled`，确认没有运行中的内核和待取回的日志。不要重复发送临时镜像。

```bash
phone selftest --kernel "$KERNEL"
```

期望 `result: selftest-ok`，保存的日志里没有 panic。自检没有加载桌面，没测触摸、GPU 或 Wi-Fi。只测内核时现在可去第 6 节返回。要看桌面才上传大系统。

```bash
phone ramdisk --image "$SYSTEM"
```

等 fastboot 传完并正常退出。历史镜像约 2.5 GB，曾用时约 80 秒，USB、线材和镜像大小会改变耗时。此处脚本的 stage 超时是 600 秒。传输中断后本次内容不可信，先检查手机状态。物理重启会清空 RAM。仅在同一个健康的 kernel loader 会话中，前一轮正常返回且没有复位要求、系统镜像没变时，才考虑复用大系统。

## 5. 选择一种桌面配置

### 首轮建议 · 有限时长，便于收集日志

以下是便于排查的组合。保留七核和 GPU，先关闭物理按键，减少第一次观察时的变量。600 秒从内核运行阶段起计，包含加载桌面的时间。实际启动时间受环境影响。

```bash
phone run --seconds 600 --bootcpu 1 --cpus 7 \
  --kernel "$KERNEL" --root-image "$SMALL" --touch \
  --gpu-probe 20 --gpu-direct --gpu-keep --metal --gpu-display \
  --fb-filter bilinear --fb-hz 60 --live-log --live-interval 10
```

有限会话中不要再开一个进程争抢 USB。到时等待 `returned`、日志及截图。想做单核对照只改 `--cpus 1`。要验证按键再单独添加 `--buttons`。每次都要确认上一次已返回。计时结束停在 loader，仍需第 6 节。

### 12 月 12 日按键实测 · 无自动倒计时

这是当天实际使用的 **run 参数**，仅把私人文件路径换成上文变量。当时用的是自备带 Sileo 的两份 APFS。公开教程生成基础桌面，采用相同参数不会凭空出现 Sileo。下面与上一组二选一。首次测试建议先确认一次正常返回。

```bash
phone run --seconds 0 --bootcpu 1 --cpus 7 --touch --buttons \
  --gpu-probe 20 --gpu-direct --gpu-keep --metal --gpu-display \
  --fb-filter bilinear --fb-hz 60 --kernel "$KERNEL" --root-image "$SMALL"
```

未开 `--display-power`、`--battery`、`--cpu-khz`、`--gpu-cached`、Wi-Fi 或任何电源诊断。`--seconds 0` 不能配 `--live-log`。工具仍会在启动时主动取快照，最多观察约 120 秒。看到 `GPU startup confirmed` 只表示 GPU 完成阶段 20、后端就绪且 loader 仍报 `running`。命令结束后手机会继续跑，桌面可能尚在加载。即使观察超时也可能还在运行，**不要重新跑一次 run**。

桌面出现后先滑动、打开设置，随后分别短按音量加、音量减、两次电源键，每次松开后等待约两秒。记录肉眼看到的动作。实测只有电源键有明确响应。按键的内核采样、HID 投递、界面提示、实际音量是四项不同的结果。详见[参数手册](BOOT-ARGS.zh-CN.md)。

## 6. 退出并核实手机确实已恢复

确认上一个脚本已经结束，`fastboot devices` 中只有预期的 `xnuloader`。如果已经回到 Android，直接验证即可。若仍在原厂 Fastboot，按[排错表](TROUBLESHOOTING.zh-CN.md)区分，别对其他设备发送命令。

```bash
phone reboot
```

无倒计时模式中，工具会先检测 `running`，请求停止，收集 `*-stop.log` 并核对结果后再重启。若出现 `No reboot was sent`，不要宣称已返回。看手机并走[恢复步骤](RECOVERY.zh-CN.md)。只有 USB 无响应且无法正常退出时，才考虑之前用过的电源键和音量上键强制重启。

回到手机可见的 Android 界面后，使用仍保留 `before` 和函数的同一个终端执行下列检查。ADB 离线、未授权或刚连上时稍候再查。不要公开 boot ID。

```bash
verify_android() {
  local now
  test "$(a5adb get-state)" = device || return 1
  test "$(prop ro.product.model)" = PKG110 || return 1
  test "$(prop sys.boot_completed)" = 1 || return 1
  now=$(a5adb shell cat /proc/sys/kernel/random/boot_id | tr -d '\r')
  [[ "$now" =~ ^[0-9a-fA-F-]{36}$ && "$before" =~ ^[0-9a-fA-F-]{36}$ && "$now" != "$before" ]] || return 1
  printf '%s\n' 'PKG110 returned to a new Android boot'
}
verify_android
```

只有实际回到 Android、确认不再传数据时才拔线。开始新一轮前重读 `before`。如果终端已关闭而丢失旧值，只能记录当前系统状态，不能补造“已核对新旧 boot ID”的结论。

## 7. Windows 原生 PowerShell 对照

用 PowerShell 7、Python 3.11+ 和原生 platform-tools。从 Linux 端只需移交最终 APFS、匹配的内核、打包组件和校验记录。源码应为同一提交。如果已在 Linux 组装，则复制配套的 `.img`、`.json` 到相同相对路径。原始 DTB 与备份均应保持私有。不要把 Linux 的符号链接树直接解压到 Windows 再重新打 APFS。

定义函数后可逐项调用，**不要整页粘贴执行**。函数遇到非零退出码会报错。实际输入序列号，不要用 `xnuloader` 替换。

```powershell
$env:ACE5_SERIAL = Read-Host 'ADB serial'
function Invoke-Ace5Phone {
    & python -X utf8 tools/ace5/phone.py --serial $env:ACE5_SERIAL @args
    if ($LASTEXITCODE -ne 0) { throw '请先检查手机状态和日志' }
}
$kernel = 'local/cloud/arm64/artifacts/mach.ace5'
$systemImage = 'local/system-metal.apfs'
$rootImage = 'local/root-daily.apfs'
$before = (adb -s $env:ACE5_SERIAL shell cat /proc/sys/kernel/random/boot_id).Trim()
Get-FileHash -Algorithm SHA256 -LiteralPath $kernel,$systemImage,$rootImage
Invoke-Ace5Phone run --help
```

先按第 2 节完成独立备份与身份检查。PowerShell 用 `$env:ACE5_SERIAL`。不要在 Windows PowerShell 5.1 里用文本管道导出 DTB 或固件。二进制文件用[构建教程的 Python 示例](FORK-BUILD.zh-CN.md)直接写字节。

| 当前动作 | 对应的 PowerShell 命令，每次只执行一行 |
| --- | --- |
| 独立验证临时引导 | `Invoke-Ace5Phone enter --stage diagnostic` |
| 从 Android 进入正式 loader | `Invoke-Ace5Phone enter --stage kernel` |
| 验证内核 | `Invoke-Ace5Phone selftest --kernel $kernel` |
| 上传大系统 | `Invoke-Ace5Phone ramdisk --image $systemImage` |
| 退出临时会话 | `Invoke-Ace5Phone reboot` |

在正式 loader 自检和上传成功后，先准备有限时长参数。数组避免 PowerShell 把 Bash 续行符当成参数。

```powershell
$graphics = @('--bootcpu','1','--cpus','7','--touch',
    '--gpu-probe','20','--gpu-direct','--gpu-keep','--metal','--gpu-display',
    '--fb-filter','bilinear','--fb-hz','60','--kernel',$kernel,'--root-image',$rootImage)
Invoke-Ace5Phone run --seconds 600 --live-log --live-interval 10 @graphics
```

若要改为按键实测那一组，另一次准备完成后用 `Invoke-Ace5Phone run --seconds 0 --buttons @graphics` 代替最后一行。等脚本结束，再单独执行 `Invoke-Ace5Phone reboot`。在同一个 PowerShell 窗口核对返回结果。

```powershell
$model = (adb -s $env:ACE5_SERIAL shell getprop ro.product.model).Trim()
$booted = (adb -s $env:ACE5_SERIAL shell getprop sys.boot_completed).Trim()
$after = (adb -s $env:ACE5_SERIAL shell cat /proc/sys/kernel/random/boot_id).Trim()
if ($model -ne 'PKG110' -or $booted -ne '1' -or
    $before -notmatch '^[0-9a-fA-F-]{36}$' -or $after -notmatch '^[0-9a-fA-F-]{36}$' -or
    $after -eq $before) { throw '尚未确认新的 Android 会话' }
'同一台 PKG110 已回到新的 Android 会话'
```
