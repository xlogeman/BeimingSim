#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MainMenuSettingsWidget.generated.h"

class UButton;
class USettingsPageBase;
class UWidgetSwitcher;

/** 返回主菜单（设置面板"返回"按钮） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnMainMenuSettingsBack);

/**
 * 主菜单程序设置面板外壳（纯 C++ 构建 UMG，样式复用 SimPanelStyle）。
 * 只负责框架组装：标题、选项卡行（视频/音频/操作）、底部按钮、页面切换；
 * 各页签的内容与数据逻辑由 Settings/ 下的页面类实现
 * （USettingsPageBase 统一"回显/应用/恢复默认"接口）。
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
    /** 切换选项卡：翻页并刷新页签高亮 */
    void SelectTab(int32 Index);

    /** 三页页面控件（视频=0 音频=1 操作=2），与 TabButtons/PageSwitcher 索引对应 */
    UPROPERTY()
    TArray<USettingsPageBase*> Pages;

    UButton* ApplyButton = nullptr;
    UButton* ResetButton = nullptr;
    UButton* BackButton = nullptr;

    /** 页签按钮（视频=0 音频=1 操作=2） */
    TArray<UButton*> TabButtons;
    UWidgetSwitcher* PageSwitcher = nullptr;
    int32 ActiveTabIndex = 0;
};
