# Wi-Fi 接手笔记 · 先区分电源、建链、枚举与联网

**截至 2026-12-12，HackiOS 这条公开主线尚不能在 Ace 5 上连 Wi-Fi。** `main` 里有板级驱动、保护和回归测试。按键实测没有启动无线诊断。没有本项目在本机 XNU 下稳定枚举目标并完成扫描、关联、DHCP、收发的证据。

## 1. 先看哪个版本

| 公开代码 | 已做的事 | 不能据此推断的结论 |
| --- | --- | --- |
| [主线 Wi-Fi 基点 8ed7878](https://github.com/cheng343/HackiOS-Ace5-lab/commit/8ed7878a1d53a9e85e8330dd4d14145df6d188b4) | 限定 WCN7850 配置就绪等待时间，保留较早的供电、控制器和诊断代码 | 修改等待上限没有证明设备会从 Detect 进入 L0 |
| [PHY 检查 5ea2f5a](https://github.com/cheng343/HackiOS-Ace5-lab/tree/5ea2f5abe61fa2cc6c82c3620f6d094e69d0ca77) | 在原轮询预算内确认 PCS 就绪状态 | 不作为本次按键实测的一部分 |
| [J · 788b418](https://github.com/cheng343/HackiOS-Ace5-lab/tree/788b4182c692dc623bcd335ec88471805aef94e5) | [云构建](https://github.com/cheng343/HackiOS-Ace5-lab/actions/runs/45008421070)及真机 PIPE 时钟专测，CESTA 配置跨复位和 PHY 启动保留，观察到 PERF 4/4、cbcr=0、mux=0 | PERST 仍保持，LTSSM 未开启，未访问 DBI。软件可见的时钟检查不等于引脚波形通过 |
| [K · 2942c41](https://github.com/cheng343/HackiOS-Ace5-lab/tree/2942c41ddc0bbd3f35c3894a8c3a9f7e6807f5a6) | [云构建](https://github.com/cheng343/HackiOS-Ace5-lab/actions/runs/45010666170)及真机隔离检查，PIPE-only 时 DBI、iATU、CFG、BAR0 均未映射，之后确认回到 Android | 刻意不开放端点窗口，不能拿来证明 ID 已经读到 |
| [M · 6be36bc](https://github.com/cheng343/HackiOS-Ace5-lab/tree/6be36bc0370d072e73109e8219d24625d82214a4) | [云构建](https://github.com/cheng343/HackiOS-Ace5-lab/actions/runs/45020195019)通过，围绕 GPIO18/19 唤醒转发做独立验证，未在本机实测 | 仅通过主机模拟。这个模式不释放 PERST、不训练、不上电联网 |

上述分支按研究目标保留。字母是历史实验编号，不能按字母顺序把每个实验当成累积修复。没有把未实测的 M 合到默认启动流程。[原始移植笔记](ACE5-WIFI-PORT.md)按时间记录了很多早期判断。阶段 5 之后的复测要和早期全黑记录分开。

在自己的 fork 内可以只对比指定版本。已按[构建教程](FORK-BUILD.zh-CN.md)设置 `upstream` 时使用以下命令，不改变当前工作树。先按远端引用取得历史，再核对完整提交。

```bash
git fetch --no-tags upstream \
  refs/heads/wifi/ace5-giulia-pdc-wake:refs/remotes/upstream/wifi/ace5-giulia-pdc-wake
M=6be36bc0370d072e73109e8219d24625d82214a4
git rev-parse upstream/wifi/ace5-giulia-pdc-wake
git show --stat "$M"
git diff --stat "HEAD...$M"
git show "$M:docs/ACE5-WIFI-GIULIA-PDC-WAKE.md"
```

`--wifi-pdc-wake-forward` 是 M 的独立入口。主线 `phone.py` 不识别这个参数。不要只换主机脚本、只换内核或把 K 的启动器直接指向 M。M 还需要独立的版本配对、当前设备树确认、复位观测与日志判定。

## 2. 为什么 Recovery 的模块不能直接拿来用

Android/Recovery 的 `.ko` 依赖 Linux 的模块格式、内核符号、中断、PCI、DMA、网络栈和相关平台服务。这里运行的是 XNU。Android 下能联网可以用来核对板型、固件和时序，不能将 Linux 模块直接复制进 iOS 代替驱动。公开的 Android 6.1 内核能否独立开机也不是编译本项目 XNU 的前提。

在这台 PKG110 的 Android 参考记录中，PCIe0 根端为 `17cb:0113`，WCN7850 / Kiwi 端点为 `17cb:1107`，端点绑定 `cnss_pci`。曾观察到活动链路 5.0 GT/s ×1。电源状态变化后也可能看到 runtime suspended。**读到根端 ID 只能证实根端窗口有回应。**

## 3. 阶段上限和实际证据

正常 bring-up 的枚举见 [giulia_wifi_bringup.h](../xnu/files/bsd/dev/giulia_wifi_bringup.h)。`--wifi-bringup-stage 0` 表示走完整路径，初次诊断不能误用它当作空跑。带特殊 CESTA 子模式时会从常规流程分叉，判断实际访问范围要看 [XNU 接线](../xnu/files/bsd/dev/giulia_wifi_bringup_xnu.c)。

| 上限 | 常规路径关注点 | 至少应记录 |
| --- | --- | --- |
| 1 | SUPPLY_STAGE | WLAN/BT 与 PERST 隔离，电源投票、应答和错误 |
| 2 | NOC_STAGE | 互连、CRM/BCM、时钟和 QoS 的请求与回读 |
| 3 | POWER_RESET | 控制器电源域、复位前后状态，异常时是否仍能合法访问 |
| 4 | PHY_START | PHY 与 PIPE。区分普通流程、CESTA 专测和只看时钟的分支 |
| 5 | LINK_PREPARE | DBI 和根端身份。记录首次访问前及返回后的最后标志 |
| 6 | PERST_RELEASE | 复位释放读回和时序，失败时重新隔离的结果 |
| 7 | LINK_TRAIN | LTSSM、DLLLA、链宽速率、就绪位和精确的端点身份 |
| 8 | MEM_ENABLE | 在身份与资源条件满足后检查内存窗口 |
| 9 | SOC_INFO | BAR0 可用性和 Kiwi 版本，不能沿用 Android 缓存值充当 XNU 结果 |
| 10 | MHI_SNAP | MHI 初态快照。尚不说明固件启动或联网 |

**历史上踩过的坑**

- 第一次读 `DBI+0` 曾返回全 1，或在“访问开始”与“已返回”之间失联。断电后再读 MMIO 也会造成二次故障。必须区分进入失败、清理失败和日志传输失败。`start rc=0` 后若 `stop rc=-4`，整轮恢复仍未通过。
- 后续一个候选能读根端 `17cb:0113`，PERST 和 LTSSM 使能可回读，但 1001 次采样都处于 Detect.Quiet，端点 ID 为 0。提前时钟、固定 Gen1 ×1、保留原生速度能力等单项变化均没有给出成功枚举证据。曾短暂观察到 Detect.Active，仍不能代替稳定 L0。
- 启动 PERF 4/4、十条 AOP WLAN PDC 消息获确认、RPMh 资源请求有响应是不同的检查。**AOP 表消息和 TLMM 的 GPIO 唤醒转发也不是同一个设置**。不能由其中一个通过推断另一个生效。
- Android 解锁、使用新线或切换 USB 端口可以改变观测条件，无法补齐 PCIe 建链。出现 `900e`、代码 43 或日志时间断层时，先确定手机是否真正恢复。不要自动循环下发同一次试验。

## 4. M 的假设和下一次有价值的验证

[同机型 UniXNU 记录](https://github.com/tycykp/UniXNU-OnePlus-Ace5/blob/aaa100d19f6fb14e5897a7e496edf7838d4d4e9f/hardware/sm8650-wifi-pdc-routing.json) 报告在 GPIO18、GPIO19 进行 PDC 唤醒路由之后到达 L0 并读到目标端点。我们的 Android 设备树也含相同两根 GPIO 的 `mpm_wake_set_gpios`。这是一个值得验证的差异，仍需在 HackiOS 的时序下独立复现。

[M 的设计说明](https://github.com/cheng343/HackiOS-Ace5-lab/blob/6be36bc0370d072e73109e8219d24625d82214a4/docs/ACE5-WIFI-GIULIA-PDC-WAKE.md)明确要求先隔离固件和中断，确认独立冷返回，再只检查 GPIO 路由。这个模式甚至不映射 PCIe 控制器和 PHY。即使将来看到 `GPIO18/19 PDC wake forwarding verified`，也只能记录“路由回读通过”。

后续建议按以下顺序保留可以证伪的结果。

1. 先在主机复跑 M 的保护测试，确认拒绝错误硬件、丢写、租约丢失与部分修改，保留最小映射。
2. 为 M 单独绑定当前 DT、loader、内核、诊断小 root、参数和运行编号。核对测试前已有恢复手段。完成路由读回及新的 Android 会话确认之前，不并入自动启动。
3. 路由验证成功后另做一个只改路由条件的建链对照。对照要保持其他电源、复位、PHY 与时限条件一致。分别记录 L0、根端身份和精确的 CFG0 端点身份。
4. 只有端点可靠后，再依次评估 BAR0/版本、MSI、SMMU 与 DMA 隔离、MHI/BHI/BHIE、固件传输及 ready、QMI/WMI 和 iOS 网络接口。最后单独证明扫描、关联、DHCP、DNS、双向数据及断开重连。

## 5. 继续读代码

- 板级配置与供电见 [giulia_wifi_board.c](../xnu/files/bsd/dev/giulia_wifi_board.c)、[giulia_wifi_gpio.c](../xnu/files/bsd/dev/giulia_wifi_gpio.c) 和 [giulia_wifi_supply.c](../xnu/files/bsd/dev/giulia_wifi_supply.c)。
- 训练状态与收尾见 [giulia_pcie_link.c](../xnu/files/bsd/dev/giulia_pcie_link.c)、[giulia_wifi_bringup.c](../xnu/files/bsd/dev/giulia_wifi_bringup.c) 及 [host 回归](../tools/ace5/test-pcie-bringup.py)。
- 主机参数与日志判定见[参数手册](BOOT-ARGS.zh-CN.md)和 [phone.py](../tools/ace5/phone.py)。私有 KIWI 固件布局只能在本机准备，见 [private-kiwi-ramdisk.py](../tools/ace5/private-kiwi-ramdisk.py)。
- 恢复失败优先阅读[排错表](TROUBLESHOOTING.zh-CN.md)。公开反馈只需提交版本、模式、最后成功阶段、第一条失败信息、是否确认恢复，避免整份日志、DTB、固件或设备标识。
