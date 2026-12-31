#pragma once

#include "Payload/Devices/Light/PayloadLightDevice.h"
#include "PayloadFlashlightDevice.generated.h"

UCLASS(Transient)
class AIRSIM_API UPayloadFlashlightDevice : public UPayloadLightDevice
{
    GENERATED_BODY()

public:
    UPayloadFlashlightDevice();

protected:
    virtual void RegisterModelProperties() override;
    virtual void ApplyModelSettings(USpotLightComponent& Component) override;
};
