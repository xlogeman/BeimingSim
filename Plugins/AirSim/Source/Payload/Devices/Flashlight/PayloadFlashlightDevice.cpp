#include "Payload/Devices/Flashlight/PayloadFlashlightDevice.h"

#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"

void UPayloadFlashlightDevice::OnMounted()
{
    FPayloadPropertyDefinition Switch;
    Switch.DefaultValue.Set<bool>(false);
    RegisterProperty(TEXT("enabled"), Switch);
    auto AddNumber = [this](const TCHAR* Name, double Initial, double Min, double Max, const TCHAR* Unit)
    {
        FPayloadPropertyDefinition Def;
        Def.DefaultValue.Set<double>(Initial);
        Def.Min = Min;
        Def.Max = Max;
        Def.Unit = Unit;
        RegisterProperty(Name, Def);
    };
    AddNumber(TEXT("intensity"), 3000., 0., 10000., TEXT("lm"));
    AddNumber(TEXT("outer_cone_angle"), 16., 1., 80., TEXT("deg"));
    AddNumber(TEXT("temperature"), 5500., 1000., 12000., TEXT("K"));
    SetPropertyValidator([this](const FPayloadValues&) -> FPayloadResult
    {
        if (!IsValid(Light) || !Light->IsRegistered())
            return { EPayloadErrorCode::DeviceFault, {} };
        return {};
    });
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
    Light->SetAttenuationRadius(10000.f);
    Light->SetUseTemperature(true);
    Light->SetCastShadows(true);
    ApplySettings();
    Light->RegisterComponent();
    if (!Light->IsRegistered())
        SetWorkState(EPayloadWorkState::Fault);
}

void UPayloadFlashlightDevice::OnPropertiesChanged(const FPayloadValues&)
{
    ApplySettings();
}

void UPayloadFlashlightDevice::ApplySettings()
{
    // 首次挂载、参数修改和分离后重建都使用同一份已校验的属性。
    const auto& Settings = Values();
    const bool bEnabled = Settings.FindChecked(TEXT("enabled")).Get<bool>();
    const float Angle = static_cast<float>(Settings.FindChecked(TEXT("outer_cone_angle")).Get<double>());
    Light->SetOuterConeAngle(Angle);
    Light->SetInnerConeAngle(Angle * 0.5f);
    Light->SetIntensity(static_cast<float>(Settings.FindChecked(TEXT("intensity")).Get<double>()));
    Light->SetTemperature(static_cast<float>(Settings.FindChecked(TEXT("temperature")).Get<double>()));
    Light->SetVisibility(bEnabled);
    SetWorkState(bEnabled ? EPayloadWorkState::Active : EPayloadWorkState::Idle);
}
