#include "Payload/PayloadRuntimeState.h"
#include "Beiming/BeimingPayload.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

UPayloadRuntimeState* UPayloadRuntimeState::Resolve(UStaticMeshComponent* Slot, bool bReplace)
{
    check(IsInGameThread());
    if (!Slot)
        return nullptr;
    auto* Current = Cast<UPayloadRuntimeState>(Slot->GetAssetUserDataOfClass(StaticClass()));
    UStaticMesh* MeshAsset = Slot->GetStaticMesh();
    if (Current && !bReplace && MeshAsset && Current->Mesh.Get() == MeshAsset)
        return Current;
    if (Current)
        Slot->RemoveUserDataOfClass(StaticClass());
    if (!MeshAsset)
        return nullptr;

    auto* Runtime = NewObject<UPayloadRuntimeState>(Slot, NAME_None, RF_Transient | RF_DuplicateTransient);
    Runtime->Mesh = MeshAsset;
    Runtime->InstanceId = FGuid::NewGuid();
    Slot->AddAssetUserData(Runtime);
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
    if (State != Value && Resolve(Cast<UStaticMeshComponent>(GetOuter())) == this)
    {
        State = Value;
        FBeimingPayload::OnPayloadChanged.Broadcast();
    }
}
