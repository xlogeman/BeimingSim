# BeimingSim

基于 Unreal Engine 5.8 与 AirSim 的仿真项目。

## 环境要求

- Windows 10/11
- Unreal Engine 5.8
- Visual Studio 2022（含"使用 C++ 的游戏开发"工作负载）
- [Git](https://git-scm.com/) 与 [Git LFS](https://git-lfs.com/)

## 克隆仓库

本仓库使用 Git LFS 存储二进制资产，克隆前请先安装并初始化 LFS：

```powershell
git lfs install
git clone https://github.com/<你的用户名>/BeimingSim.git
```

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

## 关于 AirSim 插件

`Plugins/AirSim/` 基于 [Cosys-AirSim](https://github.com/Cosys-Lab/Cosys-AirSim)（AirSim 的 Cosys-Lab 分支，v3.5.0）
并做了本地补丁（源码内搜索 "BEIMING patch"），**修改会直接提交在本仓库，请勿直接用原版覆盖**。
补丁内容：UE 5.8 兼容与功能增强（相机 `Enabled:false`、机型热切换重建 SimMode、
同名 Actor 冲突加后缀、F10 天气菜单移除、`AnnotationComponent` 兼容、`SimHUD` 控制台变量优先级等）。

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
