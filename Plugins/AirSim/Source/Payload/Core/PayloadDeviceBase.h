#pragma once

#include "CoreMinimal.h"
#include "Payload/Core/PayloadCapabilities.h"
#include "PayloadDeviceBase.generated.h"

class APawn;
class UStaticMeshComponent;
class UPayloadRuntimeState;

// Game thread only. The base implementation mounts idle, with no capabilities.
UCLASS(Transient)
class AIRSIM_API UPayloadDeviceBase : public UObject
{
    GENERATED_BODY()
public:
    FPayloadResult GetCapabilities(FPayloadCapabilities& Out) const;
    FPayloadResult GetProperties(FPayloadValues& Out) const;
    FPayloadResult SetProperties(const FPayloadValues& Changes);
    FPayloadResult ExecuteAction(const FString& Name, const FPayloadValues& Params = {});

protected:
    // Host follows the physical device. Slot and vehicle access end at separation.
    UStaticMeshComponent* GetHostComponent() const;
    bool IsDetached() const;
    bool IsMounted() const;
    UStaticMeshComponent* GetSlotComponent() const;
    APawn* GetVehiclePawn() const;
    FGuid GetInstanceId() const;
    bool SetWorkState(EPayloadWorkState State);

    using FAction = TFunction<FPayloadResult(const FPayloadValues&)>;
    // Optional, side-effect-free check of the complete proposed state before committing a batch.
    using FPropertyValidator = TFunction<FPayloadResult(const FPayloadValues&)>;
    void SetPropertyValidator(FPropertyValidator Validator) { ValidateProperties = MoveTemp(Validator); }
    bool RegisterProperty(const FString& Name, const FPayloadPropertyDefinition& Definition);
    bool RegisterAction(const FString& Name, const FPayloadActionDefinition& Definition, FAction Handler);
    virtual void OnMounted() {}
    virtual void OnUnmounted() {}
    // Host has changed. State and resources remain live until final release.
    virtual void OnDetached() {}
    virtual void OnPropertiesChanged(const FPayloadValues& Changes) {}
    // Device-side updates may also publish read-only telemetry.
    FPayloadResult Publish(const FString& Name, const FPayloadValue& Value);
    const FPayloadValues& Values() const { return Current; }

private:
    friend class UPayloadRuntimeState;
    friend class FPayloadCapabilityTest;
    UPayloadRuntimeState* LiveRuntime() const;
    UPayloadRuntimeState* MountedRuntime() const;
    FPayloadCapabilities Capabilities;
    FPayloadValues Current;
    FPropertyValidator ValidateProperties;
    TMap<FString, FAction> Handlers;
};
