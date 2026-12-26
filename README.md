# BeimingSim

基于 Unreal Engine 5.8 与 AirSim 的仿真项目。

## 环境要求

- Windows 10/11
- Unreal Engine 5.8
- Visual Studio 2022（含"使用 C++ 的游戏开发"工作负载）
- [Git](https://git-scm.com/) 与 [Git LFS](https://git-lfs.com/)

## 打开与编译

1. 将 `Content/` 同步到项目根目录（游戏资产不入库，体积过大，需另行同步）
2. 双击 `BeimingSim.uproject` 打开，首次会提示编译，选择"是"；
   或右键 `BeimingSim.uproject` → Generate Visual Studio project files，
   然后在 VS 中打开 `BeimingSim.sln`，选择 **Development Editor / Win64** 构建
3. 中间产物（`Binaries/`、`Intermediate/`、`DerivedDataCache/` 等）会自动生成，首次打开耗时较长属正常现象

## 目录结构

```
BeimingSim/
├── BeimingSim.uproject    # 项目入口
├── Source/                # 游戏 C++ 源码
│   ├── BeimingSim.Target.cs
│   ├── BeimingSimEditor.Target.cs
│   └── BeimingSim/        # 游戏 C++ 模块（按功能划分目录）
│       ├── BeimingSim.h/.cpp          # 模块入口
│       ├── Core/                      # 框架层：GameMode、PlayerController（F9 视角切换）
│       ├── Camera/                    # 自由飞行观察相机（FreeFlyCameraPawn）+ 画中画相机系统
│       ├── Drone/                     # 机型热切换：Tab 侧滑菜单 + 外观替换
│       ├── Switch/                    # 操控目标切换：载具/角色切换 UI 与服务
│       ├── Character/                 # 第三人称角色：背包 UI、资源预热
│       ├── Config/                    # 仿真设置系统：设备/参数管理 UI 与服务
│       └── Walker/                    # 行人巡逻 NPC：WalkerNPC / AIController / Waypoint
├── Config/                # 项目配置
├── Content/               # 游戏资产（不入库，另行同步）
└── Plugins/
    └── AirSim/            # 基于 Cosys-AirSim 修改的插件（源码已入库）
```

## 项目功能概览

- **自由飞行观察视角**：按 `F9` 在载具操控与自由相机（编辑器视口风格）之间切换，
  退出时自动恢复进入前的相机视角；WASD 平移、右键拖视角、Shift 加速、滚轮调速。
- **机型热切换**：按 `Tab` 呼出侧滑菜单，运行时整体替换无人机外观（机身 + 桨叶），
  飞控/物理/API 不受影响；自动扫描 `/Game/UAV` 下所有 `AFlyingPawn` 子类蓝图，新增机型零代码。
- **操控目标切换**：在无人机、角色等多个操控目标之间切换控制权，带缩略图预览与切换 UI。
- **仿真设置系统**：运行时管理仿真设备与参数配置，含环境控制（天气等）与设置 UI。
- **行人巡逻 NPC**：放置 `WalkerNPC` 即自动巡逻，支持两点往返 / 多点顺序 / 随机游走三种模式，
  有 NavMesh 时自动寻路绕障，无则退化为直线移动。
- **仿真核心**：Cosys-AirSim 多旋翼仿真，支持 settings.json 配置 `PhysicsParams` 物理参数、
  GPULidar 传感器、ArUco 标记识别等。

## 无人机外设资产

外设统一放在 `Content/Payload/`，随 Content 单独同步。通用资源放在 `Common/`，其他模型按类别和设备名分目录，例如 `Lighting/Flashlight/`、`Gun/Ak47/` 和 `Bomb/Boy/`。模型、材质和贴图分别使用 `_Mesh`、`_Mat` 和 `_Texture` 后缀。

挂载面板的可选清单在 `Plugins/AirSim/Source/Payload/PayloadDeviceCatalog.h` 中登记。外部客户端调用 `simMountPayload` 时使用 UE 对象路径，测试载荷为 `/Game/Payload/Common/default.default`。

UE 面板的“卸下”（Unmount）会清空挂架并移除场景中的设备。“分离”（Detach）会清空挂架并在场景中保留独立物体。单个分离用 `simDetachPayload(vehicle_name, socket_name)`，返回布尔值。全部分离用 `simDetachAllPayloads(vehicle_name)`，返回实际分离数量。旧 RPC 名称 `simDropPayload`、`simDropAllPayloads` 仍可调用。升级时先更新 UE 服务端，再更新 flylab 地面站。

`simGetPayloadStatus` 返回的每个槽位中，`device_id` 表示型号，`instance_id` 表示一次安装（32 位十六进制字符串）。左右同型号拥有不同实例 ID，重复查询不变，重新装入同型号或切换机型后重建。空挂时 ID 为空串。

`state` 取值为 `none`（空挂）、`idle`（已安装，初始待机）、`active`（工作中）或 `fault`（故障）。旧服务端没有该字段时，flylab 对已安装设备使用 `unknown`。设备实现仅在游戏线程更新状态，状态查询不启动设备。

## 关于 AirSim 插件

`Plugins/AirSim/` 基于 [Cosys-AirSim](https://github.com/Cosys-Lab/Cosys-AirSim)（AirSim 的 Cosys-Lab 分支，v3.5.0）
并做了本地补丁（源码内搜索 "BEIMING patch"），**修改会直接提交在本仓库，请勿直接用原版覆盖**。
补丁内容：UE 5.8 兼容与功能增强（相机 `Enabled:false`、机型热切换重建 SimMode、
同名 Actor 冲突加后缀、F10 天气菜单移除、`AnnotationComponent` 兼容、`SimHUD` 控制台变量优先级等）。
**全部补丁点的登记表与维护规则见 `Plugins/AirSim/PATCHES.md`**（新增补丁/协议须同步登记）。

## 修改 AirLib 源码后必须重编 AirLib.lib

`Plugins/AirSim/Source/AirLib/` 是**预编译静态库**（`lib/x64/Debug|Release/AirLib.lib`，
`AirSim.Build.cs` 按 Target 配置选用），UE 的编译（UBT）**不会重编它**——
直接在 VS 里编 BeimingSim 会显示 `Target is up to date, 0 actions`，
改动看似生效实则二进制里还是旧代码（典型症状：改了代码但崩溃/行为原样复现）。

改动 `Source/AirLib/` 下任何源码/头文件后，按顺序执行（PowerShell）：

```powershell
cd D:\A_Code\MyProject\BeimingSim

# 1. 重编 AirLib 库（改头文件导致类布局变化时必须用 /t:Rebuild 全量）
& "D:\VisualStudio\MSBuild\Current\Bin\MSBuild.exe" `
    "Plugins\AirSim\Source\AirLib\AirLib.vcxproj" `
    /t:Rebuild /p:Configuration=Release /p:Platform=x64 /m

# 2. 删 AirSim 模块中间产物（改了 AirLib 头文件时必须，防新旧混链接）
Remove-Item -Recurse -Force Intermediate\Build\Win64\UnrealEditor\*\Development\AirSim

# 3. 再正常编译 UE（VS 里构建，或命令行）
dotnet "D:\UE_5.8\Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.dll" `
    BeimingSimEditor Win64 Development -Project="$PWD\BeimingSim.uproject" -WaitMutex
```

- MSBuild 的 Debug/Release 与 UE Target 对应：`Debug` 配置用 Debug lib，其余用 Release lib
- MSBuild 增量判断偶尔失灵（源码变了却跳过），怀疑没生效就核对
  `lib\x64\Release\AirLib.lib` 的修改时间，或直接 `/t:Rebuild`
- 只改 UE 模块源码（`Source/AirSim/`、`Source/BeimingSim/`）则无需此流程，正常编译即可

## 打包版黑屏/画面异常排查（本地缓存重置）

症状：打包版地面站取图全黑/全零像素（尺寸正确、RPC 正常），但编辑器（含 `-game` 模式）一切正常；
且回退到任何旧提交重打包都复现、日志无任何报错。
这说明坏的不是代码，而是本地打包环境的持久化缓存——cook 产物复用了被污染的缓存，
编辑器不依赖这批缓存所以不受影响。2026-12-25 曾发生过一次（根因：项目 DerivedDataCache 或
打包目录 Saved 中 2026-12-24 后被污染的持久化状态）。

处理办法：删除以下三处后重新打包（按顺序，代价从低到高）：

```powershell
cd D:\A_Code\MyProject\BeimingSim

# 1. 打包目录累积的运行时配置（重建快，几乎无代价）
Remove-Item -Recurse -Force Windows\BeimingSim\Saved

# 2. 上次打包的中间产物（重建快）
Remove-Item -Recurse -Force Saved\StagedBuilds

# 3. 项目 cook 缓存（删了下次全量 cook 明显变慢，属正常，只在疑难时删）
Remove-Item -Recurse -Force DerivedDataCache
```

然后正常打包（RunUAT BuildCookRun）。三处都不需要每次打包都删——只在出现上述症状时作为
重置手段使用；如果删 1、2 后恢复正常就停手，不必删 DDC。
