#include "Payload/Devices/Gun/PayloadGunBallistics.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Payload/Devices/Gun/PayloadGunProjectile.h"

namespace
{
    const FName SocketCaseName(TEXT("SocketCase"));
    const FName SocketCoreName(TEXT("SocketCore"));
    // 弹壳出膛方向抖动幅度，cm/s，让连射抛壳不至于整齐划一。
    constexpr float EjectJitterCm = 10.f;
}

UPayloadGunBallistics* UPayloadGunBallistics::Create(
    UStaticMeshComponent* Slot, const FGunBallisticProfile& Style)
{
    if (!IsValid(Slot) || !Slot->IsRegistered())
        return nullptr;
    // 两个 mesh 都没配置 = 该型号 opt-out，静默返回。
    if (Style.CasingMesh.IsNull() && Style.BulletMesh.IsNull())
        return nullptr;

    UObject* Outer = Slot->GetOwner();
    if (!Outer)
        Outer = GetTransientPackage();
    auto* Manager = NewObject<UPayloadGunBallistics>(Outer, NAME_None, RF_Transient);
    Manager->Slot = Slot;
    Manager->Profile = Style;
    Manager->Variation.GenerateNewSeed();

    if (!Style.CasingMesh.IsNull())
    {
        Manager->CasingMesh = Style.CasingMesh.LoadSynchronous();
        if (!Manager->CasingMesh.IsValid())
            UE_LOG(LogTemp, Warning,
                TEXT("[PayloadGunBallistics] 弹壳网格加载失败: %s"),
                *Style.CasingMesh.ToString());
    }
    if (!Style.BulletMesh.IsNull())
    {
        Manager->BulletMesh = Style.BulletMesh.LoadSynchronous();
        if (!Manager->BulletMesh.IsValid())
            UE_LOG(LogTemp, Warning,
                TEXT("[PayloadGunBallistics] 弹芯网格加载失败: %s"),
                *Style.BulletMesh.ToString());
    }
    // 全部加载失败时视为未配置，避免每发空跑。
    if (!Manager->CasingMesh.IsValid() && !Manager->BulletMesh.IsValid())
        return nullptr;
    return Manager;
}

void UPayloadGunBallistics::FireRound()
{
    auto* SlotPtr = Slot.Get();
    if (!IsValid(SlotPtr))
        return;

    // 弹芯：沿 SocketCore 的 X 轴直射，无自旋。方向完全由 socket 旋转决定。
    if (auto* Mesh = BulletMesh.Get())
    {
        if (Profile.MuzzleSpeed > 0.f && SlotPtr->DoesSocketExist(SocketCoreName))
        {
            const FTransform Muzzle = SlotPtr->GetSocketTransform(SocketCoreName, RTS_World);
            SpawnProjectile(Mesh, Muzzle,
                Muzzle.GetRotation().GetForwardVector() * Profile.MuzzleSpeed,
                FVector::ZeroVector);
        }
    }

    // 弹壳：从 SocketCase 沿 socket 朝向的右/上分量抛出 + 随机抖动与自旋。
    if (auto* Mesh = CasingMesh.Get())
    {
        if (SlotPtr->DoesSocketExist(SocketCaseName))
        {
            const FTransform Port = SlotPtr->GetSocketTransform(SocketCaseName, RTS_World);
            const FRotator Orientation = Port.GetRotation().Rotator();
            const FVector Jitter(
                Variation.FRandRange(-EjectJitterCm, EjectJitterCm),
                Variation.FRandRange(-EjectJitterCm, EjectJitterCm), 0.f);
            SpawnProjectile(Mesh, Port,
                Orientation.RotateVector(FVector(0.f, Profile.EjectRight, Profile.EjectUp)) + Jitter,
                Profile.Spin);
        }
    }

    EnforceAliveLimit();
}

void UPayloadGunBallistics::SpawnProjectile(UStaticMesh* Mesh, const FTransform& SpawnTransform,
    const FVector& InitialVelocity, const FVector& SpinDegreesPerSecond)
{
    auto* SlotPtr = Slot.Get();
    UObject* Owner = SlotPtr ? SlotPtr->GetOwner() : nullptr;
    if (!Owner)
        return;
    if (auto* Projectile = UPayloadGunProjectile::Create(Owner, Mesh, SpawnTransform,
        InitialVelocity, SpinDegreesPerSecond, Profile.Lifetime))
        Alive.Add(Projectile);
}

void UPayloadGunBallistics::EnforceAliveLimit()
{
    // 先清掉已到寿命自毁的死引用，再按 FIFO 淘汰超限的存活弹体。
    Alive.RemoveAll([](const TWeakObjectPtr<UPayloadGunProjectile>& Projectile)
    {
        return !Projectile.IsValid();
    });
    while (Alive.Num() > FMath::Max(Profile.MaxAlive, 0))
    {
        if (auto* Oldest = Alive[0].Get())
            Oldest->DestroyComponent();
        Alive.RemoveAt(0);
    }
}

void UPayloadGunBallistics::Remove()
{
    for (const TWeakObjectPtr<UPayloadGunProjectile>& Weak : Alive)
        if (auto* Projectile = Weak.Get())
            Projectile->DestroyComponent();
    Alive.Reset();
}
