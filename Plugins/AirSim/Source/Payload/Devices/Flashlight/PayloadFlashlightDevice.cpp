#include "Payload/Devices/Flashlight/PayloadFlashlightDevice.h"
#include "Components/SpotLightComponent.h"

UPayloadFlashlightDevice::UPayloadFlashlightDevice()
{
    Model.Socket = FName(TEXT("LightSocket"));
    Model.bEnabled = false;
    Model.Intensity = { 3000., 0., 10000. };
    Model.AttenuationRadius = 10000.f;
    Model.bCastShadows = true;
}

void UPayloadFlashlightDevice::RegisterModelProperties()
{
    AddNumber(TEXT("outer_cone_angle"), { 16., 1., 80. }, TEXT("deg"));
    AddNumber(TEXT("temperature"), { 5500., 1000., 12000. }, TEXT("K"));
}

void UPayloadFlashlightDevice::ApplyModelSettings(USpotLightComponent& Component)
{
    const float Angle = static_cast<float>(Values().FindChecked(TEXT("outer_cone_angle")).Get<double>());
    Component.SetOuterConeAngle(Angle);
    Component.SetInnerConeAngle(Angle * 0.5f);
    Component.SetUseTemperature(true);
    Component.SetTemperature(static_cast<float>(Values().FindChecked(TEXT("temperature")).Get<double>()));
}
