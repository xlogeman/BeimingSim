#pragma once

#include "CoreMinimal.h"

class AFlyingPawn;
class UStaticMesh;

/**
 * 外设挂载游戏侧服务：直接在游戏线程调用 BeimingPayload 共享核心，
 * 不走 RPC 回环（供外设挂载面板 DroneEquipWidget 使用）。
 * 槽位名单/质量/可装清单真源与 RPC 路径共用 PayloadSlots.h。
 * 注意：与 RPC 路径共用同一份槽位组件，两路操作语义一致、状态互通。
 * 语义分工：游戏侧 UI 只做"装入/卸下"（卸下=外设从场景消失，不生成落体）；
 * "抛投"（生成独立落体实体）仅由外部 RPC dropPayload/dropAllPayloads 触发。
 */
class FDronePayloadService
{
public:
    /** 可装外设条目（来自 PayloadSlots.h 清单，asset_path 非空的行） */
    struct FDronePayloadItem
    {
        FString DisplayName;
        FString AssetPath;
        float MassKg = 1.0f;
    };

    /** 单挂载槽位状态（与 getPayloadStatus 契约一致） */
    struct FDroneSlotStatus
    {
        bool bMounted = false;   // 已挂载（槽位有网格体；卸下/抛投后即空挂）
        bool bCanRestore = false; // 有默认外设缓存（"恢复默认"装入有意义）
        FString AssetName;
        float MassKg = 0.f;
    };

    /** 可装外设清单（UI 展示用） */
    static void GetPayloadCatalog(TArray<FDronePayloadItem>& OutItems);

    /** 读取左右挂架状态（按 PayloadSlots.h 槽位顺序） */
    static void GetSlotStatuses(const AFlyingPawn* Pawn, TArray<FDroneSlotStatus>& OutStatuses);

    /** 卸下：外设从场景中直接消失，槽位清空（不生成落体实体）。
     *  须在游戏线程调用。 */
    static bool DismountSlot(const AFlyingPawn* Pawn, int32 SlotIndex, FString& Error);

    /** 装入（重新生成语义）：装入 NewMesh；为 nullptr 时装入缓存过的默认网格体
     *  （恢复出厂挂载）。相对变换沿用槽位当前值（由 DroneAppearanceApplier
     *  按当前机型蓝图同步）。Mesh 资产由调用方 LoadObject（目录条目 AssetPath）。
     *  须在游戏线程调用。 */
    static bool MountSlot(AFlyingPawn* Pawn, int32 SlotIndex, UStaticMesh* NewMesh, FString& Error);
};
