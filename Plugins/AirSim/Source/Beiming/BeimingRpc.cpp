// BEIMING patch: BEIMING 自有协议的 RPC 绑定实现（收拢入口）。
// 协议清单（与 AirLib 客户端 stub、UE 侧 WorldSimApi 实现一一对应）：
//   simGetVehicleConfig        机型身份与相机 settings 参数（地面站机型同步）
//   simResetCameraToSettings   按 settings 把指定相机摆回安装位
//   simGetPayloadStatus        外设挂载槽位状态查询（地面站外设面板）
//   simDetachPayload             分离单个挂载槽位（地面站分离按钮）
//   simDetachAllPayloads         一次分离全部已挂载槽位（地面站全部分离）

#include "BeimingRpc.h"

#include "api/BeimingRpcBinder.hpp"
#include "api/WorldSimApiBase.hpp"

// rpclib 头在 UBT 环境需包宏防护（/Zc:preprocessor + UE 的 check 宏会
// 打崩 clmdep_msgpack，包裹手法照抄 BeimingCombinedRpcLibServer.cpp 先例）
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

STRICT_MODE_ON

namespace
{
    using namespace msr::airlib;

    // getVehicleConfig 返回 JSON 字符串, 纯读配置不走游戏线程;
    // resetCameraToSettings 须游戏线程; getPayloadStatus 内部调度游戏
    // 线程; detachPayload 内部自行调度游戏线程。线程语义细节见 WorldSimApi 实现。
    void BindWorldProtocols(rpc::server& server, std::function<WorldSimApiBase*()> get_world_api)
    {
        // ---- 机型身份与相机 settings 参数 (地面站机型同步) ----
        server.bind("simGetVehicleConfig", [get_world_api](const std::string& vehicle_name) -> std::string {
            return get_world_api()->getVehicleConfig(vehicle_name);
        });

        server.bind("simResetCameraToSettings", [get_world_api](const std::string& camera_name, const std::string& vehicle_name) -> void {
            get_world_api()->resetCameraToSettings(camera_name, vehicle_name);
        });

        // ---- 外设挂载槽位 (地面站外设面板/分离) ----
        server.bind("simGetPayloadCapabilities", [get_world_api](const std::string& vehicle_name, const std::string& instance_id) {
            return get_world_api()->getPayloadCapabilities(vehicle_name, instance_id);
        });

        server.bind("simGetPayloadProperties", [get_world_api](const std::string& vehicle_name, const std::string& instance_id) {
            return get_world_api()->getPayloadProperties(vehicle_name, instance_id);
        });

        server.bind("simSetPayloadProperties", [get_world_api](const std::string& vehicle_name, const std::string& instance_id, const std::string& properties_json) {
            return get_world_api()->setPayloadProperties(vehicle_name, instance_id, properties_json);
        });

        server.bind("simExecutePayloadAction", [get_world_api](const std::string& vehicle_name, const std::string& instance_id, const std::string& action, const std::string& params_json) {
            return get_world_api()->executePayloadAction(vehicle_name, instance_id, action, params_json);
        });

        server.bind("simGetPayloadStatus", [get_world_api](const std::string& vehicle_name) -> std::string {
            return get_world_api()->getPayloadStatus(vehicle_name);
        });

        server.bind("simDetachPayload", [get_world_api](const std::string& vehicle_name, const std::string& socket_name) -> bool {
            return get_world_api()->detachPayload(vehicle_name, socket_name);
        });

        server.bind("simDetachAllPayloads", [get_world_api](const std::string& vehicle_name) -> int {
            return get_world_api()->detachAllPayloads(vehicle_name);
        });

        // BEIMING patch: 挂载外设到槽位 (重新生成语义; asset_path 空串=按机型蓝图默认恢复)
        server.bind("simMountPayload", [get_world_api](const std::string& vehicle_name, const std::string& socket_name,
                                                       const std::string& asset_path) -> bool {
            return get_world_api()->mountPayload(vehicle_name, socket_name, asset_path);
        });
    }
}

void BeimingRpc::RegisterRpcBinder()
{
    msr::airlib::beiming_rpc_binder = &BindWorldProtocols;
}
