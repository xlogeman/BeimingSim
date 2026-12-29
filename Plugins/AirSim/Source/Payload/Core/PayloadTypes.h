#pragma once

#include "CoreMinimal.h"
#include "Misc/TVariant.h"

enum class EPayloadWorkState : uint8 { Idle, Active, Fault };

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
