# 从自己的 fork 构建一套可调试的 Ace 5 RAM 系统

这份教程使用 `main` 中的公开工具。先把工作分成可以独立验收的几件事。只改驱动时通常只重编 XNU。想从一份空目录做出可用的系统，则还要准备引导组件、运行组件和手机自己的材料。**公开仓库没有可直接刷的 ROM**。请先通读[实机手册](RUNBOOK.zh-CN.md)和[退出方法](RECOVERY.zh-CN.md)。

## 1. 最少需要做什么

| 想完成的任务 | 需要准备 | 验收点 |
| --- | --- | --- |
| 读源码或检查 Python 改动 | Git、Python 3.11+ | 运行源码检查和对应单测，无需 USB |
| 构建 XNU 或测试 C 代码 | ARM64 工作流 | 主机回归通过，`kernel_built=true`，有 `mach.ace5` |
| 只看 Si 和 USB 是否正常 | UEFI 工作流、本机 DTB、平台工具 | diagnostic 往返，确认新 Android 会话 |
| 运行内核自检 | 上项改 kernel 模式，加 `mach.ace5` | `selftest-ok`，没有加载 iOS 桌面 |
| 进入带 GPU 的基础桌面 | 再加 runtime、iOS 16.5、四份 GPU 固件、两份 APFS | 核对图形、触摸、系统和返回结果 |
| 复现按键输入 | 包含 `b3f9ebd` 的内核、支持 `send_button` 的运行组件、`--buttons` | 同时核对内核、HID 和可见效果 |
| 研究无线 | 单独的诊断环境、版本绑定和恢复手段 | 先读 [Wi-Fi 记录](WIFI-HANDOFF.zh-CN.md)，不需要完整桌面 |

### 编译和打包分别在哪做

推荐把 XNU、UEFI 与运行组件交给自己的 GitHub Actions。大镜像的提取、挑选文件、压缩和校验留在私有机器。本文的镜像命令面向支持 Linux 权限、区分大小写、符号链接及硬链接的同一文件系统。Windows 可以用 WSL 的 Linux 家目录做这一步，原生 Windows 负责 USB。不要把解开的系统树放在共享的 NTFS 文件夹里再靠复制恢复权限。iOS 的原始 POSIX 文件名及链接有一部分在 Windows 上无法直接表示。

若要连所有校验程序也从源码编译，请在自己的 Linux 构建环境使用[完整本地构建](BUILD.zh-CN.md)和[从源码构建 Mu](UEFI.zh-CN.md)。这里单独标出会调用主机编译器的位置。Linux ARM64 上的编译示例与 Windows 的 USB 主机互不依赖。不要把个人固件、DTB、分区镜像、APFS、密钥或原始日志交给公共 runner。

## 2. 固定源码，再创建构建

在 GitHub 上 fork [cheng343/HackiOS-Ace5-lab](https://github.com/cheng343/HackiOS-Ace5-lab)。下例默认你的 fork 仍叫 HackiOS-Ace5-lab。若只 fork 默认分支，可单独把原仓库加为 `upstream` 读取 Wi-Fi 分支。以下操作从一份新的源码目录开始。用 Bash，路径尽量短且无空格。手工替换 `OWNER`。可以只用网页启动工作流，无须给代码写入任何令牌。

```bash
OWNER='替换成你的GitHub用户名'
REPO="$OWNER/HackiOS-Ace5-lab"
git -c core.autocrlf=false clone "https://github.com/$REPO.git"
cd HackiOS-Ace5-lab
git remote add upstream https://github.com/cheng343/HackiOS-Ace5-lab.git
git status -sb
git log -1 --format='%H %s'
git merge-base --is-ancestor b3f9ebd HEAD
python3 -B scripts/check-public-source.py
python3 -B tools/ace5/test-phone.py
python3 -B tools/ace5/test-share.py
python3 -B tools/ace5/test-direct.py
```

`b3f9ebd` 是按键实测代码点。这里的 `merge-base` 要求有完整历史。若提示找不到提交，先检查是否拿错上游、浅克隆或旧分支。不要在自己的 fork 里误把 `upstream` 设成推送目标。第一次只复现现状可以直接用远端 main。自己开发时先建分支，明确选择要提交的源码，检查暂存差异后再推到自己的 fork。

```bash
git switch -c lab/ace5-first
# 修改完需要的源码后执行，只暂存你确认过的文件
git add -- docs/STATUS.zh-CN.md
git diff --cached --check
git diff --cached
# 有实际修改才提交
git commit -m "docs: record my Ace 5 test environment"
git push -u origin lab/ace5-first
```

打开**自己仓库**的 Actions，按需启用工作流。在 Run workflow 中选择同一个分支，等每个任务的运行页显示成功。运行期间不要移动分支，核对每个运行页的完整 head SHA。源文件来自 [ARM64](../.github/workflows/ace5-build.yml)、[UEFI](../.github/workflows/ace5-uefi.yml)、[runtime](../.github/workflows/ace5-userspace.yml)、[Windows 工具](../.github/workflows/ace5-windows-host.yml)。

| 工作流 | 触发与环境 | 附件中的关键文件 |
| --- | --- | --- |
| Ace 5 ARM64 build | 推到 main 或手动，`ubuntu-24.04-arm` | `build-manifest.json`、`artifacts/mach.ace5`、两组 loader、测试和缓存统计 |
| Ace 5 UEFI components | 手动，或 main 命中列出的 UEFI 路径 | `components/components.json`、FD、BootShim、两组 loader、打包脚本，缺本机 DTB |
| Ace 5 runtime components | 手动，`ubuntu-24.04-arm` | 顶层 `components.json`、`programs/`、`components/`、`host-tools/` |
| Ace 5 Windows extraction tool | 手动，`windows-latest` | `unzbm.exe`、`source-commit.txt`、相关源码与许可，仅原生 Windows 提取时需要 |

**一个容易遗漏的触发条件**。目前 UEFI 的路径过滤不包含全部 `xnuloader/**`。修改 loader、内存布局或交接协议后应主动运行 UEFI 工作流。`assemble-boot.py` 读取的是 UEFI 附件里的 loader，不会自动选中 ARM64 附件里的另一份。修改 `userland`、Mesa 或图形运行库也要手动构建 runtime。

命令行用户可用已登录的 GitHub CLI。运行下列命令前，确保 `REPO` 是你有权限操作的 fork。已经因推送 main 开始 ARM64 构建时跳过第一条 dispatch。实际运行可能需要排队，按 head SHA 选择，不能直接取列表第一条。

```bash
REF=$(git branch --show-current)
SHA=$(git rev-parse HEAD)
gh workflow run ace5-build.yml --repo "$REPO" --ref "$REF"
gh workflow run ace5-uefi.yml --repo "$REPO" --ref "$REF"
gh workflow run ace5-userspace.yml --repo "$REPO" --ref "$REF"
gh run list --repo "$REPO" --branch "$REF" --commit "$SHA" \
  --json databaseId,workflowName,headSha,status,conclusion,url
```

原生 Windows 的可选任务是 `gh workflow run ace5-windows-host.yml --repo "$REPO" --ref "$REF"`。同一提交也可能有多次运行和重试。工作流把附件保留期设为 7 天，旧运行链接用来追溯来源，附件过期后自行重建。

## 3. 下载、校验、放到固定目录

下例每个运行只选一个附件。`run ID` 和 `attempt` 是两个值。输入真实数字。要求工作流结束、任务成功且与本地 HEAD 完全一致。下载到新目录，避免把上次成功的文件混进这次失败的附件。不要把多层 ZIP 的外层目录名误当成 `components`。

```bash
get_a5_artifact() {
  local kind=$1 id=$2 target=$3 attempt artifact
  [[ "$id" =~ ^[0-9]+$ && ! -e "$target" ]] || return 1
  gh run watch "$id" --repo "$REPO" --exit-status || return 1
  test "$(gh run view "$id" --repo "$REPO" --json headSha --jq .headSha)" = "$(git rev-parse HEAD)" || return 1
  attempt=$(gh run view "$id" --repo "$REPO" --json attempt --jq .attempt) || return 1
  artifact="ace5-$kind-$id-$attempt"
  gh run download "$id" --repo "$REPO" --name "$artifact" --dir "$target"
}
mkdir -p local/cloud
read -r -p 'ARM64 run ID: ' ARM_ID
read -r -p 'UEFI run ID: ' UEFI_ID
read -r -p 'runtime run ID: ' RT_ID
get_a5_artifact arm64 "$ARM_ID" local/cloud/arm64
get_a5_artifact uefi "$UEFI_ID" local/cloud/uefi
get_a5_artifact runtime "$RT_ID" local/cloud/runtime
```

同样可以在成功的运行页手动下载，分别解压到上述目录。Windows 工具的附件名为 `ace5-windows-host-运行编号`，没有尝试编号后缀。保留可信运行页的仓库、SHA、run ID、attempt 和可用的附件摘要。下面检查**已解压文件**，不能证明下载来源。只运行自己信任并已核对的构建，尤其是 UEFI 包里的 `mkbootimg.py`。示例依赖 Python 3.11+，不要使用 `python -O` 关闭断言。


```bash
python3 - <<'PY'
from pathlib import Path
import hashlib, json, subprocess
base = Path("local/cloud")
sha = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
def read_manifest(p):
    m = json.loads(p.read_text(encoding="utf-8"))
    assert m["source_commit"] == sha, p
    return m
def verify(root, files):
    root = root.resolve()
    assert files
    for name, entry in files.items():
        f = (root / name).resolve()
        assert f.is_relative_to(root) and f.is_file(), name
        assert f.stat().st_size == entry["bytes"] > 0, name
        with f.open("rb") as src:
            assert hashlib.file_digest(src, "sha256").hexdigest() == entry["sha256"], name
    print(root.name, len(files), "files OK")
a = read_manifest(base / "arm64/build-manifest.json")
u = read_manifest(base / "uefi/components/components.json")
r = read_manifest(base / "runtime/components.json")
files = {e["path"]: e for e in a["files"]}
need = {stage + "/" + leaf for stage in ("giulia", "giulia-kernel")
        for leaf in ("loader.efi", "usb-payload.bin", "loader-build.json")}
assert a["kernel_built"] and len(a["files"]) == 7 and set(files) == need | {"mach.ace5"}
assert u["device"] == "PKG110 / giulia" and not u["device_dtb_included"]
assert need | {"BootShim.bin", "SILICIUM_UEFI.fd", "mkbootimg.py", "giulia.toml", "ramdisk"} <= set(u["files"])
assert not any(r[k] for k in ("bootable_image", "ios_system_included", "device_firmware_included"))
assert {"programs/hello", "programs/hello_dyn", "programs/init", "programs/stage0",
        "components/triangle_app", "components/display_test", "host-tools/unzbm"} <= set(r["files"])
verify(base / "arm64/artifacts", files)
verify(base / "uefi/components", u["files"])
verify(base / "runtime", r["files"])
print("Verified source", sha)
PY
```

此处每份附件以自己的清单为准。不同构建的时间戳、路径和产物可能不同。不要硬套别人记录中的内核 SHA-256。若只编译内核，单独核对 ARM64 清单即可。要复用其他版本的 UEFI，需另外审查两次提交间的 loader、内存布局、参数、工具及设备树兼容性，并记录实际版本组合。

## 4. 从自己的手机读取 DTB 和 GPU 文件

回到[实机手册第 2 节](RUNBOOK.zh-CN.md)，先完成设备确认与备份。只想走 diagnostic 的读 DTB 即可。以下两个 Python 示例可保存为仓库外的临时文件，从源码根目录用 `python -X utf8 文件名.py` 执行，适合 Windows。Bash 设置 `export ACE5_SERIAL=...`，PowerShell 设置 `$env:ACE5_SERIAL`。所有输出均为本地私有文件。读取失败要先解决 Shell root 或机型问题。

```python
import os, subprocess, struct
from pathlib import Path
adb = ["adb", "-s", os.environ["ACE5_SERIAL"]]
def read(*args):
    return subprocess.check_output(adb + list(args), timeout=60)
assert read("shell", "getprop", "ro.product.model").strip() == b"PKG110"
assert read("shell", "getprop", "sys.boot_completed").strip() == b"1"
assert b"uid=0(" in read("exec-out", "su", "-c", "id")
dt = read("exec-out", "su", "-c", "cat /sys/firmware/fdt")
assert len(dt) >= 40 and struct.unpack_from(">II", dt) == (0xd00dfeed, len(dt))
assert b"giulia" in dt and b"qcom,pineapple\0" in dt
out = Path("local/device/device.dtb")
out.parent.mkdir(parents=True, exist_ok=True)
with out.open("xb") as f:
    f.write(dt)
print("FDT bytes", len(dt))
```

```bash
python3 tools/ace5/inspect-dtb.py local/device/device.dtb
```

图形会话还需要下面的四个文件。文件名和解析器可在 [inspect-adreno750-fw.py](../tools/ace5/inspect-adreno750-fw.py) 找到。同名文件可能出现在多个挂载目录。示例仅接受有来源、能读回并与手机端 SHA-256 一致的副本。同名内容不同时先确定当前系统实际使用的版本，不要随便挑一个。

```python
from pathlib import Path
import hashlib, os, re, subprocess
adb = ["adb", "-s", os.environ["ACE5_SERIAL"]]
def root(command):
    return subprocess.check_output(adb + ["exec-out", "su", "-c", command], timeout=90)
assert subprocess.check_output(adb + ["shell", "getprop", "ro.product.model"]).strip() == b"PKG110"
assert b"uid=0(" in root("id")
names = ("gen70900_aqe.fw", "gen70900_sqe.fw", "gen70900_zap.mbn", "gmu_gen70900.bin")
search = "for d in /vendor/firmware /vendor/firmware_mnt /odm/firmware; do " \
         "if [ -d \"$d\" ]; then find \"$d\" \\( " + " -o ".join("-name " + n for n in names) + " \\); fi; done"
paths = root(search).decode().splitlines()
selected = {}
for name in names:
    hits = [p for p in paths if re.fullmatch(r"/[A-Za-z0-9_./-]+", p) and p.endswith("/"+name)]
    assert hits, name
    hashes = {root("sha256sum " + p).split()[0].decode() for p in hits}
    assert len(hashes) == 1, (name, "multiple versions")
    data = root("cat " + hits[0])
    assert 0 < len(data) <= 1024**2 and hashlib.sha256(data).hexdigest() in hashes, name
    selected[name] = data
dest = Path("fw-gpu")
dest.mkdir(exist_ok=False)
for name, data in selected.items():
    with (dest / name).open("xb") as f:
        f.write(data)
    print(name, len(data), hashlib.sha256(data).hexdigest())
```

```bash
python3 tools/ace5/inspect-adreno750-fw.py fw-gpu
```

参考样本按上面顺序为 33176、85364、12088、78588 字节。不同固件可能有变化，长度本身不能证明兼容。`fw-gpu/` 只能放需要的文件，不放报告、备份和其他固件。`userland/build.sh` 会把这个目录中的文件复制进小 root。

## 5. 组装临时 boot 镜像

这是本机离线打包，读取 UEFI 组件和本机 DTB，不调用编译器，不连手机。可以只生成所需阶段。固定文件名很重要，`phone.py enter` 按阶段在下面两个位置查找。旧的 `.img`、`.json` 或 `.gz-dtb` 存在时工具会拒绝覆盖，保留整组旧文件并换用新的工作目录。

```bash
python3 tools/ace5/assemble-boot.py --components local/cloud/uefi/components \
  --dtb local/device/device.dtb --stage diagnostic \
  --output out/giulia/hackios-giulia-diagnostic.img
python3 tools/ace5/assemble-boot.py --components local/cloud/uefi/components \
  --dtb local/device/device.dtb --stage kernel \
  --output out/giulia-kernel/hackios-giulia-kernel.img
```

核对配套 JSON 中的 `device`、`stage`、`source_commit`、`dtb_sha256`、`allowed_partition_write`、`kernel_execution` 和镜像 `sha256`。应为本机 giulia，写入白名单只有 `logdump`，仅 kernel 允许执行 XNU。封装是 Android boot header v4，BootShim、FD、payload 和 DTB 由脚本按固定布局处理。不要把 `mach.ace5`、`loader.efi`、`usb-payload.bin`、`.gz-dtb` 或某一份 APFS 自己当成可引导的 boot.img。

到这里可以只试 [diagnostic 往返与 kernel 自检](RUNBOOK.zh-CN.md)。只做这两项不需要下载完整的 IPSW。继续看桌面才做下面几节。


## 6. 提取 iOS 16.5 / 20F66

使用自己有权使用的 iPhone X `iPhone10,3,iPhone10,6_16.5_20F66_Restore.ipsw`。版本和机型必须一起核对，不能只看文件名或拿新版本系统配旧 dyld cache。整个过程不需要把 IPSW 发给 GitHub。请在新的 Linux 目录准备足够空间。建议为项目、IPSW、临时 DMG、展开树及两份输出留数十 GB，重建多轮还要更多。用 `df -h .` 量实际空间。

| IPSW 中的成员 | 放在源码目录的名称 | 此版本的展开字节数 | 用途 |
| --- | --- | ---: | --- |
| `096-04088-077.dmg` | `ios165/rootfs.dmg` | 4728546953 | 系统文件、权限、原始目录清单 |
| `096-04666-078.dmg` | `ios165/cryptex-os.dmg` | 2726297600 | OS Cryptex、arm64 dyld 共享缓存 |
| `096-03536-083.dmg` | `ios165/cryptex-app.dmg` | 10485760 | App Cryptex |

### 已有 IPSW

IPSW 外层是 ZIP。下面用标准库核对清单，只流式提取指定成员，不会在磁盘把整个 IPSW 解两份，也不会覆盖已有文件。完整读到末尾会检查 ZIP CRC。CRC 和版本检查不能代替来源验证。中断时保留 `.part`，先排查空间或原文件再在新目录重做。

```bash
export IPSW='/data/iPhone10,3,iPhone10,6_16.5_20F66_Restore.ipsw'
python3 - <<'PY'
from pathlib import Path
import hashlib, os, plistlib, zipfile
items = [
    ("096-04088-077.dmg", "rootfs.dmg", 4728546953),
    ("096-04666-078.dmg", "cryptex-os.dmg", 2726297600),
    ("096-03536-083.dmg", "cryptex-app.dmg", 10485760),
]
with zipfile.ZipFile(os.environ["IPSW"]) as z:
    m = plistlib.loads(z.read("BuildManifest.plist"))
    assert m["ProductVersion"] == "16.5" and m["ProductBuildVersion"] == "20F66"
    assert set(m["SupportedProductTypes"]) == {"iPhone10,3", "iPhone10,6"}
    for member, filename, size in items:
        assert z.namelist().count(member) == 1 and z.getinfo(member).file_size == size
        dst = Path("ios165") / filename
        if dst.exists():
            raise FileExistsError(dst)
        tmp = dst.with_suffix(".dmg.part")
        digest = hashlib.sha256()
        with z.open(member) as src, tmp.open("xb") as out:
            while block := src.read(8 * 1024**2):
                digest.update(block)
                out.write(block)
        assert tmp.stat().st_size == size
        tmp.rename(dst)
        print(dst.name, size, digest.hexdigest())
PY
```

### 只有源码

[fetch-from-ipsw.py](../ios165/fetch-from-ipsw.py) 固定了 Apple CDN 的文件和归档大小。[fetch.sh](../ios165/fetch.sh) 仅在对应的 DMG 缺失时尝试按 HTTP Range 下载。源站或代理不支持分段读取时，先取得匹配的完整文件，再用上一节的方案。不要把 HTML 报错页改名成 DMG。

### 两条路径在这里汇合

要求命令名为 `7z` 的新版 7-Zip，仓库要求 23 或更高且能读取 APFS。旧 p7zip 可能只会打开 ZIP。准备 Python 3.11+、Bash、GNU 工具、`cc`。脚本会重建自己的展开树并原地裁剪字体。只用新工作副本，不能把别的系统树通过符号链接接过来。`KEEP=1` 让脚本保留下载的 DMG。

```bash
command -v 7z
7z i | head -n 12
command -v cc
uname -m
```

Linux **ARM64** 主机可安装已校验的 runtime 附件中的小工具。以下命令只用于这种架构。脚本即便找到现成的 `unzbm` 仍检查 `cc` 命令是否存在。x86-64 Linux 不要复制 ARM64 程序，允许主机编译时可让 `fetch.sh` 自行用 `cc` 构建这一个辅助程序。原生 Windows 的 `unzbm.exe` 也不能替换 Linux ELF。使用不允许本地编译的环境时，在匹配的私有 ARM64 Linux 环境按下面流程做提取，把最后的 APFS 交回 USB 主机。

```bash
if [ "$(uname -s)-$(uname -m)" = Linux-aarch64 ]; then
  install -m 0755 local/cloud/runtime/host-tools/unzbm xnu-deps/host/bin/unzbm
fi
KEEP=1 bash ios165/fetch.sh
```

- `Unsupported Method` 发生在部分 LZBITMAP 文件时，7-Zip 可能留下空文件及配套属性。`unzbm` 还原它们。不能忽略所有 7-Zip 错误，必须检查脚本最终状态、剩余属性和关键文件。
- 预期有 `ios165/rootfs/`、`system.files`、`system.manifest`、`var.skel`、`cryptex/`、`cryptex-app/`、`20F66__iPhone10,3_6/`。以下检查只做初筛，不能代替 APFS 逐项验证。
- 旧的 `.done-*` 会跳过相应提取，尤其要注意改了 `select-system.py`、换过归档或跨机器复制树的情况。不要手工创建完成标记。

```bash
python3 - <<'PY'
from pathlib import Path
p = Path("ios165")
for name in ["system.files", "system.manifest", "var.skel", "rootfs/sbin/launchd",
             "cryptex-app/usr/libexec/webbookmarksd",
             "20F66__iPhone10,3_6/dyld_shared_cache_arm64"]:
    f = p / name
    assert f.is_file() and f.stat().st_size > 0, name
assert len(list((p/"20F66__iPhone10,3_6").iterdir())) == 43
for name in ["rootfs", "cryptex", "cryptex-app", "20F66__iPhone10,3_6"]:
    d = p / name
    assert d.is_dir() and not d.is_symlink() and not any(d.rglob("*:com.apple.*")), name
print("iOS inputs present")
PY
```


## 7. 使用云端组件组装两份 APFS

这是从公开组件推导的基础桌面配方。**本次按键真机使用过的带 Sileo 私有镜像并未上传**，下面不会生成与它逐字节相同的系统。建议先做基础桌面，再一次只换一个功能。这里假设全新 checkout、没有可选的 `apps/`、`jb/`、`ssh/`、`fw-audio/`、`fw-wifi/` 或旧的 `userland/obj`。保留 `fw-gpu/`。不要在包含原始备份或其他试验的目录上覆盖构建。

### 7.1 还原可执行权限并准备基础 root

Actions ZIP 解压后可能丢掉执行位。不能只看文件是否存在。先按第 3 节验内容，再在 Linux 上将本次的 `programs` 导入 `prebuilt/userland`。不要把 `host-tools` 当成手机上的程序。`programs/hello` 是单独的静态自测，`hello_dyn` 是用户空间动态程序。旧附件只收集了 `userland/obj/`，可能缺前者。遇到 `cp: cannot stat 'obj/hello'` 请用包含 `30a451b` 的 runtime 重新构建，不能拿 `hello_dyn` 改名填补。

```bash
(
  set -eu
  RT=local/cloud/runtime
  test ! -e prebuilt/userland
  test ! -e userland/obj
  test -s "$RT/programs/hello"
  test -s "$RT/programs/hello_dyn"
  test -s "$RT/programs/stage0"
  mkdir -p prebuilt/userland
  cp -a "$RT/programs/." prebuilt/userland/
  python3 - <<'PY'
from pathlib import Path
for d in [Path("prebuilt/userland"), Path("local/cloud/runtime/components")]:
    for f in d.rglob("*"):
        if f.is_file():
            with f.open("rb") as src:
                if src.read(4) == b"\xcf\xfa\xed\xfe":
                    f.chmod(0o755)
PY
  test -x prebuilt/userland/init
  test -x prebuilt/userland/stage0
  test -x "$RT/components/triangle_app"
  unset JOBS REST FLASHBOOT ADSP JB CHECK COMPONENTS_ONLY EXTRA EXTRA_SHARE
  unset RC RC_JOBS INJECT ACE5_KIWI_FIRMWARE_DIR ACE5_KIWI_RAMDISK_OUT
  PREBUILT=1 GL=1 SHARE=1 WIFID=0 DEVICE=giulia bash userland/build.sh
  test -s userland/root/etc/rc
  test -s userland/root/lib/libredwood.dylib
  test -s userland/root/LaunchDaemons/com.apple.backboardd.plist
)
```

这里 `PREBUILT=1` 选择已校验的云端程序，`GL=1` 带入图形库，`SHARE=1` 避免按默认路径打入某些私有凭据，`WIFID=0` 省去尚未接通无线硬件的守护进程。`SHARE=1` 不能把镜像变成可公开文件。特别注意 `JOBS` 在 XNU 构建中通常表示并行度，在 `userland/build.sh` 中却会替换整组 launchd 任务名。遗留的 `JOBS=2` 能让桌面根本起不来。字符串开关有些判断是否为空，写成 `FLASHBOOT=0` 也可能开启对应路径，基础流程应当 unset。

### 7.2 增加图形组件、服务与测试应用

在同一个 Linux 文件系统执行。`prepare-gpu-system.py` 使用硬链接，要求输出目录不存在并与 iOS 输入在同一卷。这里选 `rc.jobs.daily`，不会自动点按桌面。`userland/build.sh` 生成的中间镜像和最终要传的两份镜像路径不同。

```bash
python3 tools/ace5/prepare-gpu-root.py \
  --base userland/root --components local/cloud/runtime/components \
  --ios-root ios165/rootfs --output local/root-daily \
  --metal --app --display-test --compositor-threading inline \
  --jobs tools/ace5/rc.jobs.daily
python3 tools/ace5/prepare-gpu-system.py \
  --ios ios165 --stage0 userland/obj/stage0 \
  --triangle local/cloud/runtime/components/triangle_app \
  --output local/system-metal
```

`inline` 只给 backboardd 设置 Mesa 线程策略。可用不同的输出目录对照 `auto`，不要把历史单核数据直接套到七核。`sleepd` 与 `configd` 会被补进小 root。系统树里保留原 `launchd.ios`，另放 `stage0`，把 `LaunchDaemons` 指向 `/redwood/LaunchDaemons`。强行跟随链接复制会破坏这个布局。想要原生动态壁纸还要在第一条命令加入 `--wallpaper` 并用 macOS `sips` 做图层转换，详见[完整构建第 6 节](BUILD.zh-CN.md)。没有这组材料时先用不含预解码壁纸的基础版。

### 7.3 生成与检查

```bash
test ! -e local/root-daily.apfs && python3 tools/apfs/mkapfs.py \
  -z --plain fw -o local/root-daily.apfs redwood=local/root-daily
test ! -e local/system-metal.apfs && python3 tools/apfs/mkapfs.py \
  -z -o local/system-metal.apfs System=local/system-metal,manifest=ios165/system.manifest
python3 tools/apfs/apfs.py info local/root-daily.apfs
python3 tools/apfs/apfs.py info local/system-metal.apfs
python3 tools/apfs/apfs.py ls local/root-daily.apfs /fw
python3 tools/apfs/apfs.py ls local/system-metal.apfs /sbin
```

小卷名 `redwood` 是现有挂载约定，保留这个名字不会将板型改成 POCO。`--plain fw` 让内核可直接读固件。大卷名为 `System`，打包时需要原来生成的 manifest 还原文件权限、属主和链接。小 root 须 ≤ 32 MiB，系统文件非空且字节数 < `0xffffffff`。即使过了主机的大小检查，loader 也可能因实际内存布局而拒绝。设备物理内存、XNU 上报的可用内存和 APFS 容量互相独立。

**完整校验**用下面两条命令。`check-image.sh` 在缺少主机工具时会下载并编译 apfsck、apfs-tool、fnvsum。若个人电脑不承担编译，请移交给自己控制的私有 Linux 构建环境，保留输入树和 manifest。不要把镜像传给公开 Actions。前面的 `info` 和 `ls` 仅检查部分目录，不能宣称完成全量回读。

```bash
bash tools/apfs/check-image.sh local/root-daily.apfs redwood=local/root-daily
bash tools/apfs/check-image.sh local/system-metal.apfs System=local/system-metal,manifest=ios165/system.manifest
sha256sum local/root-daily.apfs local/system-metal.apfs local/cloud/arm64/artifacts/mach.ace5
```


如果源树曾经做过其他试验、日志包含错误、回读缺文件或哈希不一致，就不要上机。Windows 端收到文件后重新算 SHA-256。工具链、SDK 和手机固件版本不同可能产生不同结果，记录每轮实际输入。准备好之后转到[实机手册](RUNBOOK.zh-CN.md)。

## 8. 哪些改动需要重建什么

| 改动 | 最短重建路径 | 容易遗漏的检查 |
| --- | --- | --- |
| `xnu/files/`、`xnu/redwood.patch` | ARM64，换 `--kernel`，重做 selftest | 真正参与编译的是 `xnu/apply.sh` 生成的树。在生成树里编辑不会自动回写补丁 |
| `xnuloader/`、`uefi/`、打包协议 | ARM64 回归 + UEFI，重新组装对应阶段的 img/JSON | 对应 loader 和内核的协议必须匹配。旧镜像里嵌入的 payload 不会自动更新 |
| `tools/ace5/phone.py` | 新版主机脚本与单测 | 新参数需要相应内核或 loader 支持。注意发行包里也可能有脚本副本 |
| `userland/src/inject.c`、图形库、`rc.jobs` | 代码改动重新跑 runtime，纯任务列表可复用程序。重新生成小 root | 改了 `stage0`、Triangle 或系统侧插件布局时还要重打大系统 |
| `select-system.py`、字体、壁纸、系统 App、dyld | 重新提取相关树，重做大系统 | 联动检查 `system.manifest`、小 root 任务和资源路径 |
| 手机更新 Android / vendor | 重新核对身份、备份、DTB 和四份固件，重组 boot 及小 root | 固件和板级配置可能变化，不根据机型名猜兼容 |
| 只改 `--cpus`、`--fb-hz`、`--buttons` 等已支持的运行参数 | 同一套已校验文件，正常退出后重新 run | 仅在 loader 保持健康且无需复位时复用大系统 |

## 9. Sileo、壁纸和历史打包器

Sileo 实测可以打开并停留。它是本地用户空间内容，和按键内核、`--metal` 或某个开机开关没有绑定关系。公开源码有[可选前缀准备脚本](../tools/mk-jb.sh)、[系统组装逻辑](../userland/build.sh)和[历史自动化任务](../userland/rc.jobs.sileo)。前缀通过系统镜像提供，运行期间的 `/private/var` 会重建。实测打开应用不代表联网、更新软件源、安装或跨重启保留已验证。

- 若要维护这一变体，用独立工作副本，先核对外部依赖和来源，保留干净基础版对照。`prepare-gpu-system.py` 明确拒绝已有 `jb/root/var/jb`、`apps` 或 `fw-audio` 的最小系统构建，防止可选内容被悄悄漏掉。完整变体需走 `userland/build.sh` 的对应系统树路径。
- `rc.jobs.sileo` 是历史自动交互场景，包含等待网络、更新索引、滑动和点按等动作。人工体验不要直接套用。测试前打开自己的 `etc/rc.jobs` 检查每一行。不要在实验系统内输入个人账户、支付资料或其他敏感内容。
- 旧的 `share.py` 和 `direct.py` 面向已经组装好的离线包。云端 ZIP 没有该包的根目录、已授权的第三方材料和本机备份。不要靠删掉校验来让两者看起来兼容。发布自己的 fork 只推源码、构建流程、变更记录和脱敏后的结果。

## 10. 出一个别人能复核的版本

1. 留下完整源码提交、分支、对应工作流名、运行编号、重试编号、附件摘要和各文件哈希。记录当时主机架构，标清哪些是历史测试。
2. 保存 `--kernel`、`--root-image`、`ramdisk --image` 所指文件各自的哈希和参数。设备唯一标识、系统材料和原始日志只留本地。
3. 提交前运行 `git diff --cached --name-status`、`git diff --cached --check` 和 `python3 -B scripts/check-public-source.py`。检查器只读已跟踪文件，无法替代对即将公开的完整提交历史和每个附件的人工检查。
4. 用新的 checkout 验证说明，尤其从 ZIP 还原的权限、同卷硬链接和启动后返回 Android。没有进行的测试就写未测。原始许可与来源见 [NOTICE](../NOTICE.md)。
