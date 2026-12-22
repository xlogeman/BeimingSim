#pragma once

// BEIMING patch: 外设挂载槽位名（真源）。
// 各机型蓝图按这些名字放 StaticMeshComponent（挂载弹药/外设），
// 以下三处共用本名单，新增挂载位只需在此追加：
//   1. DroneAppearanceApplier  —— 机型热切换时同步网格/位置/材质
//   2. WorldSimApi::getPayloadStatus —— RPC 查询挂载状态
//   3. WorldSimApi::dropPayload     —— RPC 投放
// 注意：蓝图中的槽位组件须保持 Simulate Physics = false
// （热切换临时实例 AlwaysSpawn 落场，开物理会坠地导致读到错误变换）。
namespace AirSimPayload
{
    static const TCHAR* kSlotNames[] = { TEXT("socket_left"), TEXT("socket_right") };
    static const int32 kSlotCount = sizeof(kSlotNames) / sizeof(kSlotNames[0]);
}
