#include "Drone/Services/DronePayloadService.h"

#include "Beiming/BeimingPayload.h" // BEIMING patch: 挂载/卸下/抛投共享核心
#include "PayloadSlots.h"           // BEIMING patch: 槽位名单/质量/可装清单真源

#include "Vehicles/Multirotor/FlyingPawn.h" // 服务签名用 AFlyingPawn*（需完整类型转 APawn*）

#include "Components/StaticMeshComponent.h"

void FDronePayloadService::GetPayloadCatalog(TArray<FDronePayloadItem>& OutItems)
{
    OutItems.Reset();
    for (int32 i = 0; i < AirSimPayload::kMeshMassCount; ++i)
    {
        const AirSimPayload::PayloadMeshMass& Entry = AirSimPayload::kMeshMasses[i];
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
    OutStatuses.Reset();
    for (int32 i = 0; i < AirSimPayload::kSlotCount; ++i)
    {
        FDroneSlotStatus Status;

        // 复用共享核心的状态拼装规则：直接查槽位组件（与 BuildSlotStatusJson 同判定）
        TArray<UStaticMeshComponent*> Comps;
        if (Pawn)
        {
            Pawn->GetComponents<UStaticMeshComponent>(Comps);
        }
        const FName SlotName(AirSimPayload::kSlotNames[i]);
        UStaticMeshComponent* Slot = nullptr;
        for (UStaticMeshComponent* Comp : Comps)
        {
            if (Comp->GetFName() == SlotName)
            {
                Slot = Comp;
                break;
            }
        }

        const UStaticMesh* Mesh = Slot ? Slot->GetStaticMesh() : nullptr;
        // 槽位组件恒挂接（卸下/抛投只清网格体不解除挂接）：mounted 即"有网格体"
        Status.bMounted = Mesh != nullptr;
        // 有当前网格体（蓝图挂载态）或卸下前登记过默认缓存 → 可"恢复默认"
        Status.bCanRestore = Slot && FBeimingPayload::HasDefaultMesh(
            Pawn, FName(AirSimPayload::kSlotNames[i]));
        Status.AssetName = Mesh ? Mesh->GetName() : FString();
        Status.MassKg = Status.bMounted && Slot ? Slot->GetMass() : 0.f;
        OutStatuses.Add(Status);
    }
}

bool FDronePayloadService::DismountSlot(const AFlyingPawn* Pawn, int32 SlotIndex, FString& Error)
{
    if (!Pawn || SlotIndex < 0 || SlotIndex >= AirSimPayload::kSlotCount)
    {
        Error = TEXT("无人机不存在或挂架下标非法");
        return false;
    }
    // 卸下语义：外设从场景中消失，槽位清空（不生成落体；抛投仅由外部 RPC 触发）
    return FBeimingPayload::DismountSlot(Pawn, FName(AirSimPayload::kSlotNames[SlotIndex]),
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
