#pragma once

#include "CoreMinimal.h"
#include "SettingsPageBase.h"
#include "ControlSettingsPage.generated.h"

class UVerticalBox;

/** 操作设置页（功能待实现，暂显示占位提示）。 */
UCLASS()
class BEIMINGSIM_API UControlSettingsPage : public USettingsPageBase
{
    GENERATED_BODY()

protected:
    virtual UWidget* BuildContent() override;
};
