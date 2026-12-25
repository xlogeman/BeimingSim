#pragma once

#include "CoreMinimal.h"
#include "SettingsPageBase.h"
#include "VideoSettingsPage.generated.h"

/**
 * 视频设置页（占位）：具体项暂未实现，
 * 先展示"待开发"提示，后续功能恢复时在此页继续扩展。
 */
UCLASS()
class BEIMINGSIM_API UVideoSettingsPage : public USettingsPageBase
{
    GENERATED_BODY()

protected:
    virtual UWidget* BuildContent() override;
    virtual void LoadFromSettings() override;
    virtual void ApplySettings() override;
    virtual void ApplyDefaults() override;
};
