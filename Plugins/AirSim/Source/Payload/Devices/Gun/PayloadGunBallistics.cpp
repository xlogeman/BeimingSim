#include "Payload/Devices/Gun/PayloadGunBallistics.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Payload/Devices/Gun/PayloadGunProjectile.h"

namespace
{
    const FName SocketCaseName(TEXT("SocketCase"));
    const FName SocketCoreName(TEXT("SocketCore"));
    // 与 DefaultEngine.ini 的 DetachedPayload 通道对应（同 BeimingPayload
    // 落体方案）：弹体在此通道上，载具各部件对该通道 Ignore，从而弹体不撞飞机。
    constexpr ECollisionChannel PayloadChannel = ECC_GameTraceChannel1;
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

    // 载具全部部件（含后挂载的插槽网格体）对弹体通道 Ignore：幂等操作，
    // 每发重刷一次以保证新挂载的外设也被覆盖。方向是"飞机忽略弹体通道"
    // 而非弹体忽略飞机——物理模拟的逐 Actor 忽略不可靠，通道过滤才是
    // 刚体接触的正确过滤层。
    if (auto* Aircraft = SlotPtr->GetOwner())
    {
        TInlineComponentArray<UPrimitiveComponent*> AircraftParts;
        Aircraft->GetComponents<UPrimitiveComponent>(AircraftParts, true);
        for (UPrimitiveComponent* Part : AircraftParts)
        {
            if (IsValid(Part))
                Part->SetCollisionResponseToChannel(PayloadChannel, ECR_Ignore);
        }
    }

    // 弹芯：沿 SocketCore 的 X 轴直射，无自旋，高速走 CCD 防穿透薄地面。
    if (auto* Mesh = BulletMesh.Get())
    {
        if (Profile.MuzzleSpeed > 0.f && SlotPtr->DoesSocketExist(SocketCoreName))
        {
            const FTransform Muzzle = SlotPtr->GetSocketTransform(SocketCoreName, RTS_World);
            SpawnProjectile(Mesh, Muzzle,
                Muzzle.GetRotation().GetForwardVector() * Profile.MuzzleSpeed,
                FVector::ZeroVector, /*bUseCCD=*/true);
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
                Profile.Spin, /*bUseCCD=*/false);
        }
    }

    EnforceAliveLimit();
}

void UPayloadGunBallistics::SpawnProjectile(UStaticMesh* Mesh, const FTransform& SpawnTransform,
    const FVector& InitialVelocity, const FVector& SpinDegreesPerSecond, bool bUseCCD)
{
    auto* SlotPtr = Slot.Get();
    UObject* Owner = SlotPtr ? SlotPtr->GetOwner() : nullptr;
    if (!Owner)
        return;
    if (auto* Projectile = UPayloadGunProjectile::Create(Owner, Mesh, SpawnTransform,
        InitialVelocity, SpinDegreesPerSecond, Profile.Lifetime, bUseCCD))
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
