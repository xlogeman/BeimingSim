#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MainMenuSettingsWidget.generated.h"

class UButton;
class UCheckBox;
class UComboBoxString;
class UTextBlock;
class UVerticalBox;
class UWidgetSwitcher;

/** 返回主菜单（设置面板"返回"按钮） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnMainMenuSettingsBack);

/**
 * 主菜单程序设置面板（纯 C++ 构建 UMG，样式复用 SimPanelStyle）。
 * 顶部选项卡：视频设置（已实现）/ 音频设置（占位）/ 操作设置（占位）。
 * 视频设置：显示模式（全屏/无边框/窗口化）、分辨率、垂直同步、帧率上限、整体画质。
 * 数据走引擎 UGameUserSettings（存 GameUserSettings.ini），与仿真 settings.json 无关，
 * 不依赖 AirSim 运行环境，主菜单地图可直接使用。
 */
UCLASS()
class BEIMINGSIM_API UMainMenuSettingsWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    /** 构建整棵控件树，必须在 AddToViewport 之前调用（父级 MainMenuWidget 的 BuildUI 内调用） */
    void BuildUI();

    UPROPERTY(BlueprintAssignable)
    FOnMainMenuSettingsBack OnBackRequested;

protected:
    virtual void NativeConstruct() override;

    // 下拉框回调（OnSelectionChanged 动态委托签名）
    UFUNCTION()
    void OnDisplayModeChanged(FString SelectedItem, ESelectInfo::Type SelectInfo);

    // 按钮回调
    UFUNCTION()
    void OnApplyClicked();

    UFUNCTION()
    void OnResetClicked();

    UFUNCTION()
    void OnBackClicked();

    // 选项卡切换回调
    UFUNCTION()
    void OnVideoTabClicked();

    UFUNCTION()
    void OnAudioTabClicked();

    UFUNCTION()
    void OnControlsTabClicked();

private:
    /** 设置行：左标签 + 右控件（Fill 布局） */
    void AddOptionRow(UVerticalBox* Parent, const FString& Label, UWidget* Content);

    /** 从 UGameUserSettings 读取当前值刷新各控件 */
    void LoadFromSettings();

    /** 刷新分辨率下拉框选项（按当前显示模式过滤有效分辨率） */
    void FillResolutionOptions();

    /** 切换选项卡：翻页并刷新页签高亮 */
    void SelectTab(int32 Index);

    /** 构建单个设置页（占位页显示"暂未实现"提示） */
    UVerticalBox* BuildVideoPage();

    UVerticalBox* BuildPlaceholderPage(const FString& HintText);

    UComboBoxString* DisplayModeCombo = nullptr;
    UComboBoxString* ResolutionCombo = nullptr;
    UCheckBox* VSyncCheck = nullptr;
    UComboBoxString* FrameLimitCombo = nullptr;
    UComboBoxString* QualityCombo = nullptr;

    UButton* ApplyButton = nullptr;
    UButton* ResetButton = nullptr;
    UButton* BackButton = nullptr;

    /** 页签按钮（视频=0 音频=1 操作=2） */
    TArray<UButton*> TabButtons;
    UWidgetSwitcher* PageSwitcher = nullptr;

    /** 与分辨率下拉框文本对应的分辨率列表（索引一一对应） */
    TArray<FIntPoint> ResolutionList;
};
