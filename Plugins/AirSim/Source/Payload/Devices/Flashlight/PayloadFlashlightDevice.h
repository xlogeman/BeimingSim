#pragma once

#include "Payload/Core/PayloadDeviceBase.h"
#include "PayloadFlashlightDevice.generated.h"

class USpotLightComponent;

UCLASS(Transient)
class AIRSIM_API UPayloadFlashlightDevice : public UPayloadDeviceBase
{
    GENERATED_BODY()

protected:
    virtual void OnMounted() override;
    virtual void OnDetached() override;
    virtual void OnUnmounted() override;

    virtual void OnPropertiesChanged(const FPayloadValues& Changes) override;

private:
    void ApplySettings();
    void BindLight();
    void ReleaseLight();

    UPROPERTY(Transient)
    TObjectPtr<USpotLightComponent> Light;
};
