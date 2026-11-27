#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateTypes.h"
#include "Config/Types/SimSettingsTypes.h"
#include "SimSettingsParamRowWidget.generated.h"

class UCheckBox;
class UEditableTextBox;
class UTextBlock;

/** settings 参数行共享的样式/估算工具（父面板的"新增参数"行也复用）。 */
namespace SimSettingsRowStyle
{
    FEditableTextBoxStyle MakeTextBoxStyle();
    float EstimateKeyWidth(const FString& Key);
}

/**
 * settings.json 参数行：按 FSimSettingParam.Type 渲染为复选框/文本框/只读文本，
 * 自己持有值控件，父面板不再维护 SensorChecks/SensorTexts/SensorRowTypes 三条平行数组。
 */
UCLASS()
class BEIMINGSIM_API USimSettingsParamRowWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetupParamRow(const FSimSettingParam& Param);

    /** 收集用户编辑后的值（只读项原样返回） */
    FString GetValue() const;

private:
    UPROPERTY()
    TObjectPtr<UTextBlock> KeyLabel = nullptr;

    UPROPERTY()
    TObjectPtr<UCheckBox> CheckBox = nullptr;

    UPROPERTY()
    TObjectPtr<UEditableTextBox> TextBox = nullptr;

    FString OriginalValue;
    int32 RowType = 3;
};
