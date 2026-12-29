#include "Payload/Devices/Flashlight/PayloadFlashlightDevice.h"

#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"

void UPayloadFlashlightDevice::OnMounted()
{
    BindLight();
}

void UPayloadFlashlightDevice::OnDetached()
{
    // 分离后宿主换成独立物理实体，灯光也必须归新 Actor 所有。
    ReleaseLight();
    BindLight();
}

void UPayloadFlashlightDevice::OnUnmounted()
{
    ReleaseLight();
}

void UPayloadFlashlightDevice::ReleaseLight()
{
    if (IsValid(Light))
        Light->DestroyComponent();
    Light = nullptr;
}

void UPayloadFlashlightDevice::BindLight()
{
    static const FName Socket(TEXT("LightSocket"));
    auto* Host = GetHostComponent();
    auto* Owner = IsValid(Host) ? Host->GetOwner() : nullptr;
    if (!IsValid(Owner) || !Host->DoesSocketExist(Socket))
    {
        UE_LOG(LogTemp, Warning, TEXT("Flashlight: invalid owner or missing LightSocket on %s"), *GetNameSafe(Host));
        SetWorkState(EPayloadWorkState::Fault);
        return;
    }

    Light = NewObject<USpotLightComponent>(Owner, NAME_None, RF_Transient | RF_DuplicateTransient);
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetupAttachment(Host, Socket);
    Light->SetIntensityUnits(ELightUnits::Lumens);
    Light->SetIntensity(3000.f);
    Light->SetAttenuationRadius(10000.f);
    Light->SetInnerConeAngle(8.f);
    Light->SetOuterConeAngle(16.f);
    Light->SetUseTemperature(true);
    Light->SetTemperature(5500.f);
    Light->SetCastShadows(true);
    Light->SetVisibility(true);
    Light->RegisterComponent();
    SetWorkState(Light->IsRegistered() ? EPayloadWorkState::Active : EPayloadWorkState::Fault);
}
