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

    // BEIMING patch: 网格体名 → 投放质量 (kg) 真源。
    // 质量由服务端按挂载的静态网格体判定, 客户端不指定;
    // 表中未登记的网格体 (含临时占位 cube) 默认 1 kg。
    // 新增外设时在此追加一行。
    struct PayloadMeshMass
    {
        const TCHAR* mesh_name;
        float mass_kg;
    };
    static const PayloadMeshMass kMeshMasses[] = {
        { TEXT("Cube"), 1.0f }, // 占位网格体, 后续按真实外设资产替换
    };
    static const int32 kMeshMassCount = sizeof(kMeshMasses) / sizeof(kMeshMasses[0]);
}
