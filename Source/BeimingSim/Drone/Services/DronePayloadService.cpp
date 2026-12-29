#include "Drone/Services/DronePayloadService.h"

#include "Beiming/BeimingPayload.h" // BEIMING patch: 挂载/卸下/分离共享核心
#include "Payload/Registry/PayloadSlots.h"
#include "Payload/Registry/PayloadDeviceCatalog.h"

#include "Vehicles/Multirotor/FlyingPawn.h" // 服务签名用 AFlyingPawn*（需完整类型转 APawn*）

#include "Components/StaticMeshComponent.h"

void FDronePayloadService::GetPayloadCatalog(TArray<FDronePayloadItem>& OutItems)
{
    OutItems.Reset();
    for (const auto& Entry : AirSimPayload::GetDevices())
    {
        if (Entry.asset_path[0] == TEXT('\0'))
        {
            continue; // 未登记资产路径的条目不进可装清单
        }
        FDronePayloadItem Item;
        Item.DisplayName = Entry.display_name[0] != TEXT('\0') ? Entry.display_name : Entry.mesh_name;
        Item.AssetPath = Entry.asset_path;
        Item.MassKg = Entry.mass_kg;
        OutItems.Add(Item);
    }
}

void FDronePayloadService::GetSlotStatuses(const AFlyingPawn* Pawn, TArray<FDroneSlotStatus>& OutStatuses)
{
    FBeimingPayload::GetSlotSnapshots(Pawn, OutStatuses);
}

bool FDronePayloadService::UnmountSlot(const AFlyingPawn* Pawn, int32 SlotIndex, FString& Error)
{
    if (!Pawn || SlotIndex < 0 || SlotIndex >= AirSimPayload::kSlotCount)
    {
        Error = TEXT("无人机不存在或挂架下标非法");
        return false;
    }
    // 卸下语义：外设从场景中消失，槽位清空（不生成落体；分离仅由外部 RPC 触发）
    return FBeimingPayload::UnmountSlot(Pawn, FName(AirSimPayload::kSlotNames[SlotIndex]),
        AirSimPayload::kSlotNames[SlotIndex], Error);
}

bool FDronePayloadService::MountSlot(AFlyingPawn* Pawn, int32 SlotIndex, UStaticMesh* NewMesh, FString& Error)
{
    if (!Pawn || SlotIndex < 0 || SlotIndex >= AirSimPayload::kSlotCount)
    {
        Error = TEXT("无人机不存在或挂架下标非法");
        return false;
    }
    return FBeimingPayload::MountOneSlot(Pawn, FName(AirSimPayload::kSlotNames[SlotIndex]),
        AirSimPayload::kSlotNames[SlotIndex], NewMesh, FTransform::Identity, Error);
}
