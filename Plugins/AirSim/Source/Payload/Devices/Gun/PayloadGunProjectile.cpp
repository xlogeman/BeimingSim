#include "Payload/Devices/Gun/PayloadGunProjectile.h"

#include "Engine/World.h"

namespace
{
    // 与 DefaultEngine.ini 的 DetachedPayload 通道对应（同 BeimingPayload
    // 落体方案）：弹体在此通道上，载具各部件对该通道 Ignore。
    constexpr ECollisionChannel ProjectilePayloadChannel = ECC_GameTraceChannel1;
}

UPayloadGunProjectile::UPayloadGunProjectile()
{
    PrimaryComponentTick.bCanEverTick = true;
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
}

UPayloadGunProjectile* UPayloadGunProjectile::Create(UObject* Owner, UStaticMesh* Mesh,
    const FTransform& SpawnTransform, const FVector& InitialVelocity,
    const FVector& SpinDegreesPerSecond, float Lifetime, bool bUseCCD)
{
    // Owner 提供世界上下文与生命周期兜底（Owner 析构时组件随之销毁）。
    if (!IsValid(Owner) || !Owner->GetWorld() || !IsValid(Mesh) || Lifetime <= 0.f)
        return nullptr;

    // 顺序关键（与 BeimingPayload 落体一致）：先 Movable，再装网格体（BodyInstance
    // 按动态体创建），最后开碰撞与物理——若按静态体创建后再开物理，BodyInstance
    // 可能仍是静态体，表现为弹体悬停原地不动。
    auto* Projectile = NewObject<UPayloadGunProjectile>(Owner, NAME_None, RF_Transient);
    Projectile->Lifetime = Lifetime;
    Projectile->SetMobility(EComponentMobility::Movable);
    Projectile->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Projectile->SetStaticMesh(Mesh);
    Projectile->SetCollisionObjectType(ProjectilePayloadChannel);
    Projectile->SetCollisionResponseToAllChannels(ECR_Block);
    Projectile->RegisterComponent();
    if (!Projectile->IsRegistered())
    {
        Projectile->DestroyComponent();
        return nullptr;
    }
    // 注册后定位：未 attach 组件的相对变换即世界变换，弹体从此脱离载具坐标。
    Projectile->SetWorldTransform(SpawnTransform);
    Projectile->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Projectile->SetEnableGravity(true);
    Projectile->SetLinearDamping(0.f);
    if (bUseCCD)
        Projectile->SetUseCCD(true);
    Projectile->SetSimulatePhysics(true);
    Projectile->SetPhysicsLinearVelocity(InitialVelocity, false);
    Projectile->SetPhysicsAngularVelocityInDegrees(SpinDegreesPerSecond, false);
    return Projectile;
}

void UPayloadGunProjectile::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    Age += DeltaTime;
    if (Age >= Lifetime)
        DestroyComponent();
}
