#include "Payload/Runtime/PayloadGimbalFollow.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"

UPayloadGimbalFollow::UPayloadGimbalFollow()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

UPayloadGimbalFollow* UPayloadGimbalFollow::ForVehicle(AActor* Vehicle)
{
    check(IsInGameThread());
    if (!IsValid(Vehicle) || Vehicle->IsActorBeingDestroyed())
        return nullptr;
    if (auto* Existing = Vehicle->FindComponentByClass<UPayloadGimbalFollow>())
        return Existing;
    auto* Follow = NewObject<UPayloadGimbalFollow>(Vehicle, NAME_None, RF_Transient);
    Follow->RegisterComponent();
    return Follow;
}

void UPayloadGimbalFollow::SetCamera(AActor* Source)
{
    Camera = Source;
    UpdateRotation();
}

void UPayloadGimbalFollow::Mount(UStaticMeshComponent* Slot)
{
    Mounts.FindOrAdd(Slot, Slot->GetRelativeRotation());
    UpdateRotation();
}

void UPayloadGimbalFollow::Unmount(UStaticMeshComponent* Slot)
{
    FRotator Original;
    if (Mounts.RemoveAndCopyValue(Slot, Original) && IsValid(Slot))
        Slot->SetRelativeRotation(Original);
    if (Mounts.IsEmpty())
        SetComponentTickEnabled(false);
}

void UPayloadGimbalFollow::UpdateRotation()
{
    auto* Source = Camera.Get();
    if (Source)
    {
        const FQuat Rotation = Source->GetActorQuat();
        for (auto It = Mounts.CreateIterator(); It; ++It)
        {
            if (auto* Slot = It.Key().Get())
                Slot->SetWorldRotation(Rotation);
            else
                It.RemoveCurrent();
        }
    }
    SetComponentTickEnabled(Source && !Mounts.IsEmpty());
}

void UPayloadGimbalFollow::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    UpdateRotation();
}
