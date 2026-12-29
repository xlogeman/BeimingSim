# AirSim 插件补丁登记表（BEIMING patch）

本插件基于 Cosys-AirSim v3.5.0，所有本地改动以 `BEIMING` 注释标记。
**本文件是全部补丁点的登记表与维护规则**——同步上游版本时按此表逐项迁移，
新人接手时按此表理解插件结构。

- 统计：46 个文件、约 214 处标记（登记快照 2026-12-23，行号会随改动漂移，以注释文本为准）
- 搜索命令：`grep -rn "BEIMING" Plugins/AirSim/Source`
- 游戏模块（`Source/BeimingSim/`）的自有代码不在此表范围内，该模块整体是自有的

## 维护规则

1. **分层原则**：上游原版文件只做"最小侵入插入点"（一行调用、一个 override 声明、一段带标记的逻辑块）；
   自有功能的新逻辑放独立文件（现有先例：`SimMode/BeimingCombinedRpcLibServer.*`、`PayloadSlots.h`），
   不在上游文件里新增整段功能。
2. **命名**：自有代码一律带 `BEIMING` 注释标记；自有文件名以 `Beiming` 开头。
3. **AirLib 约束**：`AirLib/` 是预编译静态库（UBT 不会重编它），改动仅限
   协议声明（Base 虚函数、RPC bind/stub），逻辑下沉到 AirSim 模块。
   改了 AirLib 后必须重编（见项目 README「修改 AirLib 源码后必须重编 AirLib.lib」）。
4. **新协议 checklist**：
   ① 上游文件 `WorldSimApiBase.hpp` 加虚函数（默认实现抛 logic_error）
   → ② `Beiming/BeimingRpc.cpp` 加 `server.bind`（统一入口，不再进上游文件）
   → ③ `RpcLibClientBase.hpp/.cpp` 加客户端 stub
   → ④ UE 侧实现（`WorldSimApi.*` 或未来 Beiming/ 域文件，游戏线程操作用
   `RunCommandOnGameThread` + out-flag，异常只在 RPC 线程抛）
   → ⑤ AirLib 三步重编 + UBT
   → ⑥ 本文件登记 + 更新行号快照。

## 补丁点分布（按功能域）

### 1. 机型热切换 / SimMode 运行时重建

机型热切换（Tab 菜单）、配置面板保存后的原地重建 SimMode（重读 settings、
重启 API server、传送载具回起飞点）。最重的一块，牵动线程安全。

| 文件 | 位置 | 内容 |
|---|---|---|
| `SimMode/SimModeBase.cpp/.h` | 24 处 | 初始位姿记录/恢复、按 Tag 清理世界级 Actor（灯/信标）、重建完成事件广播、waitForPhysicsDrain、settings 生效文件名 |
| `SimHUD/SimHUD.cpp/.h` | 28 处 | ActiveSettingsFileName 机制、RecreateSimMode 防重入、按生效文件名查 settings 路径、F10 菜单移除 |
| `PawnSimApi.cpp/.h` | 25 处 | refreshCamerasAndLightsFromSettings、相机/灯光热刷新、api_provider_ 关停窗口期防护 |
| `Vehicles/Multirotor/MultirotorPawnSimApi.*` | 6 处 | swapAirframe 热换装、installVehicleSetting（跨模块 AirSimSettings 单例）、传感器热插拔 |
| `Vehicles/Multirotor/SimModeWorldMultiRotor.cpp` | 7 处 | 混合载具、按 settings 重建传感器 |
| `UnrealImageCapture.*` / `PIPCamera.*` | 15 处 | 热换装销毁相机 vs RPC 取图的互斥锁（CameraAccessMutex）、相机失活请求回占位错误 |
| `AirBlueprintLib.h` | 2 处 | InputMapping 纯 append 语义防重复追加（重建多次） |
| `FlyingPawn.cpp` | 2 处 | 蓝图相机子组件可删除的容错；`initializeForBeginPlay` 调用 `InitializeSlots` 为无标记新增 |

### 2. RPC server 异步安全关停

同步关停 RPC server 在客户端在线时存在竞态崩溃/死锁，整个关停序列移交辅助线程。

| 文件 | 位置 | 内容 |
|---|---|---|
| `AirLib/src/api/RpcLibServerBase.cpp/.hpp` | 10 处 | stopAndDestroyAsync（pimpl 移交辅助线程、绝不 close_sessions、worker join） |
| `AirLib/deps/rpclib/.../async_writer.h` | 3 处 | 已关闭 socket 上 async_write 的异常防护 |
| `SimMode/BeimingCombinedRpcLibServer.*` | 自有文件 | 混合载具的合并 RPC server |
| `AirLib/include/api/ApiServerBase.hpp` | 1 处 | 异步关停接口 |

### 3. 混合载具（多旋翼 SimMode 下同时跑无人机与车）

| 文件 | 位置 | 内容 |
|---|---|---|
| `Vehicles/Car/CarPawn.*` | 9 处 | 第三人称追尾视角、轴绑定挂 PlayerController、DefaultCar 蓝图默认 |
| `SimMode/SimModeBase.*` / `SimModeWorldBase.cpp` | 5 处 | 混合载具生成与遍历支持 |
| `AirSimCameraDirector.*` | 4 处 | 追拍方位设置、相机平滑 |

### 4. 传感器（自研碰撞射线雷达 + 物理修正）

| 文件 | 位置 | 内容 |
|---|---|---|
| `UnrealSensors/UnrealRaycastLidarSensor.*` | 自研 | SensorType 12，UE SceneQuery 射线路线雷达（AIRSIM_API 导出） |
| `UnrealSensors/UnrealGPULidarSensor.*` | 3 处 | GPULidar 时间戳/LidarCamera 生命周期修正 |
| `AirLib/include/sensors/...`（lidar/imu/SensorCollection 等） | 10 处 | RaycastLidar 参数链路、IMU 安装位置换算（X/Y/Z 米，FRD）、传感器热插拔 getByType |
| `AirLib/include/common/AirSimSettings.hpp` | 8 处 | PhysicsParams 解析、settings 未加载防护、IMU 安装位读取 |
| `AirLib/include/vehicles/multirotor/...`（MultiRotorParams/PhysicsBody/RotorActuator/MavLinkMultirotorApi） | 7 处 | coax 机型反扭矩沿堆叠轴、热换装 setupFrame 语义、PX4 actuator 换算注记 |
| `AirLib/include/common/DelayLine.hpp` | 1 处 | 物理线程/游戏线程并发访问防护 |
| `AirLib/include/physics/PhysicsBody.hpp` | 1 处 | 配套 reset 防护 |

### 5. 相机系统

| 文件 | 位置 | 内容 |
|---|---|---|
| `PIPCamera.*` | 9 处 | settings `Enabled:false` 禁用相机（隐藏 + 不注册） |
| `SimHUD/SimHUD.*`（§1 重叠） | — | 相机复用/FOV 重置 |
| `WorldSimApi.*`（§6 重叠） | — | getCameraChecked 带校验查找 |

### 6. 外设挂载与自有 RPC 协议（最新，试点域）

**绑定收拢**：BEIMING 自有 World 级协议的 `server.bind` 已从上游
`RpcLibServerBase.cpp` 收拢到统一入口——`Source/Beiming/BeimingRpc.cpp`（UE 侧
自有文件），上游文件内只留一行分发（`BeimingRpcBinder.hpp` 注册槽，
`FAirSim::StartupModule` 时装入）。**新协议的 bind 一律写在 BeimingRpc.cpp**，
不再进上游文件。rpclib 头在 UBT 中须按 BeimingCombinedRpcLibServer.cpp 的
宏包裹手法引入。自研碰撞射线雷达等 Vehicle 级协议 bind（走 getVehicleApi +
RaycastLidarData 适配器）暂留原地，待 rpclib 升级后再收拢。

| 文件 | 位置 | 内容 |
|---|---|---|
| `Beiming/BeimingRpc.h/.cpp` | 自有文件 | 自有 World 级协议绑定收拢入口（当前 10 条：机型同步 2 条 + 外设挂载 4 条 + 外设能力 4 条） |
| `Beiming/BeimingPayload.h/.cpp` | 自有文件 | 外设挂载/卸下/分离/状态共享核心（`UnmountSlot`/`DetachSlot`/`MountOneSlot`/`BuildSlotStatusJson`，AIRSIM_API 导出）：语义三分——卸下=外设从场景消失（游戏侧 UI）、分离=生成独立落体实体（开物理、继承速度、永久保留，仅外部 RPC simDetachPayload）、装入=全新生成不回收旧实体；槽位组件恒挂接机体只切网格体，相对变换由 DroneAppearanceApplier 按当前机型蓝图同步（装入传 Identity 沿用当前变换，无跨机型缓存）；WorldSimApi 的分离与查询共用此实现；`MountOneSlot`（按传入相对变换复位 + 装入网格体 + 按真源表恢复质量）供 mountPayload 协议与游戏侧 DronePayloadService 复用 |
| `AirLib/include/api/BeimingRpcBinder.hpp` | 自有文件 | 绑定器注册槽声明（AirLib 侧只加声明） |
| `Beiming/BeimingRpc.cpp`、`AirLib/include/api/RpcLibClientBase.hpp` | 分离接口 | 服务端与 C++ 客户端只使用 `simDetachPayload` 和 `simDetachAllPayloads`。 |
| `Payload/Registry/PayloadSlots.h` | 自有文件 | 挂架名单。旧路径 PayloadSlots.h 保留为转发头。 |
| `Payload/Runtime/PayloadRuntimeState.h/.cpp` | 自有文件 | 每个挂架组件独立持有临时运行状态。装入、换装和机型切换重建，清空时移除。`FindBySlot` 仅读取现有实例，游戏侧与 RPC 通过 `GetSlotSnapshots` 共用状态快照。快照见 `Payload/Runtime/PayloadSlotSnapshot.h/.cpp`，测试位于 `Payload/Tests/`。 |
| `Payload/Registry/PayloadDeviceDefinition.h`、`Payload/Registry/PayloadDeviceCatalog.h/.cpp` | 自有文件 | 设备定义、模型资产路径、目录遍历和行为工厂。自有 RPC `simGetPayloadStatus(vehicle_name)` 仍返回 JSON 字符串，保留原字段。每个槽位增加 `type`（light/gun/bomb/test）、`device_id`（稳定型号 ID，左右同型号可相同）、`display_name`（UTF-8）。空挂为 none，已挂未登记为 unknown，二者的 ID 和名称都为空串。旧服务端缺字段时按 mounted 区分 unknown 和 none。序列化使用 UE Json 模块。 |
| `Payload/Core/PayloadTypes.h`、`Payload/Core/PayloadCapabilities.h` | 自有文件 | 通用值、工作状态、错误码及设备能力定义。 |
| `Payload/Core/PayloadDeviceBase.h/.cpp` | 自有文件 | 挂载外设能力基类：OnMounted 注册属性/动作，SetProperties 整批校验（支持 SetPropertyValidator 检查候选状态）、ExecuteAction 必填参数、Publish 只读遥测，能力描述可序列化 |
| `Payload/PayloadProtocol.h/.cpp` | 自有文件 | 外设能力 RPC 分发（simGetPayloadCapabilities/simGetPayloadProperties/simSetPayloadProperties/simExecutePayloadAction），JSON v1 协议见 `Docs/PayloadProtocol.md`；WorldSimApi 在游戏线程转调，按实例 ID 查找且不复活失效实例 |
| `WorldSimApi.*` | 9 处 | getVehicleConfig/resetCameraToSettings（机型同步）、getPayloadStatus/detachPayload/detachAllPayloads/mountPayload（查询/分离/全部分离/挂载）；能力协议 4 个方法为无标记新增（走 PayloadProtocol） |
| `AirLib/include/api/WorldSimApiBase.hpp` | 4 处 | 上述协议的虚函数声明；能力协议 4 个虚函数为无标记新增（默认实现抛 not supported） |
| `AirLib/src/api/RpcLibServerBase.cpp` | 1 处 | 一行分发 `beiming_rpc_binder(...)` |
| `AirLib/src/api/RpcLibClientBase.*` | 5 处 | 客户端 stub（含 simMountPayload）；能力协议 4 个 stub 为无标记新增 |
| `AirSim.cpp` | 1 处 | StartupModule 调 RegisterRpcBinder |

### 7. 天气 / UI 清理

| 文件 | 位置 | 内容 |
|---|---|---|
| `Weather/WeatherLib.*` | 5 处 | 天气 Actor 按 Tag 清理防重建残留 |
| `SimHUD/SimHUD.cpp` | §1 重叠 | F10 天气菜单移除（由项目内 O 键配置面板取代） |
| `Annotation/AnnotationComponent.cpp` | 1 处 | 兼容性修正 |

### 8. 其他稳定性修正（杂项）

| 文件 | 位置 | 内容 |
|---|---|---|
| `AirLib/deps/rpclib/.../async_writer.h`（§2 重叠） | — | 异常不逃逸 |
| `Vehicles/Multirotor/SimModeWorldMultiRotor.cpp` | §3 重叠 | 同名 Actor 已存在加后缀（重建后旧信标残留），不再 fatal |
| `UnrealImageCapture.cpp` | §1 重叠 | 关停窗口期取图防护 |
| `AirLib/include/common/common_utils/MinWinDefines.hpp` | 1 处 | 移除 `#define NOMSG`：unity 编译时该宏泄漏，导致后续包含的 oleidl.h/ole2.h/ocidl.h 缺 `MSG` 类型报 `LPMSG` 语法错（仅头文件裁剪面，无 ABI 影响，无需重编 AirLib.lib） |

## 同步上游版本的流程

1. `grep -rn "BEIMING" Plugins/AirSim/Source > old_patches.txt` 存底；
2. 覆盖/合并上游新代码；
3. 按本表逐域迁移补丁（表内每个条目都要确认"已迁移"或"上游已等价实现"）；
4. 重新 grep 比对 `old_patches.txt`，数量与文本对得上才算迁移完；
5. AirLib 三步重编 + 全量编译 + 按域手工回归（热切换、取图、投弹、传感器开关）。
