#include "Payload/Devices/Gun/PayloadGunProjectile.h"

#include "Engine/World.h"

namespace
{
    // UE 默认重力加速度，cm/s^2。
    constexpr float GravityCm = 980.f;
}

UPayloadGunProjectile::UPayloadGunProjectile()
{
    PrimaryComponentTick.bCanEverTick = true;
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
}

FVector UPayloadGunProjectile::Advance(const FVector& Position, FVector& Velocity, float DeltaSeconds)
{
    Velocity.Z -= GravityCm * DeltaSeconds;
    return Position + Velocity * DeltaSeconds;
}

UPayloadGunProjectile* UPayloadGunProjectile::Create(UObject* Owner, UStaticMesh* Mesh,
    const FTransform& SpawnTransform, const FVector& InitialVelocity,
    const FVector& SpinDegreesPerSecond, float Lifetime)
{
    // Owner 仅提供世界上下文与生命周期兜底（Owner 析构时组件随之销毁）。
    if (!IsValid(Owner) || !Owner->GetWorld() || !IsValid(Mesh) || Lifetime <= 0.f)
        return nullptr;

    auto* Projectile = NewObject<UPayloadGunProjectile>(Owner, NAME_None, RF_Transient);
    Projectile->Velocity = InitialVelocity;
    Projectile->Spin = SpinDegreesPerSecond;
    Projectile->Lifetime = Lifetime;
    Projectile->SetStaticMesh(Mesh);
    Projectile->RegisterComponent();
    if (!Projectile->IsRegistered())
    {
        Projectile->DestroyComponent();
        return nullptr;
    }
    // 注册后再定位：未 attach 组件的相对变换即世界变换，弹体从此脱离载具坐标。
    Projectile->SetWorldTransform(SpawnTransform);
    return Projectile;
}

void UPayloadGunProjectile::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    Age += DeltaTime;
    if (Age >= Lifetime)
    {
        DestroyComponent();
        return;
    }
    SetWorldLocation(Advance(GetComponentLocation(), Velocity, DeltaTime));
    if (!Spin.IsNearlyZero())
        SetWorldRotation(GetComponentQuat() * FQuat::MakeFromEuler(Spin * DeltaTime));
}
