#pragma once

#include "Payload/Devices/Gun/PayloadGunDevice.h"
#include "PayloadAk47Device.generated.h"

// AK-47 型号，当前仅使用类别公共行为。
UCLASS(Transient)
class AIRSIM_API UPayloadAk47Device : public UPayloadGunDevice
{
    GENERATED_BODY()
};
