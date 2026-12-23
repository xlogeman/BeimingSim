#include "Drone/Services/DronePayloadService.h"

#include "Beiming/BeimingPayload.h" // BEIMING patch: 挂载/投放/状态共享核心
#include "PayloadSlots.h"           // BEIMING patch: 槽位名单/质量/可装清单真源

#include "Vehicles/Multirotor/FlyingPawn.h" // 服务签名用 AFlyingPawn*（需完整类型转 APawn*）

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "SimMode/SimModeBase.h"
#include "PawnSimApi.h"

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
        Status.bMounted = Mesh != nullptr && Slot->GetAttachParent() != nullptr;
        Status.bDropped = Mesh != nullptr && Slot->GetAttachParent() == nullptr;
        Status.AssetName = Mesh ? Mesh->GetName() : FString();
        Status.MassKg = Status.bMounted && Slot ? Slot->GetMass() : 0.f;
        OutStatuses.Add(Status);
    }
}

bool FDronePayloadService::DropSlot(const AFlyingPawn* Pawn, int32 SlotIndex, FString& Error)
{
    if (!Pawn || SlotIndex < 0 || SlotIndex >= AirSimPayload::kSlotCount)
    {
        Error = TEXT("无人机不存在或挂架下标非法");
        return false;
    }

    // 投放速度继承与 RPC 路径同源：ground truth kinematics 的 NED 线速度
    // 经 NedTransform 换算成 UE cm/s（AirSim 运动学驱动 Pawn，GetVelocity 不可靠）；
    // SimMode/载具 SimApi 未就绪时回退 Pawn->GetVelocity()
    FVector UeVelocity = Pawn->GetVelocity();
    if (ASimModeBase* Sim = ASimModeBase::getSimMode())
    {
        for (msr::airlib::VehicleSimApiBase* SimApi : Sim->getApiProvider()->getVehicleSimApis())
        {
            auto* PawnApi = static_cast<PawnSimApi*>(SimApi);
            if (PawnApi && PawnApi->getPawn() == Pawn)
            {
                const auto NedVelocity = PawnApi->getGroundTruthKinematics()->twist.linear;
                const NedTransform& NedTransformRef = PawnApi->getNedTransform();
                UeVelocity = NedTransformRef.fromGlobalNed(NedVelocity)
                           - NedTransformRef.fromGlobalNed(msr::airlib::Vector3r::Zero());
                break;
            }
        }
    }

    return FBeimingPayload::DropOneSlot(Pawn, FName(AirSimPayload::kSlotNames[SlotIndex]),
        AirSimPayload::kSlotNames[SlotIndex], UeVelocity, Error);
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
