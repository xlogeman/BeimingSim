#pragma once

// BEIMING patch: 混合载具支持 —— 多旋翼 SimMode 下同时运行 PX4 无人机与 PhysXCar 车。
// 本 server 继承 MultirotorRpcLibServer（多旋翼方法在基类构造中绑定，实现位于预编译
// AirLib.lib），在其之上追加车辆方法绑定，使同一个 RPC 端口同时暴露多旋翼与车辆 API
// （按 vehicle_name 路由）。
//
// 注意：车辆的 RPC 方法以 beiming 前缀命名（beimingSetCarControls 等），参数/返回值
// 全部使用 rpclib 原生标量与 std::tuple —— 不使用 MSGPACK_DEFINE_MAP 适配器宏。
// 原因：UE5.8 强制 /Zc:preprocessor（一致预处理模式），AirLib 自带的旧版 clmdep_msgpack
// 预处理宏在该模式下展开失败，无法在 UBT 中编译官方 CarRpcLibAdaptors。宏适配器版本
// （官方 CarRpcLibClient 可直连）待 rpclib 升级后补齐；当前 flylab 侧用 rpc::client
// 按下列签名调用即可：
//   beimingSetCarControls(name, throttle, steering, brake, handbrake,
//                         is_manual_gear, manual_gear, gear_immediate)
//   beimingGetCarControls(name) -> (throttle, steering, brake, handbrake,
//                                   is_manual_gear, manual_gear, gear_immediate)
//   beimingGetCarState(name)    -> (speed, gear, rpm, maxrpm, handbrake, timestamp,
//                                   px, py, pz, qw, qx, qy, qz)   // 位姿为 NED 全局系

#include "common/Common.hpp"
#include "api/RpcLibServerBase.hpp"
#include "vehicles/multirotor/api/MultirotorRpcLibServer.hpp"

namespace msr
{
namespace airlib
{

    class BeimingCombinedRpcLibServer : public MultirotorRpcLibServer
    {
    public:
        BeimingCombinedRpcLibServer(ApiProvider* api_provider, string server_address, uint16_t port = RpcLibPort);
        virtual ~BeimingCombinedRpcLibServer();
    };
}
} //namespace
