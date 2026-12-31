#pragma once

#include "Payload/Core/PayloadDeviceBase.h"
#include "PayloadGunDevice.generated.h"

// 枪械类别基类，挂载生命周期沿用公共外设实现。
UCLASS(Abstract, Transient)
class AIRSIM_API UPayloadGunDevice : public UPayloadDeviceBase
{
    GENERATED_BODY()
};
