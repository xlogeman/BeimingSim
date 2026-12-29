#include "Payload/Runtime/PayloadSlotSnapshot.h"
#include "Beiming/BeimingPayload.h"
#include "Payload/Runtime/PayloadRuntimeState.h"
#include "Payload/Registry/PayloadDeviceCatalog.h"
#include "Payload/Registry/PayloadSlots.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"

void FBeimingPayload::GetSlotSnapshots(const APawn* Pawn, TArray<FPayloadSlotSnapshot>& Out)
{
    check(IsInGameThread());
    Out.Reset(AirSimPayload::kSlotCount);
    TInlineComponentArray<UStaticMeshComponent*> Components;
    if (IsValid(Pawn))
        Pawn->GetComponents(Components);
    for (const TCHAR* Name : AirSimPayload::kSlotNames)
    {
        auto& Status = Out.AddDefaulted_GetRef();
        Status.SlotName = Name;
        const FName SlotName(Name);
        auto** Found = Components.FindByPredicate([&](UStaticMeshComponent* C) {
            return IsValid(C) && C->GetFName() == SlotName;
        });
        if (!Found || !(*Found)->GetStaticMesh())
            continue;
        auto* Slot = *Found;
        const UStaticMesh* Mesh = Slot->GetStaticMesh();
        const auto* Info = AirSimPayload::FindByMeshName(Mesh->GetName());
        Status.bMounted = true;
        Status.AssetName = Mesh->GetName();
        Status.MassKg = AirSimPayload::DeviceMassKg(Info);
        Status.Type = Info ? Info->type : TEXT("unknown");
        if (Info)
        {
            Status.DeviceId = Info->device_id;
            Status.DisplayName = Info->display_name;
        }
        if (const auto* Runtime = UPayloadRuntimeState::FindBySlot(Slot))
        {
            Status.InstanceId = Runtime->GetInstanceId();
            Status.State = Runtime->StateName();
        }
    }
}
