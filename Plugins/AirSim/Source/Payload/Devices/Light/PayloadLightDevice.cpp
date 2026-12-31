#include "Payload/Devices/Light/PayloadLightDevice.h"

#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"

UPayloadLightDevice* UPayloadLightDevice::Create(UObject* Outer, const FPayloadLightProfile& Profile)
{
    auto* Device = NewObject<UPayloadLightDevice>(Outer, NAME_None, RF_Transient);
    Device->Model = Profile;
    return Device;
}

using ELightPropertyAccess = FPayloadLightProfile::EAccess;

void UPayloadLightDevice::AddNumber(const TCHAR* Name, const FPayloadLightProfile::FRange& Range, const TCHAR* Unit)
{
    if (Range.Access == ELightPropertyAccess::Unsupported)
        return;
    FPayloadPropertyDefinition Def;
    Def.bWritable = Range.Access == ELightPropertyAccess::Writable;
    Def.DefaultValue.Set<double>(Range.Initial);
    Def.Min = Range.Min;
    Def.Max = Range.Max;
    Def.Unit = Unit;
    RegisterProperty(Name, Def);
}

void UPayloadLightDevice::OnMounted()
{
    if (Model.SwitchAccess != ELightPropertyAccess::Unsupported)
    {
        FPayloadPropertyDefinition Switch;
        Switch.DefaultValue.Set<bool>(Model.bEnabled);
        Switch.bWritable = Model.SwitchAccess == ELightPropertyAccess::Writable;
        RegisterProperty(TEXT("enabled"), Switch);
    }
    AddNumber(TEXT("intensity"), Model.Intensity, TEXT("lm"));
    RegisterModelProperties();
    SetPropertyValidator([this](const FPayloadValues&) -> FPayloadResult
    {
        if (!IsValid(Light) || !Light->IsRegistered())
            return { EPayloadErrorCode::DeviceFault, {} };
        return {};
    });
    BindLight();
}

void UPayloadLightDevice::OnDetached()
{
    // 分离后宿主换成独立物理实体，灯光也必须归新 Actor 所有。
    ReleaseLight();
    BindLight();
}

void UPayloadLightDevice::OnUnmounted()
{
    ReleaseLight();
}

void UPayloadLightDevice::ReleaseLight()
{
    if (IsValid(Light))
        Light->DestroyComponent();
    Light = nullptr;
}

void UPayloadLightDevice::BindLight()
{
    const FName Socket = Model.Socket;
    auto* Host = GetHostComponent();
    auto* Owner = IsValid(Host) ? Host->GetOwner() : nullptr;
    if (!IsValid(Owner) || !Host->DoesSocketExist(Socket))
    {
        UE_LOG(LogTemp, Warning, TEXT("Light: invalid owner or missing socket %s on %s"), *Socket.ToString(), *GetNameSafe(Host));
        SetWorkState(EPayloadWorkState::Fault);
        return;
    }

    Light = NewObject<USpotLightComponent>(Owner, NAME_None, RF_Transient | RF_DuplicateTransient);
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetupAttachment(Host, Socket);
    Light->SetIntensityUnits(ELightUnits::Lumens);
    Light->SetAttenuationRadius(Model.AttenuationRadius);
    Light->SetCastShadows(Model.bCastShadows);
    ApplySettings();
    Light->RegisterComponent();
    if (!Light->IsRegistered())
        SetWorkState(EPayloadWorkState::Fault);
}

void UPayloadLightDevice::OnPropertiesChanged(const FPayloadValues&)
{
    ApplySettings();
}

void UPayloadLightDevice::ApplySettings()
{
    // 首次挂载、参数修改和分离后重建都使用同一份已校验的属性。
    const auto& Settings = Values();
    const auto* Enabled = Settings.Find(TEXT("enabled"));
    const auto* Intensity = Settings.Find(TEXT("intensity"));
    const bool bEnabled = Enabled ? Enabled->Get<bool>() : Model.bEnabled;
    Light->SetIntensity(static_cast<float>(Intensity ? Intensity->Get<double>() : Model.Intensity.Initial));
    ApplyModelSettings(*Light);
    Light->SetVisibility(bEnabled);
    SetWorkState(bEnabled ? EPayloadWorkState::Active : EPayloadWorkState::Idle);
}
