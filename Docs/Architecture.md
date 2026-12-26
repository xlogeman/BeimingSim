# BeimingSim 源码架构指南

以下路径相对于 [Source/BeimingSim](../Source/BeimingSim/)。这些目录属于同一个 UE 运行时模块，移动服务时沿用原类名和模块名。

## 从哪里开始读

[DefaultEngine.ini](../Config/DefaultEngine.ini) 将启动地图设为 MainMenu。进入使用仿真 GameMode 的关卡后，[BeimingSimGameMode](../Source/BeimingSim/Core/BeimingSimGameMode.cpp) 在 BeginPlay 创建操控目标切换器、配置管理器和画中画管理器。排查快捷键时先查看 PlayerController，再看相应管理器的绑定。

| 目录 | 负责的功能 | 主要入口 |
|---|---|---|
| Core | 仿真初始化、全局输入和视角切换 | BeimingSimGameMode、BeimingSimPlayerController |
| Switch | 发现目标、展示菜单、协调操控权交接 | ControlTargetSwitcher、Services/SwitchTargetDiscovery |
| Character | 角色生成、资产预热、人物操作和背包 | Services/CharacterSpawnService、BeimingCharacter |
| Car | 车辆配置注入、查找和生成 | Services/VehicleSpawnService |
| Drone | 机型切换、外观替换、挂载与分离 | Services/DroneAirframeHotSwap、Services/DronePayloadService |
| Config | 仿真配置文件切换、设备和参数读写、配置界面 | Services/SettingsFileSwitcher、SimConfigManager、Data/ |
| World | 地图切换、运行时环境控制 | Services/MapSwitchService、Environment/SimEnvironmentController |
| Camera | 自由相机、视角恢复与画中画 | FreeFlyCameraPawn、Services/CameraViewService、PiP/ |
| Walker | NPC 巡逻与寻路 | WalkerNPC、WalkerAIController |
| UI | 主菜单、通用样式与重建提示 | MainMenu/、Common/ |

## 常见改动

- **车辆生成异常**。从 ControlTargetSwitcher 的 SwitchToVehicle 跟到 VehicleSpawnService。先检查车辆配置注入，再检查查找或生成结果。接管与视角恢复仍在 PossessVehicle 中协调。
- **修改仿真配置**。界面暂存和批量保存入口在 Config/UI/SimSettingsWidget。SimConfigManager 调用 Config/Data 下的服务读写配置。环境参数的实际应用在 World/Environment。项目根目录的 Config 保存 UE 工程配置，与这里的 C++ 目录用途不同。
- **新增菜单**。业务面板放在各自领域的 UI 目录。当前 ESC 由 PlayerController、ControlTargetSwitcher、SimConfigManager 和 CameraPiPManager 分别处理，修改时检查关闭顺序、焦点和鼠标恢复。
- **修改底层仿真**。先区分项目层的操控和生成逻辑与 Plugins/AirSim 中的飞控、车辆物理。修改 AirLib 后需要单独重编静态库，见 [AirLib 构建说明](../README.md)。

## 目录调整后的验证

1. 搜索旧 include 路径，检查移动后的源文件和头文件是否都被 Git 识别。若 IDE 仍显示旧目录，重新生成工程文件。
2. 构建 BeimingSimEditor 的 Development / Win64 目标。
3. 在编辑器中从主菜单进入仿真，依次切换人物、车辆、无人机，检查相机和输入恢复。再验证地图切换、机型配置切换及天气调整。
