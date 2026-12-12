# 与 YiKongk/HackiOS-Ace5 的区别

2026-12-12 核对两仓库公开代码时，[YiKongk 的 main](https://github.com/YiKongk/HackiOS-Ace5/tree/ab2acffc3d143c79707f0b84e6b786c2210e4fde) 指向 `ab2acff`。这个提交也是本仓库的祖先。GitHub 将 `cheng343/HackiOS-Ace5-lab` 登记为独立仓库，代码沿用同一份 Git 历史。这里说“上游”特指这个公开快照，不对作者的私下进度做推断，也不把其他机型或 UniXNU 的结果算进任何一方。

**一句话概括**。上游已经在 Ace 5 上做到了 RAM 启动、iOS 桌面、S3910 触摸、Adreno 750 桌面合成和部分 Metal。本仓库在这套实现上加入多核配置、图形与退出修正、实体按键、电量计、若干无线硬件诊断和云端构建。希望继续研究硬件时，可从本仓库开始。若要复查最初单核实验，用上游固定快照作对照。两边都没有可以承诺日用的 Wi-Fi。

## 1. 为什么选择这两个提交

主比较终点用[按键真机版本 b3f9ebd](https://github.com/cheng343/HackiOS-Ace5-lab/tree/b3f9ebd9ec66ead07577525133ef03527eec5259)，便于以后复算。[GitHub 文件对比](https://github.com/cheng343/HackiOS-Ace5-lab/compare/ab2acffc3d143c79707f0b84e6b786c2210e4fde...b3f9ebd9ec66ead07577525133ef03527eec5259)和本地 Git 都显示上游独有 0 个提交，本仓库独有 167 个。之后的交接文档、许可补充和 [runtime 的 hello 打包修正](https://github.com/cheng343/HackiOS-Ace5-lab/commit/30a451b)不计入下列实测代码统计。最新 main 可以用文末命令重算。

| 统计口径 | 结果 |
| --- | ---: |
| 跟踪文件总数 | 621 → 811 |
| 发生改变的文件 | 228 个，新增 190，修改 38，删除 0 |
| Git 行差异，包含文档、测试、脚本、补丁 | 新增 34210 行，删除 286 行 |
| `tools/ace5/test*` 路径中的测试及夹具 | 新增 84 个文件，15811 行，约占所有新增行的 46% |
| `xnu/` 目录，含补丁 | 104 个变更文件，新增 13323 行，删除 90 行 |
| `xnuloader/` 目录 | 2 个变更文件，新增 695 行，删除 101 行 |
| `phone.py` 中不同的显式长选项 | 22 → 57，原来的 22 个名称都保留，行为有变 |
| 新增 GitHub Actions 工作流 | 4 个 |

测试行数很大，尤其是 PCIe、供电、异常回收和输入模拟。新增行数不能用来计算“适配完成百分比”。同样，主机测试通过、内核编译通过、本机观测到输入、用户能操作该功能是四个层次。

## 2. 用户能感受到什么

| 项目 | YiKongk 公开基线 | 这条分支的变化与实测范围 |
| --- | --- | --- |
| 启动平台 | 已有 giulia 的临时 UEFI、XNU loader、iOS 16.5 RAM、构建与恢复说明 | 延续同一条启动链和 Mu 版本。额外提供云构建、本机 DTB 组装、输入校验和失败取日志 |
| CPU | `phone.py` 启动串固定 `cpus=1`，已有 `--bootcpu 1` | 新增 [`--cpus 1..7`](https://github.com/cheng343/HackiOS-Ace5-lab/commit/c9c5a8e7638e192e7c1271930910862a14ce046d)，默认仍为 1。12 月 12 日以 7 核参数进桌面，未完成持续负载和稳定性认证 |
| 图形 | 已有 A750v2、FD750、EAGL、部分 Metal、GPU 送屏和壁纸 | 修了[停止请求的竞态](https://github.com/cheng343/HackiOS-Ace5-lab/commit/ca255b3adcef52eda9338eda52d116586b2cecbc)、提交检查、[环形缓冲刷缓存范围与送屏线程数](https://github.com/cheng343/HackiOS-Ace5-lab/commit/8ddb28df06fb00e184eb5872dfc06846c001c301)，增加慢操作计时。没有补齐 DVFS、原生 page flip 或完整 Metal |
| 刷新节拍 | 已有 `fb_hz` 的内核机制和 60 Hz 默认值 | [增加主机入口](https://github.com/cheng343/HackiOS-Ace5-lab/commit/ee9e68a5728c1f3b7421542836084f4179555584)设置软件节拍，实测组合显式 60。没有证明实现 120 Hz 面板模式 |
| 触摸 | S3910 点击、滑动已验证 | [触摸驱动](../xnu/files/bsd/dev/giulia_s3910.c)增加共享 RPMh 槽的占用和释放，避免与无线事务冲突。原始触控移植属于上游，卡顿还会影响跟手感 |
| 实体按键 | 原用户空间已有通用 `send_button` 消费逻辑 | [加入本机采样和接线](https://github.com/cheng343/HackiOS-Ace5-lab/commit/9c5372f3ec61a23a6b5148926dc0d38431537629)，实现参考 UniXNU，详见[署名](../NOTICE.md)。用户确认电源键有响应。音量键事件到了 HID，未观察到调节生效 |
| 面板开关 | 没有这组 Ace 5 选项 | `--display-power` 独立控制 DSI0，仅有主机测试。按键实测没开它 |
| 电量与调频 | 没有这套 giulia 专用的开关 | [新增电量计与 A520 EPSS](https://github.com/cheng343/HackiOS-Ace5-lab/commit/6a43a52272db656c00b76c835378b9d9118f4906)。实测能采样及恢复频率请求。充电管理、状态栏显示和稳定提速不能据此确认 |
| 长时会话 | `--seconds 0` 已存在，但与高阶段 GPU 探测互斥 | [允许受约束的无倒计时 GPU 会话](https://github.com/cheng343/HackiOS-Ace5-lab/commit/3cb75a34d6e719bc856ec610240438faca2e6c80)，观察启动、请求正常停止并收尾。按键轮已返回 Android |
| 无线 | 基线明确为 Wi-Fi 适配前 | 增加板级电源、GPIO、总线、PCIe、MHI 相关代码和测试。曾实测部分时钟与根端，尚未确认本项目稳定枚举目标端点及联网 |
| 音频、蓝牙、蜂窝、相机 | 公开基线没有完成 | 主线仍未完成。[机型守卫](https://github.com/cheng343/HackiOS-Ace5-lab/commit/f086ad03cb6022410e67bd598a999f6ab3d31302)减少错误进入 redwood 路径的风险，不增加对应功能 |

### 哪些常见说法容易夸大

- **“我们把 GPU 从无到有修好了”**。对照上游已经存在的 `--gpu-probe`、`--gpu-keep`、`--gpu-display`、`--metal` 就能看出硬件路径早已存在。本项目减少重复工作，增加测量并改善某些故障处理。历史的 4440 次送屏、约 1.78 ms 驱动时间和单核性能数据属于上游记录。没有在同条件下取得足够的前后整帧对照，不能承诺稳定 60 FPS。
- **“我们补了设置卡死和 Sileo 的全部逻辑”**。上游已有 `prepare-gpu-root.py` 的 sleepd/configd 处理、`tools/mk-jb.sh` 和 `rc.jobs.sileo`。本项目在自己的私有镜像上做了组装与实测，用户确认 Sileo 可以打开。公开源码没有分发该镜像。
- **“M 的结果说明 main 已识别 Wi-Fi”**。M 留在独立分支，主机侧验证的是 GPIO 唤醒转发。同机型其他项目的 L0 和端点证据也不能归入本仓库。详细进度见 [Wi-Fi 接手笔记](WIFI-HANDOFF.zh-CN.md)。

## 3. 开发者最值得看的差异

- [GPU 命令提交](../xnu/files/bsd/dev/giulia_gpu_live.h)原先整环处理 0x8000 字节，现在只处理本次写入的范围。越过 8192 个 dword 的环尾时分为两段。减少同步范围的收益与包长、提交频率有关。
- [loader](../xnuloader/loader.c)和 [phone.py](../tools/ace5/phone.py)增加了镜像边界与错误状态核对、短传处理、提前取回 staged 日志、受控停止及无线实验的复位条件。遇到总线卡死仍可能需要实体键。
- [云构建说明](CLOUD.zh-CN.md)和[从 fork 开始的教程](FORK-BUILD.zh-CN.md)说明怎样分开构建内核、UEFI、runtime、Windows 提取工具。XNU C/C++ 的 [ccache](https://github.com/cheng343/HackiOS-Ace5-lab/commit/4329b1a655d7159fbef55a1bea177cbc1c067bf7) 只复用匹配的编译结果。测试、准备目录、最终链接和附件校验仍需运行。

## 4. 自己复算

在本仓库完整克隆中执行。下面只读取提交，不会修改当前文件。比较最新提交时把 `TIP` 换成 `git rev-parse HEAD` 的结果。若查看原 GitHub main，先确认本地 HEAD 与远端要比较的分支一致。

```bash
BASE=ab2acffc3d143c79707f0b84e6b786c2210e4fde
TIP=b3f9ebd9ec66ead07577525133ef03527eec5259
git merge-base "$BASE" "$TIP"
git rev-list --left-right --count "$BASE...$TIP"
git diff --shortstat "$BASE" "$TIP"
git diff --name-status "$BASE" "$TIP" | cut -f1 | sort | uniq -c
git diff --shortstat "$BASE" "$TIP" -- 'tools/ace5/test*'
git diff --shortstat "$BASE" "$TIP" -- xnu
git diff --shortstat "$BASE" "$TIP" -- xnuloader
git diff "$BASE" "$TIP" -- tools/ace5/phone.py
git diff "$BASE" "$TIP" -- xnu/files/bsd/dev/giulia_gpu_live.h xnu/files/bsd/dev/giulia_s3910.c
```

原始公开快照来自 [YiKongk/HackiOS-Ace5](https://github.com/YiKongk/HackiOS-Ace5)。其他贡献者和各组件许可见 [NOTICE](../NOTICE.md) 与 [历史发布记录](RELEASE.zh-CN.md)。移植来源、构建者、真机观察和公开分发范围应分别保留。
