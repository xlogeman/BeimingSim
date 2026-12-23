#pragma once

#include "CoreMinimal.h"

class AFlyingPawn;
class UStaticMesh;

/**
 * 外设挂载游戏侧服务：直接在游戏线程调用 BeimingPayload 共享核心，
 * 不走 RPC 回环（供外设挂载面板 DroneEquipWidget 使用）。
 * 槽位名单/质量/可装清单真源与 RPC 路径共用 PayloadSlots.h。
 * 注意：与 RPC 路径共用同一份槽位组件，两路操作语义一致、状态互通。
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
        bool bMounted = false;   // 已挂载（有网格体且挂接中）
        bool bDropped = false;   // 已投放（网格体还在但已脱离机体）
        FString AssetName;
        float MassKg = 0.f;
    };

    /** 可装外设清单（UI 展示用） */
    static void GetPayloadCatalog(TArray<FDronePayloadItem>& OutItems);

    /** 读取左右挂架状态（按 PayloadSlots.h 槽位顺序） */
    static void GetSlotStatuses(const AFlyingPawn* Pawn, TArray<FDroneSlotStatus>& OutStatuses);

    /** 卸下（投放）：继承当前速度（ground truth NED→UE 换算，与 RPC 路径同源；
     *  SimMode 未就绪时回退 Pawn->GetVelocity()）。须在游戏线程调用。 */
    static bool DropSlot(const AFlyingPawn* Pawn, int32 SlotIndex, FString& Error);

    /** 装入/恢复：NewMesh 为 nullptr 时保留槽位现有网格体并复位挂接
     *  （投弹后即恢复原挂载物）；相对变换回退挂载态缓存（见 BeimingPayload）。
     *  Mesh 资产由调用方 LoadObject（目录条目 AssetPath）。须在游戏线程调用。 */
    static bool MountSlot(AFlyingPawn* Pawn, int32 SlotIndex, UStaticMesh* NewMesh, FString& Error);
};
