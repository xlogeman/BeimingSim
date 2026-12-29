# 外设 RPC 协议 v1

沿用 AirSim 的 MessagePack RPC 连接。先调用 `simGetPayloadSlots(vehicle_name)`，从非空挂架读取 `instance_id`。它是本次安装的 32 位十六进制标识。换装、分离或重建后重新查询，不要向新实例自动重放旧操作。原有挂载、状态和分离接口的格式不变。

## 方法

所有参数均为按位置传入的 UTF-8 字符串。前两项固定为 `vehicle_name, instance_id`。沿用 AirSim 空车名选择默认载具的规则。JSON 参数需序列化为字符串，不直接传 MessagePack 字典。

| RPC 方法 | 后续参数（按顺序） | 成功响应的 data |
|---|---|---|
| `simGetPayloadCapabilities` | 无 | 含 properties 和 actions 两个对象 |
| `simGetPayloadProperties` | 无 | 属性名到当前值的对象 |
| `simSetPayloadProperties` | properties_json | 空对象，实际值可通过查询回读 |
| `simExecutePayloadAction` | action, params_json | 空对象，无参数动作也须传入字符串 `{}` |

返回值为 JSON 字符串。客户端应分别处理 RPC 传输异常和响应中的业务错误。以下是当前默认外设的能力响应。

```json
{"protocol_version":1,"success":true,"error_code":"OK","message":"","data":{"properties":{},"actions":{}}}
```

## 能力声明

下例使用测试字段，正式设备按各自注册信息返回。名称区分大小写。属性和动作参数支持 bool、int32、double、string。数值上下界包含端点，min、max、unit 可省略。动作参数全部必填，default 只描述注册值。

```json
{
  "properties": {
    "sample": {"type":"int32","default":1,"min":0,"max":10,"writable":true}
  },
  "actions": {
    "record": {"parameters":{"sample":{"type":"int32","default":1,"min":0,"max":10}}}
  }
}
```

设置属性时只传需要修改的键，例如 `{"sample":7}`。服务端先校验字段，再由设备校验合并后的完整候选状态。任何校验失败均保留原值。整批通过校验后才写入，空对象不改变设备状态。动作参数同样传 JSON 对象。字符串和布尔值不会转成数字。整数必须无小数部分并落在 int32 范围内。

## 错误处理

失败时 success 为 false，data 为空对象。代码应判断 error_code，message 仅供诊断。

| error_code | 含义 |
|---|---|
| DEVICE_NOT_FOUND | 载具或对应的 Pawn 不可用 |
| STALE_INSTANCE | ID 格式正确，但该载具当前没有此实例，包括从未存在的 ID |
| INVALID_PARAMETER | ID 格式无效或全零、JSON 格式或类型错误、动作参数缺失或多余 |
| UNSUPPORTED_PROPERTY / UNSUPPORTED_ACTION | 设备未注册该属性或动作 |
| READ_ONLY_PROPERTY | 尝试修改只读属性 |
| OUT_OF_RANGE | 超出设备声明的数值范围 |
| DEVICE_BUSY / DEVICE_FAULT / INTERNAL_ERROR | 设备处理函数报告忙碌、故障或内部错误 |

## 实现和测试

注册入口为 `Beiming/BeimingRpc.cpp`，C++ 客户端为 `RpcLibClientBase`。WorldSimApi 在游戏线程查找载具并调用 `Payload/Protocol/PayloadProtocol.cpp`。修改 AirLib 后参照项目 README 重建静态库。UE 自动化测试组 `Beiming.Payload` 直接验证协议分发和生命周期，不要求启动 PX4。
