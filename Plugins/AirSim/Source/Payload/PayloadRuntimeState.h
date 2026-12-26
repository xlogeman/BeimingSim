#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetUserData.h"
#include "PayloadRuntimeState.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

enum class EPayloadWorkState : uint8 { Idle, Active, Fault };

// Game-thread only. Each mounted slot owns one transient instance, never the shared mesh.
UCLASS(Transient)
class AIRSIM_API UPayloadRuntimeState : public UAssetUserData
{
    GENERATED_BODY()
public:
    static UPayloadRuntimeState* Resolve(UStaticMeshComponent* Slot, bool bReplace = false);
    FGuid GetInstanceId() const { return InstanceId; }
    EPayloadWorkState GetState() const { return State; }
    const TCHAR* StateName() const;
    void SetState(EPayloadWorkState Value);

private:
    FGuid InstanceId;
    TWeakObjectPtr<UStaticMesh> Mesh;
    EPayloadWorkState State = EPayloadWorkState::Idle;
};
