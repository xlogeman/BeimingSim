#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MainMenuWidget.generated.h"

class UBorder;
class UButton;
class UCanvasPanel;
class UMainMenuSettingsWidget;
class UTextBlock;
class UVerticalBox;
class UWidget;
class UWidgetSwitcher;

/**
 * 主菜单界面（纯 C++ 构建 UMG，无需 WBP 资产，样式复用 SimPanelStyle）。
 * 由 AMainMenuGameMode 在 MainMenu 地图 BeginPlay 时创建并加入视口。
 *
 * 按钮：进入仿真（OpenLevel 跳转仿真地图）/ 设置 / 开发者信息 / 退出仿真。
 * 设置页为程序级设置（音频/操作等，见 MainMenuSettingsWidget，
 * WidgetSwitcher 第 2 页）；开发者信息为说明面板占位（WidgetSwitcher 第 1 页）。
 */
UCLASS()
class BEIMINGSIM_API UMainMenuWidget : public UUserWidget
{
    GENERATED_BODY()

protected:
    virtual void NativeConstruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

public:
    /** 构建整棵控件树，必须在 AddToViewport 之前调用（Slate 构建后再加控件不会上屏） */
    void BuildUI(bool bAsOverlay = false);

    /** 覆盖层用途（仿真中 ESC 呼出）：带 0.1s 渐显/渐隐的显隐切换 */
    void ShowOverlay();
    void HideOverlay();

    /** 当前是否可见或正在渐显/渐隐（决定 ESC 应呼出还是收起） */
    bool IsOverlayShownOrFading() const;
    bool IsOverlayClosing() const { return OverlayFade == EOverlayFade::Out; }
    FSimpleDelegate OnOverlayHidden;

    UFUNCTION()
    void OnResumeClicked();

protected:

    // 按钮回调（OnClicked 为动态委托，签名须为 void()）
    UFUNCTION()
    void OnEnterSimClicked();

    UFUNCTION()
    void OnSettingsClicked();

    UFUNCTION()
    void OnDevInfoClicked();

    UFUNCTION()
    void OnQuitClicked();

    UFUNCTION()
    void OnBackClicked();

    UFUNCTION()
    void OnSettingsBackRequested();

    /** 启动页面切换过渡：Out 渐隐，随后 In 渐显（In 为空时整体退出切仿真地图） */
    void StartPageFade(UWidget* OutWidget, UWidget* InWidget);

private:
    /** 过渡状态：Out 旧页渐隐 → 换页 → In 新页渐显；切换进行中忽略新的切换请求 */
    enum class EFadePhase { None, Out, In };
    EFadePhase FadePhase = EFadePhase::None;
    float FadeElapsed = 0.f;
    TWeakObjectPtr<UWidget> FadeOutWidget;
    TWeakObjectPtr<UWidget> FadeInWidget;

    /** 每段渐变时长（秒） */
    static constexpr float FadeDuration = 0.1f;

    /** 覆盖层渐显/渐隐状态（与页面切换过渡相互独立） */
    enum class EOverlayFade { None, In, Out };
    EOverlayFade OverlayFade = EOverlayFade::None;
    float OverlayElapsed = 0.f;
    /** 渐隐起点透明度（渐显中被 ESC 打断收起时，从当前透明度继续） */
    float OverlayStartOpacity = 1.f;

    /** 覆盖层模式标记（影响"进入仿真"按钮的文案与行为） */
    bool bOverlayMode = false;

    /** 整体渐隐退出（StartPageFade(this, nullptr)）完成后要切换的目标地图 */
    FName ExitTargetLevel = TEXT("/Game/Maps/Main");

    /** 推进覆盖层渐显/渐隐动画（NativeTick 每帧调用） */
    void AdvanceOverlayFade(float InDeltaTime);
    /** 构建主面板（画布布局：左上标题 + 左下按钮列） */
    UWidget* BuildMainPanel();

    /** 构建说明面板（开发者信息占位，含返回按钮） */
    UBorder* BuildInfoPanel();

    /** 按钮统一包装：固定宽高、居中、绑回调 */
    void AddMenuButton(UVerticalBox* Box, UButton*& OutButton,
        const FString& Text, bool bPrimary);

    /** 切换到主菜单页 */
    void ShowMain();
    /** 切换到说明页并填充标题与内容 */
    void ShowInfo(const FString& Title, const FString& Body);

    UButton* EnterSimButton = nullptr;
    UButton* SettingsButton = nullptr;
    UButton* DevInfoButton = nullptr;
    UButton* QuitButton = nullptr;

    UButton* BackButton = nullptr;
    UTextBlock* InfoTitle = nullptr;
    UTextBlock* InfoBody = nullptr;

    /** 设置页（程序级设置，WidgetSwitcher 第 2 页） */
    UPROPERTY()
    TObjectPtr<UMainMenuSettingsWidget> SettingsPage = nullptr;

    /** 页面切换：0=主菜单 1=说明面板 2=设置面板 */
    UWidgetSwitcher* Switcher = nullptr;
};
