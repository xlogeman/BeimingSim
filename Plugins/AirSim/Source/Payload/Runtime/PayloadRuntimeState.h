#pragma once

#include "CoreMinimal.h"
#include "Payload/Core/PayloadTypes.h"
#include "Engine/AssetUserData.h"
#include "Engine/EngineTypes.h"
#include "PayloadRuntimeState.generated.h"

class UStaticMesh;
class UPayloadDeviceBase;
class APawn;
class UStaticMeshComponent;

// 仅限游戏线程。每个存活宿主持有一个独立瞬态实例，绝不共享网格体。
UCLASS(Transient)
class AIRSIM_API UPayloadRuntimeState : public UAssetUserData
{
    GENERATED_BODY()
public:
    // 只读查询。网格体没有对应存活安装时不返回运行时。
    static const UPayloadRuntimeState* FindBySlot(UStaticMeshComponent* Slot);
    static UPayloadRuntimeState* Initialize(UStaticMeshComponent* Slot, bool bReplace = false);
    // 分离只更换宿主，不结束设备生命周期。
    static bool TransferOnDetach(UStaticMeshComponent* Slot, UStaticMeshComponent* Body);
    bool IsDetached() const { return bDetachedHost; }
    static void Release(UStaticMeshComponent* Slot);
    static UPayloadRuntimeState* Find(const APawn* Pawn, const FGuid& Id);
    UPayloadDeviceBase* GetDevice() const;
    FGuid GetInstanceId() const { return InstanceId; }
    EPayloadWorkState GetState() const { return State; }
    const TCHAR* StateName() const;
    void SetState(EPayloadWorkState Value);

private:
    UFUNCTION()
    void OwnerEnded(AActor* Actor, EEndPlayReason::Type Reason);
    UPROPERTY(Transient)
    TObjectPtr<UPayloadDeviceBase> Device;
    bool bDetachedHost = false;
    FGuid InstanceId;
    TWeakObjectPtr<UStaticMesh> Mesh;
    EPayloadWorkState State = EPayloadWorkState::Idle;
};
