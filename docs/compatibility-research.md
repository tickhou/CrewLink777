# 共享驾驶舱的机型适配与验证

两人想一起飞，先确认两台电脑载入相同机型、相同航电版本和相同导航周期。即使两边都能按下 LNAV，当前航段、飞行指引和实际飞行路径仍可能不同。最有用的测试是在两台显示器上比较按键产生的结果。

本页记录调研与测试建议。下表中的机型是本地检查到的候选项，实际启用范围请看本版 README 和机内接口报告。

## 现有插件能给我们的启发

| 公开资料 | 可借鉴的方法 | 对 CrewLink 的意义 |
| --- | --- | --- |
| [SmartCopilot 配置说明](https://sky4crew.com/hangar/)与[新版概览](https://next.sky4crew.com/) | 把变化时传送的开关、双向按键和跟随操纵权的连续轴分开。新版介绍了按机型选择配置及 YAML 格式。 | 驾驶盘和油门由当前操纵者提供。航电按钮可由两边操作。若一次点击同时触发指令和动画，需要去重。 |
| [SharedFlight 支持清单](https://sharedflight.com/supported) | 分别列出默认 C172 的普通版和 G1000 版，也区分不同开发者的 737 和具体版本。 | 配对时核对开发者、机型文件、面板版本和配置版本。不能由 B738 这个代号推断它是默认版、Zibo 或 LevelUp。 |
| [WingPair 项目说明](https://github.com/Themiracleitself/WingPair) | 面向 XP12 Windows 的项目为 Zibo 增加 CDU 和 FMC 差异核对。项目记录了自测环境和局限。 | 当两个 FMC 的内部状态无法直接传送时，可分别比较可读的页面、航路和航段。即使两边都显示 LOAD，也要核对航路内容。 |
| [XSharedCockpit 项目说明](https://github.com/supercoder186/XSharedCockpit) | 用机型配置显式指定共享的指令和数值，作者提醒还存在同步缺口。 | 把可共享接口列成明细，分别标记两端可用、仅读取、写后不符、未验证。 |

这些资料说明了不同产品的设计选择。本调研未引入第三方插件、源代码、机型资产或配置。没有足够的公开证据证明这些产品能完整同步 FF 777 v2 的全部内部系统。

## XP12 载入另一架飞机后怎么选配置

[SmartCopilot 的配置文档](https://sky4crew.com/hangar/)把变化时发送的数值、持续发送的数值、随操纵权切换的轴和双向指令分开。它的[新版说明](https://next.sky4crew.com/)还介绍了自动选择配置。[XSharedCockpit 的代码](https://github.com/supercoder186/XSharedCockpit/blob/master/plugin.cpp)从当前飞机目录寻找 `xsharedcockpit.cfg`，按配置查找数据和指令。[WingPair 的 Zibo 配置](https://github.com/Themiracleitself/WingPair/blob/main/profiles/Zibo738.txt)针对具体版本指定旋钮和开关的反馈及动作。一个驾驶舱里看到的开关，换一个开发商制作的同型飞机，可能已换了接口。

CrewLink 用 [XPLMGetNthAircraftModel](https://developer.x-plane.com/sdk/XPLMGetNthAircraftModel/) 取得当前玩家的飞机。先找专用配置，找不到时再检查 XP12 的 ACF、ICAO、可飞行标记、引擎数和类型。通用模式只从内置的标准接口中选取双方都有的项目，双方交换配置摘要和可用标记。不会从另一台电脑下载可执行动作，也不会自动运行第三方的配置文件。

例如在 B742 上，交接时四个油门位置各自传送。航向旋钮传送增减动作，避免同一动作又写入一个航向值。若厂商把旋钮接到了独有的插件，标准指令可能无效。用 **Tools → Shared controls** 检查，再对照两个驾驶舱的实际读数。自定义航电需单独适配。

## 同一个动作怎样传到另一台电脑

假设副驾驶用鼠标按一次 LNAV。CrewLink 会先检查双方有没有相应的控制接口。收到本机指令时，插件把按下、松开或单次动作发给另一端。部分直接操作 3D 按钮的机型会绕过指令，这时插件可以观察已配置的动画变化，并抑制重复发送。接收端调用自己机模的指令，在本地显示动画。双方还要对照模式灯和 PFD 顶端的 FMA。两台 FMC 的当前航段或导航数据有差异时，同样的按键仍可能产生不同结果。

网络层有几种做法。[SmartCopilot 的直接连接模式](https://sky4crew.com/direct-mode/)可以由一方建立连接，[SmartCopilot 4](https://next.sky4crew.com/)另提供中继和自动选择配置。[SharedFlight](https://sharedflight.com/)由服务器托管连接，自动配置机型并分配座位。[XSharedCockpit](https://github.com/supercoder186/XSharedCockpit)用配置文件列出要同步的指令和数据。

CrewLink 的机长端通常在选定的私网 IPv4 上监听 TCP 49777，副驾驶发起连接。若启用 Mac 的 Tailscale 用户空间模式，机长端监听回环地址，通过原有 Tailscale 服务转发，邀请使用该服务自己的私网地址。机长让出操纵权后，连接仍由机长端维持。每秒最多约 30 次状态更新，按钮按事件发送。两端各自读取和运行本机机模，不传输画面。双方的 VPN 必须提供点对点可达性，底层 VPN 可能自行选择中继。地址消失后要在面板中重新选择网络。

## 0.11 发动机联动

XP12 的 772 和 77W 各有一组同型号双端测试。按左右侧跟随六类 XP 故障，并在空中利用分离、意外停转或火势与警报的组合补充判断。没有找到能从机模外部直接指定任意实时 FF 内部故障的已验证接口。请用 FF 的 FAILED ONLY 和 EICAS 核对实际结果。需要两边选中同一 FF 具体项目时，可在停机后制作同一倒数的 CLENGINE 练习副本。原生触发时间和隐藏后果仍由两套 FF 分别计算。

## 0.10 的功能核对

| 双人飞行的目标 | 已有证据 | 仍要核实 |
| --- | --- | --- |
| Mac 与 Windows 在 XP12 用 772 或 77W | 两个架构的 Mac 模块和 x64 Windows 模块完成加载检查。模拟接口覆盖同型号 772 和 77W。 | 两台实体电脑各自加载相同 FF 版本，核对菜单及机模接口。不能一台 772 配另一台 77W。 |
| 分处两地联机 | 本机 Tailscale 的真实服务已跑通自回连，测试程序也验证了五组模拟延迟。 | 朋友的设备权限、直连或中继路径、实际丢包和长航程稳定性。 |
| 在 3D 驾驶舱看另一人操作 | 已模拟两侧按键、开关、旋钮、驾驶盘、操纵交接和优先接管。 | 逐项核对 FF 实际动画和动作结果。两个端点都能读取的指示不一定可以写入。 |
| 导航、SimBrief 和双 CDU | 配对前检查导航文件。可核对部分页面、已查看的 RTE / LEGS 分页和 REQUEST、LOAD、EXEC 条件。左、右 CDU 可以各自停在不同页面。 | 两边各自在 FF 提取同一份计划，核对实际执行航路、航段和计算结果。隐藏页面仍由机模处理。 |
| 自动驾驶、重量、系统和故障 | 离线验证了 MCP 保护、FPA 回读、12 项 XP 自动飞行指示、部分配载写入、故障指示及新存档核对。 | 自动驾驶和发动机独立计算。存档不会自动载入，随机故障没有实时全量复制。 |
| 地勤、EFB 和断路器 | 已模拟 BetterPushback、openSAM、舱门、断路器和两端浏览器手势。 | 本机动画、服务完成状态和机场兼容性要分别核对。FF 的[远程仪表](https://downloads.flightfactor.aero/products_info/FlightFactor777_200ER_300ER_changelog.html)操作同一台主机。 |
| xPilot 和 VATSIM | 已模拟共享驾驶舱角色、机长优先 PTT、释放、超时、收讯指示及人工听见确认。 | 语音由 xPilot 负责。未做真实 ATC 连线验证，详见 [xPilot 共享驾驶舱说明](https://docs.xpilot-project.org/docs/client/shared-cockpit)和 [VATSIM B11](https://vatsim.net/docs/policy/code-of-conduct/)。 |

[SharedFlight 的公开支持清单](https://sharedflight.com/supported)本次列出 49 个产品，未检索到 777、B772 或 B77W 条目。清单可能随后更新。[SmartCopilot 4](https://next.sky4crew.com/)介绍了配置自动选择、中继、多人座位与独立分配油门等能力。CrewLink 当前只面向两个席位，异地可达性依赖用户的网络。以上是公开说明和本项目测试的对照，未做同条件竞品实飞。

## 从本机文件看到的差异

检查了本机两套 X-Plane 的 `Aircraft/Laminar Research`、驾驶舱操纵器引用、`Resources/plugins/Commands.txt` 和 FF 版本文件。XP11 目录里有 15 份默认机型 ACF，XP12 有 24 份，含航电、浮筒及 AI 变体。以下仅列适配时最相关的机型。

| 机型 | 本机 XP11 | 本机 XP12 | 适配重点 |
| --- | --- | --- | --- |
| FF B772 / B77W | B772 | B772、B77W | 本轮检查的两份 FF 版本分别为 `020607` 和 `020618`。先用同一版本和同一型号配对。目录内附带 XP12 的文件不等于 XP11 能加载对应机型。 |
| 默认 B738 | 有 | 有 | 两版都有 `b738.acf`，父目录却分别叫 `Boeing B737-800` 和 `Boeing 737-800`。部分飞行指引开关从 `laminar/B738` 改用 `sim/autopilot`。 |
| 默认 C172 | 普通、G1000、浮筒 | 普通、G1000、浮筒 | 三种变体的 ICAO 都是 C172。普通版与 G1000 版的导航面板按键不同。只向单发机的第一个油门通道写入。 |
| 默认 BE58 | 有 | 有 | 两版都有 `Baron_58.acf`。XP12 的驾驶舱还引用 `laminar/b58` 指令。分别验证左右发动机、混合比与螺旋桨控制。 |
| 默认 A333 | 未见 | 有 | `A330.acf` 与 `A330_AI.acf` 的 ICAO、作者相同。应排除 AI 版本并区分 FCU 旋钮的推、拉、转。 |
| 默认 MD82、BE9L、C750 | MD82、BE9L | 三款均有 | 可列入后续适配。MD82 和 C750 各自使用专用接口，BE9L 需要单独处理涡桨动力控制。 |

## 为什么不能只数接口

1. **先识别机型。** [XPLMGetNthAircraftModel](https://developer.x-plane.com/sdk/XPLMGetNthAircraftModel/) 的 0 号是玩家飞机。应在本地识别文件与变体，配对时只交换简短的机型标识，完整路径留在本机。
2. **再查实际接口。** 驾驶舱模型中出现的标识只说明模型引用了它。用 [XPLMFindCommand](https://developer.x-plane.com/sdk/XPLMFindCommand/) 和 [XPLMFindDataRef](https://developer.x-plane.com/sdk/XPLMFindDataRef/) 检查当前运行的机体注册了什么。缺少的接口应跳过。禁止对端指定任意本机指令或路径。
3. **确认操作结果。** [XPLMCanWriteDataRef](https://developer.x-plane.com/sdk/XPLMCanWriteDataRef/) 明确提醒，模拟器可能逐帧覆盖写入。比较下一帧及稳定后的读值。若机体反复拒绝，停止追写并提示两边检查。
4. **区分指令与状态。** [X-Plane 自动驾驶接口说明](https://developer.x-plane.com/article/accessing-the-x-plane-autopilot-from-datarefs/) 说明部分模式位写入会触发切换。禁止把整组模式位照抄过去。优先转发用户的操作，独立核对目标值、模式灯和 FMA。
5. **为复杂机型保留专用检查。** [FlightFactor 777 版本记录](https://downloads.flightfactor.aero/products_info/FlightFactor777_200ER_300ER_F_EE_changelog.html) 记录过 MCP、CDU 和停留刹车接口的变化。FF 驾驶盘动画、CDU 显示格式和重量限制都需要按机型处理。其他机型先验证通用功能，再逐项开放专用接口。

## 双机验收顺序

- **配对前**，让两端故意选不同面板或不同机型，确认连接被拒绝且没有任何操作写入。再用同版同机型在同一停机位离线配对。
- **在地面上**，轮流操作一个灯、一个旋钮、一个面板按键，检查两边是否各执行一次，是否出现误触或回弹。对单发和双发机分别检查油门数量。交换操纵权后重复。
- **检查航电时**，分别核对普通 C172 的 GPS 按键和 G1000 版的软键。对 B738 核对左右 CDU、航向、速度和预选高度。对 A333 逐一核对 FCU 推拉及旋转后的模式。对 FF 先确认双方取得同一份简报，再测试 REQUEST 和 LOAD 到达时间不同的情况。
- **离线试飞时**，从滑行开始，两人轮流手飞并测试自动驾驶。比较航迹、姿态、显示器上的生效模式和预位模式。断开自动驾驶后确认没有残留输入。
- **检查中断与恢复时**，在停机位测试按住 PTT 时断开、暂停、断网和切换机型。确认两端能恢复本地控制，插件不保留发话或按键。最后测试跨地区 VPN 延迟。联网飞行前另行检查 xPilot 的身份和发射状态。

记录每一项的机型文件名、模拟器和机体版本、运行平台、两端操作结果及异常。建议将结果分为“双方已实测”“仅看到接口”“读回不一致”和“未开放”。加载机型后的双机测试与模拟接口测试应分开统计。
