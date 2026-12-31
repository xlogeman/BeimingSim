#pragma once

#include "Payload/Core/PayloadDeviceBase.h"
#include "PayloadLightDevice.generated.h"

class USpotLightComponent;

struct FPayloadLightProfile
{
    enum class EAccess { Unsupported, ReadOnly, Writable };

    struct FRange
    {
        double Initial, Min, Max;
        EAccess Access = EAccess::Writable;
    };

    FName Socket;
    bool bEnabled;
    FRange Intensity;
    float AttenuationRadius;
    bool bCastShadows;
    EAccess SwitchAccess = EAccess::Writable;
};

// 使用聚光灯组件的灯具共用属性、挂载和分离逻辑。
UCLASS(Transient)
class AIRSIM_API UPayloadLightDevice : public UPayloadDeviceBase
{
    GENERATED_BODY()

public:
    static UPayloadLightDevice* Create(UObject* Outer, const FPayloadLightProfile& Profile);

protected:
    virtual void OnMounted() override;
    virtual void OnDetached() override;
    virtual void OnUnmounted() override;

    virtual void OnPropertiesChanged(const FPayloadValues& Changes) override;

    void AddNumber(const TCHAR* Name, const FPayloadLightProfile::FRange& Range, const TCHAR* Unit);
    virtual void RegisterModelProperties() {}
    virtual void ApplyModelSettings(USpotLightComponent& Component) {}
    FPayloadLightProfile Model{};

private:

    void ApplySettings();
    void BindLight();
    void ReleaseLight();

    UPROPERTY(Transient)
    TObjectPtr<USpotLightComponent> Light;
};
