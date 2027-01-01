#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "UObject/Object.h"
#include "UObject/SoftObjectPtr.h"
#include "PayloadGunBallistics.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UPayloadGunProjectile;

// 弹道视觉参数。零值 opt-out：mesh 未配置或速度为零的型号不生成弹壳/弹芯，
// 与 FGunVisualRecoilProfile 的惯例一致——只有显式覆盖的型号（当前 AK-47）生效。
struct FGunBallisticProfile
{
    // 资产路径，如 /Game/Payload/Gun/Ak47/Ak47-Case_Mesh.Ak47-Case_Mesh。
    TSoftObjectPtr<UStaticMesh> CasingMesh;
    TSoftObjectPtr<UStaticMesh> BulletMesh;
    // 视觉弹速 cm/s。真实 AK 弹速约 71500，按场景尺度取值才能看清抛物线。
    float MuzzleSpeed = 0.f;
    // 弹壳出膛初速（socket 朝向坐标系的右/上分量）cm/s。
    float EjectRight = 0.f;
    float EjectUp = 0.f;
    // 单个弹体存活时长（秒），超时自毁。观察期先放宽，实测满意后再收紧。
    float Lifetime = 20.f;
    // 弹壳自旋角速度 deg/s（弹芯置零）。
    FVector Spin = FVector::ZeroVector;
    // 同时存活弹体上限，超出时 FIFO 销毁最老的。
    int32 MaxAlive = 256;
};

// 渲染层弹道视觉管理器：每发一次生成弹壳 + 弹芯两个瞬态弹体，不进 RPC 协议
// 与遥测。挂载时创建（OnMounted），分离/卸载经 StopPresentation 调 Remove()。
// 插槽缺失或网格加载失败时对应弹种静默跳过，不影响开火主流程。
UCLASS(Transient)
class UPayloadGunBallistics : public UObject
{
    GENERATED_BODY()

public:
    // Profile 未配置任何 mesh 时返回 nullptr（型号 opt-out）。
    static UPayloadGunBallistics* Create(UStaticMeshComponent* Slot, const FGunBallisticProfile& Style);

    // 单发视觉：弹芯沿 SocketCore 的 X 轴直射，弹壳从 SocketCase 抛出并自旋。
    void FireRound();
    // 销毁全部存活弹体（分离/卸载时调用；已飞出的弹体不追杀，仅清引用）。
    void Remove();

private:
    void SpawnProjectile(UStaticMesh* Mesh, const FTransform& SpawnTransform,
        const FVector& InitialVelocity, const FVector& SpinDegreesPerSecond, bool bUseCCD);
    // 清理已自毁的死引用，超出 MaxAlive 时 FIFO 销毁最老的。
    void EnforceAliveLimit();

    TWeakObjectPtr<UStaticMeshComponent> Slot;
    FGunBallisticProfile Profile;
    TWeakObjectPtr<UStaticMesh> CasingMesh;
    TWeakObjectPtr<UStaticMesh> BulletMesh;
    TArray<TWeakObjectPtr<UPayloadGunProjectile>> Alive;
    FRandomStream Variation;
};
