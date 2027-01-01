#pragma once

#include "Components/StaticMeshComponent.h"
#include "PayloadGunVisualRecoil.generated.h"

// Local mesh coordinates. Zero amplitudes opt other models out.
struct FGunVisualRecoilProfile
{
    float TravelCm = 0.f;
    float PitchDegrees = 0.f;
    float YawDegrees = 0.f;
    float Duration = 0.3f;
    // Extra visual pitch on overlapping pulses. Single shots stay unchanged.
    float MaxLiftDegrees = 0.f;
    float LiftBlend = 0.25f;
};

// Render-only child. The slot retains its mesh, collision and gimbal transform.
UCLASS(Transient)
class UPayloadGunVisualRecoil : public UStaticMeshComponent
{
    GENERATED_BODY()

public:
    UPayloadGunVisualRecoil();
    static UPayloadGunVisualRecoil* Create(UStaticMeshComponent* Slot, const FGunVisualRecoilProfile& Style);
    void Play();
    void Remove();
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

private:
    void ApplyPose();
    FGunVisualRecoilProfile Profile;
    float Age = 0.f;
    float Side = 0.f;
    float Lift = 0.f;
    float RemainingLift() const;
    FRandomStream Variation;
    FTransform InitialPose;
};
