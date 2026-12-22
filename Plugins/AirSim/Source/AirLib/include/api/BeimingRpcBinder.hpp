#pragma once

#include <functional>

// BEIMING patch: BEIMING 自有协议的 RPC 绑定收拢入口。
// 依赖方向是 AirSim(UE 模块) → AirLib(静态库)，AirLib 无法反向调用
// AirSim 模块的实现，故在此留一个绑定器注册槽：AirSim 模块启动时
// (BeimingRpc::RegisterRpcBinder) 把绑定函数装进来，RpcLibServerBase
// 构造时一行分发给自有协议做 server.bind。绑定实现见
// Plugins/AirSim/Source/Beiming/BeimingRpc.cpp——保持 AirLib 只加
// 声明不写逻辑的约束（AirLib 为预编译静态库，改动面最小化）。

namespace rpc
{
class server; // rpclib 前置声明
}

namespace msr
{
namespace airlib
{
class WorldSimApiBase;

// 绑定器签名: (rpclib server, WorldSimApi 获取器——调用方保证生命周期
// 覆盖 server 运行期)。为空表示无自有协议（纯上游构建）。
extern std::function<void(rpc::server&, std::function<WorldSimApiBase*()>)> beiming_rpc_binder;
}
}
