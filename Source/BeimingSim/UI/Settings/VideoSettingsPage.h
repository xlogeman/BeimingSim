#pragma once

#include "CoreMinimal.h"
#include "SettingsPageBase.h"
#include "VideoSettingsPage.generated.h"

class UCheckBox;
class UComboBoxString;

/**
 * 视频设置页：显示模式（全屏/无边框/窗口化）、分辨率、垂直同步、帧率上限、整体画质。
 * 数据走引擎 UGameUserSettings（存 GameUserSettings.ini）；"任意大小的无边框窗口"
 * 引擎无法表达，用自存 INI 标记 + Win32 窗口样式补丁实现。
 */
UCLASS()
class BEIMINGSIM_API UVideoSettingsPage : public USettingsPageBase
{
    GENERATED_BODY()

protected:
    virtual void NativeConstruct() override;

    virtual UWidget* BuildContent() override;
    virtual void LoadFromSettings() override;
    virtual void ApplySettings() override;
    virtual void ApplyDefaults() override;

    // 下拉框回调（OnSelectionChanged 动态委托签名）
    UFUNCTION()
    void OnDisplayModeChanged(FString SelectedItem, ESelectInfo::Type SelectInfo);

private:
    /** 刷新分辨率下拉框选项（枚举值 + 常用预设档，与当前分辨率匹配回显） */
    void FillResolutionOptions();

    UComboBoxString* DisplayModeCombo = nullptr;
    UComboBoxString* ResolutionCombo = nullptr;
    UCheckBox* VSyncCheck = nullptr;
    UComboBoxString* FrameLimitCombo = nullptr;
    UComboBoxString* QualityCombo = nullptr;

    /** 与分辨率下拉框文本对应的分辨率列表（索引一一对应） */
    TArray<FIntPoint> ResolutionList;
};
