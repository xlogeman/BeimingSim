# BeimingSim 源码架构指南

以下路径相对于 [Source/BeimingSim](../Source/BeimingSim/)。这些目录属于同一个 UE 运行时模块，移动服务时沿用原类名和模块名。

## 从哪里开始读

[DefaultEngine.ini](../Config/DefaultEngine.ini) 将启动地图设为 MainMenu。进入使用仿真 GameMode 的关卡后，[BeimingSimGameMode](../Source/BeimingSim/Core/BeimingSimGameMode.cpp) 在 BeginPlay 创建操控目标切换器、配置管理器和画中画管理器。仿真 PlayerController 在 SetupInputComponent 中调用 USimPanelManager::BindKeys，集中绑定面板快捷键。

| 目录 | 负责的功能 | 主要入口 |
|---|---|---|
| Core | 仿真初始化、全局输入和视角切换 | BeimingSimGameMode、BeimingSimPlayerController |
| Switch | 发现目标、展示菜单、协调操控权交接 | ControlTargetSwitcher、Services/SwitchTargetDiscovery |
| Character | 角色生成、资产预热、人物操作和背包 | Services/CharacterSpawnService、BeimingCharacter |
| Car | 车辆配置注入、查找和生成 | Services/VehicleSpawnService |
| Drone | 机型切换、外观替换、挂载与分离 | Services/DroneAirframeHotSwap、Services/DronePayloadService |
| Config | 仿真配置文件切换、设备和参数读写、配置界面 | Services/SettingsFileSwitcher、SimConfigManager、Data/ |
| World | 地图切换、运行时环境控制 | Services/MapSwitchService、Environment/SimEnvironmentController、Environment/UI/SimEnvironmentWidget |
| Camera | 自由相机、视角恢复与画中画 | FreeFlyCameraPawn、Services/CameraViewService、PiP/ |
| Walker | NPC 巡逻与寻路 | WalkerNPC、WalkerAIController |
| UI | 面板协调、主菜单、通用样式与重建提示 | Management/SimPanelManager、MainMenu/、Common/ |

## 外设运行时

外设行为位于 [AirSim 插件的 Payload 目录](../Plugins/AirSim/Source/Payload/)。以下接口只在游戏线程使用。外部调用见[外设 RPC 协议](PayloadProtocol.md)。

外设代码位于 `Plugins/AirSim/Source/Payload/`。

| 目录 | 职责 |
|---|---|
| `Core/` | `PayloadTypes.h` 定义通用值、工作状态和结果，`PayloadCapabilities.h` 描述属性和动作，`PayloadDeviceBase` 管理行为。 |
| `Runtime/` | `PayloadRuntimeState` 管理安装和释放，`PayloadSlotSnapshot` 收集只读快照。 |
| `Registry/` | `PayloadSlots.h` 定义挂架顺序，`PayloadDeviceDefinition.h` 定义条目，在 `PayloadDeviceCatalog.cpp` 登记型号和行为工厂。遍历请用 `AirSimPayload::GetDevices()`，返回的只读视图由插件持有。 |
| `Protocol/` | `PayloadProtocol` 分发实例请求，`PayloadJsonCodec` 编解码能力、属性、动作及错误响应。 |
| `Tests/` | UE 自动化测试组 `Beiming.Payload` 覆盖生命周期、目录和能力协议。 |

在设备目录中将末尾的 `follow_gimbal` 设为 `true` 可启用云台跟随，默认关闭。目前手电筒和 AK-47 静态模型启用。模型以前方 +X 为准，旋转中心为槽位原点。每架载具的 `PayloadGimbalFollow` 读取最后一次通过 `simSetCameraPose` 控制的相机。FlyLab 在批量同步时最后发送当前相机，其他客户端写入也会改变来源。首次收到姿态前保持安装角，来源销毁后暂停更新。分离时保留实体朝向，卸载或分离后恢复槽位安装角。

派生类在游戏线程中通过 `IsMounted()` 检查安装状态，用 `GetSlotComponent()`、`GetVehiclePawn()` 和 `GetInstanceId()` 读取当前安装上下文。挂架没有 Pawn 宿主时载具指针为空。`SetWorkState()` 更新当前实例并在状态改变时通知面板。进入 `OnUnmounted()` 时关联已经解除，访问器返回空指针或无效 ID，状态写入返回 false。清理资源请使用设备自己保存的引用，避免重新查找同一挂架上的新实例。

1. AirSim 注册实际多旋翼时通过 `AFlyingPawn::initializeForBeginPlay` 调用 `FBeimingPayload::InitializeSlots`，临时机型模板不参与。换装和机型切换在挂架装配后调用 `UPayloadRuntimeState::Initialize`。每次安装持有一个实例 ID 和独立的 `UPayloadDeviceBase` 对象。没有注册行为的型号使用空能力基类，状态查询不会启动设备。
2. 接入新设备时，在 `FDeviceDefinition` 最后一个字段提供工厂函数，用传入的 Outer 创建新的瞬态行为对象。在 `OnMounted` 中通过 `RegisterProperty` 和 `RegisterAction` 注册能力。注册时只初始化数据和资源，避免触发主动操作。能力描述从注册表生成。
3. 控制已有实例时使用 `UPayloadRuntimeState::Find(Pawn, Id)` 和 `GetDevice()`，查找失败时停止操作。按槽位读取使用 `FindBySlot`。UI 和 RPC 共用 `FBeimingPayload::GetSlotSnapshots`，只读查询不会补建或释放实例。有网格但没有有效实例时仍为 mounted，instance_id 为空、state 为 none。设备能力版本为 1，属性类型由默认值确定，支持 bool、int32、double 和 FString。动作参数均必填。
4. `SetProperties` 先检查每项的类型、范围和写权限。可在 `OnMounted` 中用 `SetPropertyValidator` 注册一个无副作用的校验函数，接收合并后的完整属性候选值（包括未修改的只读属性），返回 `FPayloadResult`。拒绝时原值不变，错误码经 RPC 返回。非空批次通过后才更新缓存并调用一次 `OnPropertiesChanged`。空批次直接成功。设备可用 `Publish` 更新只读遥测值。回调负责把已验证的变更应用到组件，框架不回滚回调产生的外部副作用。
5. 普通卸下、换装和宿主 EndPlay 通过 `Release` 结束运行，调用 `OnUnmounted` 清理资源。分离仅改变宿主，不调用 `Release`。
6. 分离时 `TransferOnDetach` 把同一个运行时和行为对象转到落体组件，再调用 `OnDetached`。不会重复执行 `OnMounted`。依赖原 Actor 的资源需要在此回调中清理并绑定到 `GetHostComponent()`。此时 `IsDetached()` 为 true，`IsMounted()` 为 false，设备可以读 `Values()`、调用 `Publish` 和 `SetWorkState`，但不再广播给无人机面板。挂架、载具和挂载 ID 接口失效，旧 ID 无法再通过载具 RPC 控制设备。落体 EndPlay 触发最终清理。

在 UE 自动化测试中运行 `Beiming.Payload`，覆盖安装生命周期、能力隔离和参数校验。

## 常见改动

- **车辆生成异常**。从 ControlTargetSwitcher 的 SwitchToVehicle 跟到 VehicleSpawnService。先检查车辆配置注入，再检查查找或生成结果。接管、车载视角和输入恢复由 Switch/Services/ControlPossessionService 处理。ControlTargetSwitcher 继续维护当前类别、相机引用与菜单高亮。
- **修改仿真配置**。Config/UI/SimSettingsWidget 收集输入并展示保存结果。SimConfigManager 协调落盘与运行时应用。运行时环境调节独立于配置文件。项目根目录的 Config 保存 UE 工程配置，与这里的 C++ 目录用途不同。
- **缩略图和背包**。Switch/Services/TargetPreviewService 从 /Game/Previews 加载各类条目截图。每个行控件通过 FControlTargetEntryData 持有预览纹理。点击背包时，ControlTargetSwitcher 通过菜单的 GetThumbnail 获取人物纹理并传给 Character/UI/InventoryPanelController。控制器负责首次创建、复用和关闭背包面板。
- **新增菜单**。业务面板的显示和关闭由各自领域维护。在 [SimPanelManager](../Source/BeimingSim/UI/Management/SimPanelManager.cpp) 注册快捷键、查询打开状态并处理互斥和 ESC。在开关状态实际改变后调用 `USimPanelManager::NotifyPanelChanged`，按钮和快捷键共用同一条通知路径。人物与自由相机通过 HasInteractivePanel 读取缓存，无需每帧查找管理器。
- **修改底层仿真**。先区分项目层的操控和生成逻辑与 Plugins/AirSim 中的飞控、车辆物理。修改 AirLib 后需要单独重编静态库，见 [AirLib 构建说明](../README.md)。

## 面板状态和输入

- [SimPanelPolicy](../Source/BeimingSim/UI/Management/SimPanelPolicy.h) 定义互斥和输入规则。切换（Tab）、镜头（V）、环境（O）、挂载（B）均从右侧滑出，同一时间只能打开一个。切换菜单关闭时连带收起设备设置和背包，独立画中画小窗不参与互斥。
- SimPanelManager 负责主菜单覆盖层、工具栏与面板联动。连续关闭多个面板时，只在最外层通知结束后查询实际状态。PlayerController 根据当前操控对象应用输入模式，切换视角或操控目标时通过 `RefreshPanelInput()` 重新应用。
- 主菜单渐隐开始时恢复操控，动画结束后才允许工具栏重新显示。自动化测试 `BeimingSim.UI.PanelPolicy` 覆盖互斥和输入规则，实际焦点及动画按下方清单验证。

## 环境面板

首次按 O 或点击工具栏环境按钮时，SimPanelManager 调用 [SimEnvironmentWidget::CreatePanel](../Source/BeimingSim/World/Environment/UI/SimEnvironmentWidget.cpp)，随后复用同一个面板。每次打开都回读天气和暂停状态，风速保留上次输入。环境面板不读取或写入 settings.json。

[SimEnvironmentController](../Source/BeimingSim/World/Environment/SimEnvironmentController.cpp) 统一访问 AirSim。SimMode 的静态指针可能早于物理世界就绪，访问前检查它属于当前世界且已完成 BeginPlay。自动化测试 `BeimingSim.UI.EnvironmentPanel` 在编辑器世界验证面板可以独立开关。

## 仿真工具栏

左上角菜单按钮复用 Esc 的 HandleEscape 回调，图标为 `/Game/UI/HUD/Icons/T_Icon_Menu`。右上角保留以下四个入口。

本地仿真控制器在 BeginPlay 调用 SimPanelManager::ShowToolbar。镜头、挂载、环境、切换与 V、B、O、Tab 共用回调。人物操控时按住 Alt 显示光标。工具栏放在业务面板下层，空白区域不拦截鼠标。

将透明方形 PNG 通过 UE 导入 `/Game/UI/HUD/Icons`，纹理依次命名为 `T_Icon_Camera`、`T_Icon_Payload`、`T_Icon_Environment`、`T_Icon_Switch`。重新进入仿真关卡后，有纹理的按钮显示图标，缺图时显示中文名称。快捷键始终保留。此目录已加入打包配置。

## Tab 切换菜单

- **修改已有类别的条目**。在 [ControlTargetSwitcher](../Source/BeimingSim/Switch/ControlTargetSwitcher.cpp) 的 CreateWidgetInternal 中按业务数组的顺序传入条目。TargetPreviewService::BuildEntries 匹配截图及可选机型信息。SetEntries 会清除旧行并重新绑定事件，刷新后如顺序变化，应按当前目标重新调用 HighlightEntry。
- **新增类别**。在 Core/Types/ControlTypes.h 的 EControlCategory 末尾追加枚举，并在 [ControlTargetSwitchWidget](../Source/BeimingSim/Switch/UI/ControlTargetSwitchWidget.cpp) 的 TargetTabs 同位置配置标题、容器名、默认说明和行尾按钮。再接入数据来源、HandleEntryClicked 分发与业务委托。页签仅切换展示，操控权交接仍由业务层处理。
- **调整提示框**。[ControlTargetTooltipWidget](../Source/BeimingSim/Switch/UI/ControlTargetTooltipWidget.cpp) 负责图片、描述和参数行。菜单根据悬停行确定位置并限制纵向边界。当前地图不可再次加载，当前无人机仍允许点击接管。

UE 自动化测试 [BeimingSim.Switch.Menu](../Source/BeimingSim/Switch/Tests/ControlTargetSwitchTests.cpp) 直接创建 UMG 控件并触发行事件。实际关卡中还应检查多分辨率下的悬停位置、页签滚动和收起后的键盘焦点。

## 配置编辑与保存

1. [SimSettingsEditSession](../Source/BeimingSim/Config/Services/SimSettingsEditSession.h) 按当前配置文件维护条目编辑和待新增设备。切换到另一份配置后两类暂存一起清空。取消待新增设备只修改暂存，确认删除已有设备仍立即写盘。
2. [SimSettingsSaveService](../Source/BeimingSim/Config/Services/SimSettingsSaveService.cpp) 读取一次当前文件，在独立 JSON 草稿上应用参数和设备。数值输入、条目定位或设备重名检查失败时丢弃草稿，保留暂存供修正。
3. [SimSettingsRepository](../Source/BeimingSim/Config/Data/SimSettingsRepository.cpp) 校验序列化结果，在目标目录写入 UTF-8 临时文件。Windows 下通过同卷替换提交，成功后才同步 AirLib Settings。此流程没有跨进程版本锁，编辑期间应避免其它程序同时写同一文件。
4. SimConfigManager::SaveEdits 在落盘后清空暂存，统一调用一次 ApplySavedSettingsHot。热应用失败会尝试重建 SimMode。若无法发起重建，面板提示配置已保存，避免把已写入的设备当作待新增项重试。
5. ControlTargetSwitcher 打开设置时传入弱绑定回调。配置热生效成功后，回调同步关联机型的外观与菜单高亮。即时删除设备也会触发该回调，设置面板保持打开。
6. 用户保存成功且没有运行时错误时，SimSettingsWidget 通知 SimPanelManager 一起关闭设置和切换菜单。单独关闭设置时保留切换菜单。Config 不需要查找切换器。

在 UE 自动化面板搜索 `BeimingSim.Config` 可运行 [配置测试](../Source/BeimingSim/Config/Tests/SimSettingsSaveTests.cpp)。测试使用内存草稿和 Saved 目录下的临时文件。实际机型的热应用、重建及相机刷新需在仿真关卡验证。

## 面板交互回归清单

| 操作 | 预期结果 |
|---|---|
| 人物操控时打开 O，再开 Tab，关闭 Tab | Tab 打开时环境面板收起，关闭 Tab 后恢复人物视角 |
| Tab 打开背包或设备设置后按 V | Tab 及其子面板收起，镜头列表展开 |
| 操控无人机时从 Tab 或 V 按 B | 原菜单收起，挂载面板显示当前无人机的两个挂架 |
| 挂载时按 B 或 Esc | 收起挂载面板，恢复操控 |
| 挂载时按 Tab、V 或 O | 挂载面板收起，对应菜单打开 |
| 操控人物或车辆时按 B | 提示先切换至无人机，不修改挂架 |
| 打开监控小窗后按 Tab | 镜头列表收起，监控小窗继续显示 |
| 先开 V 再按 O，连续分两次按 ESC | O 替换 V，第一次 ESC 关闭 O，第二次打开主菜单 |
| 主菜单打开时按 Tab、O、V、B 或 F9 | 不在主菜单下方打开面板或切换视角 |
| 人物按住 Alt 时关闭菜单，再松开 Alt | 松开前仍显示光标，松开后恢复人物输入 |
| 自由相机右键拖动时打开面板 | 停止转动，关闭面板后可重新右键拖动 |

## 目录调整后的验证

1. 搜索旧 include 路径，检查移动后的源文件和头文件是否都被 Git 识别。若 IDE 仍显示旧目录，重新生成工程文件。
2. 构建 BeimingSimEditor 的 Development / Win64 目标。
3. 在编辑器中从主菜单进入仿真，依次切换人物、车辆、无人机，检查相机和输入恢复。重复打开和关闭不同人物的背包，检查预览图与人物是否对应、缺图时能否正常显示。再验证地图切换、机型配置切换及天气调整。
