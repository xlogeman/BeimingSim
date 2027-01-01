# 外设接入规范（BeimingSim 与 flylab）

适用于载荷 RPC v1。以手电筒为参考，新增普通设备时优先复用现有槽位、实例管理、RPC 和 Python SDK。协议字段和错误码以 BeimingSim 的 `Docs/PayloadProtocol.md` 为准。

本规范在 BeimingSim 的 `Docs/PayloadIntegration.md` 和 flylab 的 `docs/PayloadIntegration.md` 各存一份。修改公共约定时同步两份，并核对两端实现。

## 1. 先确定需要接入哪些部分

| 设备需求 | BeimingSim | flylab |
|---|---|---|
| 仅挂载和分离模型 | 登记资产，可省略行为工厂 | 使用默认面板，无属性订阅 |
| 仅展示工作状态 | 设备通过 `SetWorkState` 更新状态 | 按需注册面板，在 `update_status` 读取槽位 |
| 低频只读数据 | 注册只读属性，设备通过 `Publish` 更新 | 开启属性订阅，按需添加展示控件 |
| 可调参数，例如灯光亮度 | 注册属性并将已提交值应用到组件 | 开启属性订阅，注册专属面板 |
| 一次性动作，例如拍照 | 注册动作及参数校验 | SDK 与地面站均已支持，动作按钮经通用通道请求，service 一次性线程执行 |

属性写入按实例和字段合并，适用于“最后一个值生效”的设置。每次都要执行的操作使用动作接口，超时后先核实结果，避免重复执行。当前地面站正常轮询间隔为 1 秒，写入会提前唤醒查询；动作收尾后 1.5 秒内自动切换约 0.1s 的快速轮询，枪械连射期间（设备 `state` 为 `active`）同样快速轮询，让弹药遥测接近实时，结束后回落正常周期。视频和高频遥测应单独设计传输与刷新机制。

## 2. 约定身份与数据

| 标识 | 用途 | 手电筒示例 |
|---|---|---|
| `device_id` | 稳定型号，匹配专属面板和订阅 | `flashlight` |
| `type` | 多个型号共享的类别 | `light` |
| `instance_id` | 本次安装的实例，寻址能力、属性和动作 | 从槽位查询获取，左右灯各有一个 |
| `name` | 槽位名，用于分离 | `socket_left` |
| `asset_path` | UE 目录中的挂载资产路径 | `/Game/Payload/Lighting/Flashlight/Flashlight_Mesh.Flashlight_Mesh` |

显示名、槽位名和型号都不能代替实例 ID 写属性。换装、分离或重建后重新查询槽位。遇到 `STALE_INSTANCE` 时丢弃旧请求，不向新实例重放。分离接口按槽位寻址，和属性操作分开处理。

枪械类别 `gun` 对应 `UPayloadGunDevice` 和 `GunPanel`。类别公共行为包含无参动作 `fire`/`fire_stop`/`reload`、只读属性 `ammo`（0..弹容，AK-47 为 30）与可写属性 `fire_mode`（`single` 单发 / `burst` 连发 / `hold` 全自动（按住连射），默认 `single`，白名单外取值或类型错误返回 `INVALID_PARAMETER`）。型号差异（弹容、射速 `SecondsPerRound`、点射弹数 `BurstRounds`）在子类覆盖 `GunProfile` 写死，型号 `ak47` 由 `CreateAk47` 创建 `UPayloadAk47Device` ，仅覆盖 `GunProfile` 声明型号参数，动作处理和遥测由枪械基类实现。地面站优先匹配 `Ak47Panel`。

`fire` 的行为随模式变化：单发同步打一发；burst 按射速打 `BurstRounds` 发后自停；hold 持续连射直到 `fire_stop` 或空仓。连射中重复 `fire` 返回 `DEVICE_BUSY`；`fire_stop` 幂等，未射击时调用无害。连射中换弹或切换模式先静默停射再执行；分离视为松开扳机，同样停射。地面站按类别订阅 `ammo` 遥测并显示弹药，模式按钮点击循环切换、以属性回读为准，开火按钮单发/burst 点击触发、hold 按下触发并在松开时发 `fire_stop`；空仓时本地禁用开火，绕过 UI 的请求由服务端以 `DEVICE_BUSY` 拒绝。未声明 `fire_mode` 的旧服务端隐藏模式按钮。

通用灯具只提供开关和亮度，分别由 `SwitchAccess` 和 `Intensity.Access` 控制。默认 `Writable` 可写，`ReadOnly` 只读，`Unsupported` 不注册并使用固定值。类别 `light` 自动订阅并使用 `LightPanel`。手电筒型号 `flashlight` 使用 `FlashlightPanel`，额外提供光锥角和色温。

UE 声明属性名、类型、默认值、单位、范围和可写性。地面站定义中文标签、布局、交互步长和显示格式。默认值用于描述能力，当前值通过属性回读获得。手电筒的 `enabled` 是布尔值，`intensity`、`outer_cone_angle`、`temperature` 是数值，具体边界从能力声明读取。

## 3. BeimingSim 实现步骤

以下源码路径相对 `Plugins/AirSim/Source/Payload/`。

1. 将模型、材质和贴图放入 `Content/Payload/<类别>/<设备>/`，分别使用 `_Mesh`、`_Mat`、`_Texture` 后缀。确认所需 Socket 已保存到模型。Content 单独同步，交付时同时核对资产。
2. 在 `Registry/PayloadDeviceCatalog.cpp` 按 `FDeviceDefinition` 登记模型名、质量（kg）、显示名、类别、型号、对象路径、行为工厂和是否跟随云台。确保模型名能唯一匹配，按实际设备选择质量和跟随行为。
3. 普通灯具通过 `UPayloadLightDevice::Create` 传入 `FPayloadLightProfile`。有专属功能的型号派生灯具子类，参考 `Devices/Flashlight/PayloadFlashlightDevice.cpp`。手电筒在 `RegisterModelProperties` 中注册光锥角、色温，在 `ApplyModelSettings` 中将属性应用到灯光组件。挂载、属性更新、分离重建均复用灯具基类流程。
4. 在游戏线程完成下表中的操作。新增设备通常无需改动 `Runtime/`、`Protocol/` 或 AirLib。若通用协议无法表达需求，先明确兼容性，再同步两端 SDK、协议文档和测试。

| 入口 | 实现要求 |
|---|---|
| `OnMounted` | 注册属性、动作和校验器，检查宿主与 Socket，创建资源并应用初始值 |
| `SetPropertyValidator` | 需要跨字段或资源检查时，校验合并后的完整候选值，不产生副作用。失败时保留原状态 |
| `OnPropertiesChanged` | 提交后从 `Values()` 读取已校验值。初始化、修改和重建共用应用逻辑 |
| `OnDetached` | 宿主已切换到独立实体。按设备语义释放或重建资源，避免继续访问原槽位和载具 |
| `OnUnmounted` | 最终释放组件、定时器和回调，兼容部分初始化失败 |
| `SetWorkState` | 如实报告 `idle`、`active` 或 `fault`。读取状态不应启动设备 |

手电筒分离后会在新宿主的 `LightSocket` 上重建灯光并保留设置。其他设备应明确分离后是否继续工作，测试相应行为。

## 4. flylab 接入步骤

以下源码路径相对 `ros2_ws/src/flylab_gcs/flylab_gcs/payload/`。

1. 需要属性时，在 `subscriptions.py` 的 `DEVICE_PROPERTIES` 中登记型号，或在 `TYPE_PROPERTIES` 中登记类别。型号显式设置为 `False` 可以关闭类别默认订阅。未知设备默认只获取槽位状态。需要按工作状态加速轮询时，在 `subscriptions.py` 的 `FAST_POLL_STATES` 中按类别登记状态集合。仅已挂载设备触发该策略，通用服务不判断具体类别。
2. 需要专属界面时，在 `devices/` 派生 `DevicePanel`，在 `registry.py` 导入面板类并添加到 `DEVICE_PANELS` 或 `TYPE_PANELS`。按型号、类别、`DefaultPanel` 的顺序匹配。订阅和界面独立注册，只有面板不会自动查询属性。
3. 将内容放入 `content`，操作按钮放入 `actions`。槽位负责分离、实例切换和控件销毁。每个实例独立持有编辑状态和定时器。
4. 用 `update_status(slot)` 同步工作状态，用 `update_properties(properties, capabilities)` 同步属性。查询失败时参数可能为 `None`，禁用受影响的操作，恢复后按回读值刷新。只读字段仍可展示。整数滑杆需要可表示的上下界，缺少边界或需要小数精度时选用合适控件。
5. 编辑时仅通过 `properties_requested.emit(changes)` 提交变更字段。回填控件时阻断信号，保留正在拖动或待提交的输入。离线时取消待提交操作，`dispose()` 中清理定时器和外部连接。面板内不直接调用 RPC。
6. 一次性动作在 `actions` 区放按钮，点击后 emit `action_requested(action, params)`，无参动作传空字典。service 一次性线程执行 RPC：业务拒绝经 `PayloadError.error_code` 记日志，传输异常单独报错，无论成败都发收尾信号。按钮在途期间自行禁用，重复点击被忽略，`on_action_finished(action)` 统一释放，`dispose()` 清空在途集合。

手电筒的两处注册如下，新增设备时向相应字典追加条目。

```python
# subscriptions.py
DEVICE_PROPERTIES = {'flashlight': True}
TYPE_PROPERTIES = {'light': True}

# registry.py
from .devices.ak47 import Ak47Panel
from .devices.gun import GunPanel
from .devices.flashlight import FlashlightPanel
from .devices.light import LightPanel
DEVICE_PANELS = {'flashlight': FlashlightPanel, 'ak47': Ak47Panel}
TYPE_PANELS = {'light': LightPanel, 'gun': GunPanel}
```

### 公共层承担的职责

- `service.py` 按实例缓存能力，查询失败后下轮重试，换装或断线清理缓存。写入前核对实例，写入后回读实际值。服务只依赖数据订阅配置，不导入面板类。
- `panel.py` 和 `service.py` 按实例维护本地 revision。它只用于判断本地快照是否过期，不是 UE 的设备版本号。
- `slot.py` 只跳过当前实例过期的属性，仍然处理槽位变化和状态更新。设备面板无需重复实现版本控制。
- SDK 按协议解析返回值。业务失败检查 `PayloadError.error_code`，格式错误检查 `PayloadProtocolError`，传输异常单独处理。只读联调探针不会验证实际写入效果。

## 5. 验收与交付

### 离线检查

在已配置依赖的 WSL 环境，从 flylab 根目录运行以下命令。新增设备时同时运行对应测试文件。

```bash
python3 scripts/test_payload_sdk.py -v
(
  cd ros2_ws/src/flylab_gcs &&
  QT_QPA_PLATFORM=offscreen python3 -m pytest -q \
    test/test_payload_service.py test/test_payload_panel.py test/test_flashlight_panel.py test/test_gun_panel.py
)
```

在 BeimingSim 中编译编辑器目标，确认资产就绪，在 UE 自动化测试窗口运行 `Beiming.Payload`。手电筒用例为 `Beiming.Payload.Flashlight`，无需 PX4。新设备测试放在 `Payload/Tests/`，参考 `PayloadFlashlightTest.cpp`。

### 在线联调

启动可用的 UE 仿真与 AirSim RPC，确认载具名和端口，先挂载待测设备。在 flylab 根目录执行以下只读探针，必要时加 `--host` 指定 Windows 主机地址。

```bash
python3 scripts/test_payload_rpc.py --vehicle PX4 --port 41451 --timeout 3
```

空挂会跳过有效实例读取。确认输出中出现目标实例，再通过地面站验证实际交互。按设备能力逐项记录通过、失败或不适用。

- [ ] 资产、Socket、默认状态、能力声明和实际组件效果一致。
- [ ] 合法边界值生效。类型错误、越界或只读写入被拒绝，整批失败后原值保持不变。
- [ ] 修改 UE 能力并重新挂载后，地面站显示新范围、单位和可写性，回填不触发写入。
- [ ] 两个同型号实例分别操作，互不覆盖。持续编辑一台时另一台仍能刷新或移除。
- [ ] 查询失败、写入失败和断线重连后能恢复。新实例不继承旧请求或旧缓存。
- [ ] 分离后独立实体行为符合设计，旧 ID 失效，最终卸下或销毁后无遗留组件。
- [ ] 提交说明列出两端代码版本、资产同步要求、已运行的测试及尚未验证的场景。
