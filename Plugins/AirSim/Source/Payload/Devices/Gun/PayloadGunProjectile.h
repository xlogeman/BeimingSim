#pragma once

#include "Components/StaticMeshComponent.h"
#include "PayloadGunProjectile.generated.h"

// 一次性弹道视觉弹体，弹壳与弹芯共用：不 attach 任何父级，注册后即独立世界
// 组件，不跟随载具运动。手动积分重力与自旋（不走 Chaos 物理：弹芯速度高、
// 体积小，物理模拟需 CCD 且昂贵），Age 超时自毁，与 UPayloadGunVisualRecoil
// 同为瞬态组件模式。
UCLASS(Transient)
class UPayloadGunProjectile : public UStaticMeshComponent
{
    GENERATED_BODY()

public:
    UPayloadGunProjectile();

    // 纯函数抛体积分：返回下一帧位置，Velocity 原地扣减重力分量。
    // 独立成函数供测试直接推步，不依赖真实组件与世界。
    static FVector Advance(const FVector& Position, FVector& Velocity, float DeltaSeconds);

    // 独立注册为世界组件。Lifetime<=0 或 mesh 无效时返回 nullptr（调用方 opt-out）。
    static UPayloadGunProjectile* Create(UObject* Owner, UStaticMesh* Mesh,
        const FTransform& SpawnTransform, const FVector& InitialVelocity,
        const FVector& SpinDegreesPerSecond, float Lifetime);

    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

private:
    FVector Velocity = FVector::ZeroVector;
    FVector Spin = FVector::ZeroVector; // deg/s，弹芯传零值即可。
    float Age = 0.f;
    float Lifetime = 0.f;
};
