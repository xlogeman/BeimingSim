#pragma once

// BEIMING patch: 外设挂载槽位名（真源）。
// 各机型蓝图按这些名字放 StaticMeshComponent（挂载弹药/外设），
// 以下三处共用本名单，新增挂载位只需在此追加：
//   1. DroneAppearanceApplier  —— 机型热切换时同步网格/位置/材质
//   2. WorldSimApi::getPayloadStatus —— RPC 查询挂载状态
//   3. WorldSimApi::dropPayload     —— RPC 投放
//   4. BeimingPayload / 游戏侧 DronePayloadService —— 共享核心与挂载 UI 清单
// 注意：蓝图中的槽位组件须保持 Simulate Physics = false
// （热切换临时实例 AlwaysSpawn 落场，开物理会坠地导致读到错误变换）。
// 注意：BP 组件名拼写务必与表中一致（全小写）。组件查找 (FName ==) 不分
// 大小写，但 FName 保留首次注册拼写——BP 若写成 "Socket_left"，进程内
// FName("socket_left") 的 ToString 会吐出大写；状态上报已改为直接用本表
// 字面量、drop/mount 校验已改大小写不敏感，两侧均不再受拼写影响，
// 但保持拼写一致可避免日志/展示名混乱。
namespace AirSimPayload
{
    static const TCHAR* kSlotNames[] = { TEXT("socket_left"), TEXT("socket_right") };
    static const int32 kSlotCount = sizeof(kSlotNames) / sizeof(kSlotNames[0]);

    // BEIMING patch: 网格体名 → 质量 (kg) 真源。
    // 质量由服务端按挂载的静态网格体判定, 客户端不指定;
    // 表中未登记的网格体默认 1 kg。
    // display_name/asset_path 供游戏侧外设挂载 UI (DronePayloadService) 展示与
    // 装入: asset_path 为可 LoadObject 的网格体资产路径, 空串表示不进可装清单。
    // 武器网格体资产统一放在 /Game/Weapon/ 下, 新增外设时在此追加一行。
    struct PayloadMeshMass
    {
        const TCHAR* mesh_name;
        float mass_kg;
        const TCHAR* display_name; // UI 显示名, 空串时回退 mesh_name
        const TCHAR* asset_path;   // /Game/... 资产路径, 空串 = 不进可装清单
    };
    static const PayloadMeshMass kMeshMasses[] = {
        { TEXT("default"), 1.0f, TEXT("测试载荷"), TEXT("/Game/Weapon/default.default") }, // 默认挂载物, 后续按真实武器资产替换
    };
    static const int32 kMeshMassCount = sizeof(kMeshMasses) / sizeof(kMeshMasses[0]);
}
