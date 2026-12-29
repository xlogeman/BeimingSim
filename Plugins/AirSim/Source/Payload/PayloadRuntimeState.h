#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetUserData.h"
#include "Engine/EngineTypes.h"
#include "PayloadRuntimeState.generated.h"

class UStaticMesh;
class UPayloadDeviceBase;
class APawn;
class UStaticMeshComponent;

enum class EPayloadWorkState : uint8 { Idle, Active, Fault };

// Game-thread only. Each mounted slot owns one transient instance, never the shared mesh.
UCLASS(Transient)
class AIRSIM_API UPayloadRuntimeState : public UAssetUserData
{
    GENERATED_BODY()
public:
    // Read-only. A mesh without a matching live installation has no runtime.
    static const UPayloadRuntimeState* FindBySlot(UStaticMeshComponent* Slot);
    static UPayloadRuntimeState* Initialize(UStaticMeshComponent* Slot, bool bReplace = false);
    static void Release(UStaticMeshComponent* Slot, bool bDetached = false);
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
    FGuid InstanceId;
    TWeakObjectPtr<UStaticMesh> Mesh;
    EPayloadWorkState State = EPayloadWorkState::Idle;
};
