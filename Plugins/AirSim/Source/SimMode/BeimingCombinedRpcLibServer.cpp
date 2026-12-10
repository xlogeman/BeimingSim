// BEIMING patch: 混合载具 RPC server 实现（见 BeimingCombinedRpcLibServer.h）。
// 车方法绑定复制自 CarRpcLibServer.cpp 的思路，但不用 CarRpcLibAdaptors 的
// MSGPACK_DEFINE_MAP 宏（/Zc:preprocessor 下无法编译，见头文件说明），
// 改用 rpclib 原生标量与 std::tuple，方法名加 beiming 前缀。

#include "BeimingCombinedRpcLibServer.h"

STRICT_MODE_OFF

#ifndef RPCLIB_MSGPACK
#define RPCLIB_MSGPACK clmdep_msgpack
#endif // !RPCLIB_MSGPACK
#include "common/common_utils/MinWinDefines.hpp"
#undef NOUSER

#include "common/common_utils/WindowsApisCommonPre.hpp"
#undef FLOAT
#undef check
#include "rpc/server.h"
//TODO: HACK: UE4 defines macro with stupid names like "check" that conflicts with msgpack library
#ifndef check
#define check(expr) (static_cast<void>((expr)))
#endif
#include "common/common_utils/WindowsApisCommonPost.hpp"

#include "vehicles/car/api/CarApiBase.hpp"

STRICT_MODE_ON

namespace msr
{
namespace airlib
{

    BeimingCombinedRpcLibServer::BeimingCombinedRpcLibServer(ApiProvider* api_provider, string server_address, uint16_t port)
        : MultirotorRpcLibServer(api_provider, server_address, port)
    {
        // 多旋翼方法已由基类构造绑定；此处只追加车辆方法。
        // 车载具的 api 必须显式走 RpcLibServerBase::getVehicleApi（基类返回 VehicleApiBase*）
        // 再转 CarApiBase*，不能走 MultirotorRpcLibServer::getVehicleApi（会把 api 强转成
        // MultirotorApiBase*）。
        auto getCarApi = [this](const std::string& vehicle_name) -> CarApiBase* {
            return static_cast<CarApiBase*>(RpcLibServerBase::getVehicleApi(vehicle_name));
        };

        (static_cast<rpc::server*>(getServer()))->bind(
            "beimingSetCarControls",
            [&](const std::string& vehicle_name, double throttle, double steering, double brake,
                bool handbrake, bool is_manual_gear, int manual_gear, bool gear_immediate) -> void {
                CarApiBase::CarControls controls;
                controls.throttle = static_cast<float>(throttle);
                controls.steering = static_cast<float>(steering);
                controls.brake = static_cast<float>(brake);
                controls.handbrake = handbrake;
                controls.is_manual_gear = is_manual_gear;
                controls.manual_gear = manual_gear;
                controls.gear_immediate = gear_immediate;
                getCarApi(vehicle_name)->setCarControls(controls);
            });

        (static_cast<rpc::server*>(getServer()))->bind(
            "beimingGetCarControls",
            [&](const std::string& vehicle_name) -> std::tuple<float, float, float, bool, bool, int, bool> {
                const CarApiBase::CarControls controls = getCarApi(vehicle_name)->getCarControls();
                return std::make_tuple(controls.throttle, controls.steering, controls.brake,
                    controls.handbrake, controls.is_manual_gear, controls.manual_gear,
                    controls.gear_immediate);
            });

        (static_cast<rpc::server*>(getServer()))->bind(
            "beimingGetCarState",
            [&](const std::string& vehicle_name)
                -> std::tuple<float, int, float, float, bool, uint64_t,
                              float, float, float, float, float, float, float> {
                const CarApiBase::CarState state = getCarApi(vehicle_name)->getCarState();
                const auto& kinematics = state.kinematics_estimated;
                return std::make_tuple(
                    state.speed, state.gear, state.rpm, state.maxrpm, state.handbrake, state.timestamp,
                    kinematics.pose.position.x(), kinematics.pose.position.y(), kinematics.pose.position.z(),
                    kinematics.pose.orientation.w(), kinematics.pose.orientation.x(),
                    kinematics.pose.orientation.y(), kinematics.pose.orientation.z());
            });
    }

    BeimingCombinedRpcLibServer::~BeimingCombinedRpcLibServer()
    {
    }
}
} //namespace
