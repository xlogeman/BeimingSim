#pragma once

// BEIMING patch: BEIMING 自有协议的 RPC 绑定实现（收拢入口）。
// AirLib 的 RpcLibServerBase 构造时经 BeimingRpcBinder.hpp 注册槽分发到
// 本文件——所有自有协议的 server.bind 集中于此，新协议只需在此追加
// bind（client stub 与 UE 侧实现照旧，见 PATCHES.md 新协议 checklist）。

namespace BeimingRpc
{
    /** 把自有协议绑定器装入 AirLib 全局注册槽（AirSim 模块启动时调用一次）。 */
    void RegisterRpcBinder();
}
