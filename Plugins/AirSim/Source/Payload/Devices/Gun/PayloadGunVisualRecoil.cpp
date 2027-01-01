#include "Payload/Devices/Gun/PayloadGunVisualRecoil.h"
#include "GameFramework/Actor.h"

UPayloadGunVisualRecoil::UPayloadGunVisualRecoil()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
}

UPayloadGunVisualRecoil* UPayloadGunVisualRecoil::Create(
    UStaticMeshComponent* Slot, const FGunVisualRecoilProfile& Style)
{
    if (!IsValid(Slot) || !Slot->IsRegistered() || !Slot->GetStaticMesh() ||
        !Slot->IsVisible() || Slot->bHiddenInGame || Style.Duration <= 0.f ||
        (Style.TravelCm == 0 && Style.PitchDegrees == 0 && Style.YawDegrees == 0))
        return nullptr;

    auto* Visual = NewObject<UPayloadGunVisualRecoil>(Slot->GetOwner(), NAME_None, RF_Transient);
    Visual->Profile = Style;
    Visual->Variation.GenerateNewSeed();
    Visual->SetupAttachment(Slot);
    Visual->SetStaticMesh(Slot->GetStaticMesh());
    for (int32 Index = 0; Index < Slot->GetNumMaterials(); ++Index)
        Visual->SetMaterial(Index, Slot->GetMaterial(Index));
    Visual->SetCastShadow(Slot->CastShadow);
    Visual->RegisterComponent();
    if (!Visual->IsRegistered())
    {
        Visual->DestroyComponent();
        return nullptr;
    }
    Slot->SetHiddenInGame(true, false);
    return Visual;
}

void UPayloadGunVisualRecoil::Remove()
{
    if (auto* Slot = GetAttachParent())
        Slot->SetHiddenInGame(false, false);
    DestroyComponent();
}

void UPayloadGunVisualRecoil::Play()
{
    InitialPose = GetRelativeTransform();
    Lift = IsComponentTickEnabled() && Age < Profile.Duration
        ? FMath::Lerp(RemainingLift(), Profile.MaxLiftDegrees, FMath::Clamp(Profile.LiftBlend, 0.f, 1.f))
        : 0.f;
    Side = Variation.FRandRange(-1.f, 1.f);
    Age = 0.f;
    SetComponentTickEnabled(true);
}

void UPayloadGunVisualRecoil::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    Age += DeltaTime;
    if (Age >= Profile.Duration)
    {
        SetRelativeTransform(FTransform::Identity);
        SetComponentTickEnabled(false);
        return;
    }
    ApplyPose();
}

float UPayloadGunVisualRecoil::RemainingLift() const
{
    // Hold through the next beat, then ease to rest after the last pulse.
    const float Recovery = FMath::SmoothStep(0.4f, 1.f, Age / Profile.Duration);
    return Lift * (1.f - Recovery);
}

void UPayloadGunVisualRecoil::ApplyPose()
{
    // Sample a damped pulse from absolute age. Blend from the previous pose
    // on retrigger, never accumulate offsets on the slot.
    const float T = Age / Profile.Duration;
    const float Attack = FMath::Min(T / 0.12f, 1.f);
    const float Tail = FMath::Max(0.f, T - 0.12f);
    const float Pulse = FMath::Exp(-6.f * Tail) * FMath::Cos(9.f * Tail);
    const FRotator Rotation(RemainingLift() + Profile.PitchDegrees * Pulse, Side * Profile.YawDegrees * Pulse, 0.f);
    const FTransform Target(Rotation, FVector(-Profile.TravelCm * Pulse, 0, 0));
    FTransform Pose;
    Pose.Blend(InitialPose, Target, Attack);
    SetRelativeTransform(Pose);
}
