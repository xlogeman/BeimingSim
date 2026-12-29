#pragma once

#include "CoreMinimal.h"

struct FPayloadSlotSnapshot
{
    FString SlotName;
    bool bMounted = false;
    FString AssetName;
    float MassKg = 0.f;
    FString Type = TEXT("none");
    FString DeviceId;
    FString DisplayName;
    FGuid InstanceId;
    FString State = TEXT("none");
};
