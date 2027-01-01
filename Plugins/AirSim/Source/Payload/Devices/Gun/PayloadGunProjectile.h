#pragma once

#include "Components/StaticMeshComponent.h"
#include "PayloadGunProjectile.generated.h"

// 一次性弹道视觉弹体，弹壳与弹芯共用：Chaos 物理模拟，重力/落地/弹跳由引擎
// 处理。碰撞走专用通道 DetachedPayload（ECC_GameTraceChannel1，与
// DefaultEngine.ini 对应），载具各部件对该通道 Ignore——弹体从机身上释放
// 时不会撞击飞机，但正常落在地面与其他场景物体上。
// Age 超时自毁，与 UPayloadGunVisualRecoil 同为瞬态组件模式。
UCLASS(Transient)
class UPayloadGunProjectile : public UStaticMeshComponent
{
    GENERATED_BODY()

public:
    UPayloadGunProjectile();

    // 独立注册为世界组件并开物理。Lifetime<=0 或 mesh 无效时返回 nullptr
    // （调用方 opt-out）。bUseCCD 用于高速弹芯，防止逐帧位移穿透薄地面。
    static UPayloadGunProjectile* Create(UObject* Owner, UStaticMesh* Mesh,
        const FTransform& SpawnTransform, const FVector& InitialVelocity,
        const FVector& SpinDegreesPerSecond, float Lifetime, bool bUseCCD);

    // Tick 只做寿命计时：运动全部交给物理引擎。
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

private:
    float Age = 0.f;
    float Lifetime = 0.f;
};
