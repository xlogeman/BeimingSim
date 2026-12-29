#include "Payload/PayloadRuntimeState.h"
#include "Beiming/BeimingPayload.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Payload/PayloadSlots.h"
#include "Payload/PayloadDeviceCatalog.h"
#include "Payload/Core/PayloadDeviceBase.h"

namespace
{
    UPayloadDeviceBase* CreatePayloadDevice(UPayloadRuntimeState* Outer, const UStaticMesh* Mesh)
    {
        const auto* Info = AirSimPayload::FindByMeshName(Mesh->GetName());
        if (Info && Info->CreateBehavior)
        {
            auto* Behavior = Info->CreateBehavior(Outer);
            if (ensure(IsValid(Behavior) && Behavior->GetOuter() == Outer))
                return Behavior;
        }
        return NewObject<UPayloadDeviceBase>(Outer, NAME_None, RF_Transient);
    }
}

UPayloadDeviceBase* UPayloadRuntimeState::GetDevice() const
{
    check(IsInGameThread());
    auto* Slot = Cast<UStaticMeshComponent>(GetOuter());
    return Device && IsValid(Slot) && Mesh.IsValid() && Slot->GetStaticMesh() == Mesh.Get()
        && Slot->GetAssetUserDataOfClass(StaticClass()) == this ? Device.Get() : nullptr;
}

const UPayloadRuntimeState* UPayloadRuntimeState::FindBySlot(UStaticMeshComponent* Slot)
{
    check(IsInGameThread());
    if (!IsValid(Slot))
        return nullptr;
    const auto* Runtime = Cast<UPayloadRuntimeState>(Slot->GetAssetUserDataOfClass(StaticClass()));
    return Runtime && Runtime->GetDevice() ? Runtime : nullptr;
}

UPayloadRuntimeState* UPayloadRuntimeState::Find(const APawn* Pawn, const FGuid& Id)
{
    check(IsInGameThread());
    if (!IsValid(Pawn) || !Id.IsValid())
        return nullptr;
    TInlineComponentArray<UStaticMeshComponent*> Slots(Pawn);
    for (auto* Slot : Slots)
    {
        for (const TCHAR* Name : AirSimPayload::kSlotNames)
        {
            if (Slot->GetFName() != FName(Name))
                continue;
            auto* Runtime = Cast<UPayloadRuntimeState>(Slot->GetAssetUserDataOfClass(StaticClass()));
            if (Runtime && Runtime->InstanceId == Id && Runtime->GetDevice())
                return Runtime;
        }
    }
    return nullptr;
}

void UPayloadRuntimeState::OwnerEnded(AActor* Actor, EEndPlayReason::Type Reason)
{
    if (Device)
        Release(Cast<UStaticMeshComponent>(GetOuter()));
}

void UPayloadRuntimeState::Release(UStaticMeshComponent* Slot, bool bDetached)
{
    check(IsInGameThread());
    if (!Slot)
        return;
    auto* Runtime = Cast<UPayloadRuntimeState>(Slot->GetAssetUserDataOfClass(StaticClass()));
    if (!Runtime)
        return;
    if (auto* Owner = Slot->GetOwner())
        Owner->OnEndPlay.RemoveDynamic(Runtime, &UPayloadRuntimeState::OwnerEnded);
    Slot->RemoveUserDataOfClass(StaticClass());
    if (auto* Behavior = Runtime->Device.Get())
    {
        Runtime->Device = nullptr;
        if (bDetached)
            Behavior->OnDetached();
        else
            Behavior->OnUnmounted();
    }
}

UPayloadRuntimeState* UPayloadRuntimeState::Initialize(UStaticMeshComponent* Slot, bool bReplace)
{
    check(IsInGameThread());
    if (!IsValid(Slot) || (Slot->GetOwner() && Slot->GetOwner()->IsActorBeingDestroyed()))
        return nullptr;
    auto* Current = Cast<UPayloadRuntimeState>(Slot->GetAssetUserDataOfClass(StaticClass()));
    UStaticMesh* MeshAsset = Slot->GetStaticMesh();
    if (Current && !bReplace && MeshAsset && Current->Mesh.Get() == MeshAsset)
        return Current;
    if (Current)
        Release(Slot);
    if (!MeshAsset)
        return nullptr;

    auto* Runtime = NewObject<UPayloadRuntimeState>(Slot, NAME_None, RF_Transient | RF_DuplicateTransient);
    Runtime->Mesh = MeshAsset;
    Runtime->InstanceId = FGuid::NewGuid();
    Slot->AddAssetUserData(Runtime);
    Runtime->Device = CreatePayloadDevice(Runtime, MeshAsset);
    if (auto* Owner = Slot->GetOwner())
        Owner->OnEndPlay.AddUniqueDynamic(Runtime, &UPayloadRuntimeState::OwnerEnded);
    Runtime->Device->OnMounted();
    return Runtime;
}

const TCHAR* UPayloadRuntimeState::StateName() const
{
    switch (State)
    {
    case EPayloadWorkState::Active: return TEXT("active");
    case EPayloadWorkState::Fault: return TEXT("fault");
    default: return TEXT("idle");
    }
}

void UPayloadRuntimeState::SetState(EPayloadWorkState Value)
{
    check(IsInGameThread());
    if (State != Value && GetDevice())
    {
        State = Value;
        FBeimingPayload::OnPayloadChanged.Broadcast();
    }
}
