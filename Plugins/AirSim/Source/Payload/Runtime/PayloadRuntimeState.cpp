#include "Payload/Runtime/PayloadRuntimeState.h"
#include "Beiming/BeimingPayload.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Payload/Runtime/PayloadGimbalFollow.h"
#include "Payload/Registry/PayloadSlots.h"
#include "Payload/Registry/PayloadDeviceCatalog.h"
#include "Payload/Core/PayloadDeviceBase.h"

static void StopPayloadFollow(UStaticMeshComponent* Slot)
{
    if (auto* Owner = Slot->GetOwner())
        if (auto* Follow = Owner->FindComponentByClass<UPayloadGimbalFollow>())
            Follow->Unmount(Slot);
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
            if (Runtime && !Runtime->IsDetached() && Runtime->InstanceId == Id && Runtime->GetDevice())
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

bool UPayloadRuntimeState::TransferOnDetach(UStaticMeshComponent* Slot, UStaticMeshComponent* Body)
{
    check(IsInGameThread());
    if (!IsValid(Slot) || !IsValid(Body) || !IsValid(Body->GetOwner()) ||
        Body->GetOwner()->IsActorBeingDestroyed() || Body->GetOwner() == Slot->GetOwner() ||
        !Slot->GetStaticMesh() || Body->GetStaticMesh() != Slot->GetStaticMesh() ||
        Body->GetAssetUserDataOfClass(StaticClass()))
        return false;

    auto* Runtime = Cast<UPayloadRuntimeState>(Slot->GetAssetUserDataOfClass(StaticClass()));
    if (!Runtime)
        return true; // 普通网格体，没有对应行为。
    auto* Behavior = Runtime->GetDevice();
    if (!Behavior || Runtime->IsDetached())
        return false;

    // 整体迁移实例（含回调与属性值），绝不克隆或重新挂载。
    if (!Runtime->Rename(nullptr, Body, REN_DontCreateRedirectors | REN_NonTransactional))
        return false;
    if (auto* Owner = Slot->GetOwner())
        Owner->OnEndPlay.RemoveDynamic(Runtime, &UPayloadRuntimeState::OwnerEnded);
    Slot->RemoveUserDataOfClass(StaticClass());
    StopPayloadFollow(Slot);
    Runtime->bDetachedHost = true;
    Body->AddAssetUserData(Runtime);
    Body->GetOwner()->OnEndPlay.AddUniqueDynamic(Runtime, &UPayloadRuntimeState::OwnerEnded);
    Behavior->OnDetached();
    return true;
}

void UPayloadRuntimeState::Release(UStaticMeshComponent* Slot)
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
    StopPayloadFollow(Slot);
    if (auto* Behavior = Runtime->Device.Get())
    {
        Runtime->Device = nullptr;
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
    Runtime->Device = AirSimPayload::CreateDevice(Runtime, MeshAsset->GetName());
    if (auto* Owner = Slot->GetOwner())
        Owner->OnEndPlay.AddUniqueDynamic(Runtime, &UPayloadRuntimeState::OwnerEnded);
    const auto* Definition = AirSimPayload::FindByMeshName(MeshAsset->GetName());
    if (Definition && Definition->follow_gimbal)
        if (auto* Follow = UPayloadGimbalFollow::ForVehicle(Slot->GetOwner()))
            Follow->Mount(Slot);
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
        if (!bDetachedHost)
            FBeimingPayload::OnPayloadChanged.Broadcast();
    }
}
