#pragma once

#include "CoreMinimal.h"
#include "SettingsPageBase.h"
#include "AudioSettingsPage.generated.h"

class UVerticalBox;

/** 音频设置页（功能待实现，暂显示占位提示）。 */
UCLASS()
class BEIMINGSIM_API UAudioSettingsPage : public USettingsPageBase
{
    GENERATED_BODY()

protected:
    virtual UWidget* BuildContent() override;
};
