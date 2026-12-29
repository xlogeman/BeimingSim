#pragma once

#include "CoreMinimal.h"
#include "Misc/TVariant.h"
#include "PayloadDeviceBase.generated.h"

class UPayloadRuntimeState;
using FPayloadValue = TVariant<bool, int32, double, FString>;
using FPayloadValues = TMap<FString, FPayloadValue>;

enum class EPayloadErrorCode : uint8
{
    Ok, DeviceNotFound, StaleInstance, UnsupportedProperty, UnsupportedAction,
    ReadOnlyProperty, InvalidParameter, OutOfRange, DeviceBusy, DeviceFault, InternalError
};

struct FPayloadResult
{
    EPayloadErrorCode Code = EPayloadErrorCode::Ok;
    FString Field;
    bool IsOk() const { return Code == EPayloadErrorCode::Ok; }
};

struct FPayloadPropertyDefinition
{
    FPayloadValue DefaultValue; // The variant also defines the required type.
    TOptional<double> Min;
    TOptional<double> Max;
    bool bWritable = true;
    FString Unit;
};

struct FPayloadActionDefinition
{
    TMap<FString, FPayloadPropertyDefinition> Parameters; // All required.
};

struct FPayloadCapabilities
{
    static constexpr int32 ProtocolVersion = 1;
    TMap<FString, FPayloadPropertyDefinition> Properties;
    TMap<FString, FPayloadActionDefinition> Actions;
};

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
    using FAction = TFunction<FPayloadResult(const FPayloadValues&)>;
    // Optional, side-effect-free check of the complete proposed state before committing a batch.
    using FPropertyValidator = TFunction<FPayloadResult(const FPayloadValues&)>;
    void SetPropertyValidator(FPropertyValidator Validator) { ValidateProperties = MoveTemp(Validator); }
    bool RegisterProperty(const FString& Name, const FPayloadPropertyDefinition& Definition);
    bool RegisterAction(const FString& Name, const FPayloadActionDefinition& Definition, FAction Handler);
    virtual void OnMounted() {}
    virtual void OnUnmounted() {}
    virtual void OnDetached() { OnUnmounted(); }
    virtual void OnPropertiesChanged(const FPayloadValues& Changes) {}
    // Device-side updates may also publish read-only telemetry.
    FPayloadResult Publish(const FString& Name, const FPayloadValue& Value);
    const FPayloadValues& Values() const { return Current; }

private:
    friend class UPayloadRuntimeState;
    friend class FPayloadCapabilityTest;
    bool IsMounted() const;
    FPayloadCapabilities Capabilities;
    FPayloadValues Current;
    FPropertyValidator ValidateProperties;
    TMap<FString, FAction> Handlers;
};
