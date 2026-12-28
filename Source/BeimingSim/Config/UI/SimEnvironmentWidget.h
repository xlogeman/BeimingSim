#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Config/SimConfigManager.h"
#include "SimEnvironmentWidget.generated.h"

class ASimConfigManager;
class UButton;
class UCheckBox;
class UCanvasPanel;
class UCanvasPanelSlot;
class USlider;
class UTextBlock;
class UVerticalBox;

/**
 * 仿真环境配置面板（纯 C++ 构建 UMG，无需 WBP 资产，样式与 ControlTargetSwitchWidget 一致）。
 * 按 O 从屏幕右侧滑出，所有修改即时生效（拖动滑条实时应用，无需点击按钮）：
 *
 * - 天气（雨/雪/尘/雾，全 0 自动关闭特效）、风（NED m/s）、暂停：
 *   调用 AirSim 运行时 API（UWeatherLib / ASimModeBase setter），不重建 SimMode、
 *   不写 settings.json。相机 FOV 属于各相机自身参数，在 settings.json 配置面板
 *   （机型菜单"设置"按钮）对应载具相机条目下编辑。
 * settings.json 的对象级编辑在独立面板 SimSettingsWidget（机型菜单内各条目的设置按钮呼出）。
 */
UCLASS()
class BEIMINGSIM_API USimEnvironmentWidget : public UUserWidget
{
    GENERATED_BODY()

    UFUNCTION()
    void HandleCloseClicked();

public:
    /** 构建面板并绑定管理器，需在 AddToViewport 之前调用 */
    void BuildPanel(ASimConfigManager* InManager);

    /** 回读天气与暂停状态刷新控件；风没有回读接口，保持用户输入 */
    void RefreshFromWorld();

    /** 展开/收起面板（带滑动动画） */
    void TogglePanel();

    /** 面板是否处于展开状态（ESC 关闭逻辑用） */
    bool IsOpen() const { return bOpen; }

protected:
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    // UMG 动态委托不支持绑定参数，滑条/时间按钮用固定槽位分发
    UFUNCTION() void OnSlider0(float Value);
    UFUNCTION() void OnSlider1(float Value);
    UFUNCTION() void OnSlider2(float Value);
    UFUNCTION() void OnSlider3(float Value);
    UFUNCTION() void OnSlider4(float Value);
    UFUNCTION() void OnSlider5(float Value);
    UFUNCTION() void OnSlider6(float Value);

    UFUNCTION() void OnPauseChanged(bool bChecked);

    UFUNCTION() void OnTimeMorning();
    UFUNCTION() void OnTimeNoon();
    UFUNCTION() void OnTimeEvening();
    UFUNCTION() void OnTimeNight();
    UFUNCTION() void OnTimeDisable();

private:
    /** 滑条在 Sliders/ValueLabels 数组中的固定下标 */
    enum ESliderIndex
    {
        Rain = 0,
        Snow,
        Dust,
        Fog,
        WindX,
        WindY,
        WindZ,
        SliderCount
    };

    UTextBlock* MakeLabel(const FString& Text, int32 FontSize, FLinearColor Color, bool bBold = false) const;
    /** 创建一行"名称 + 滑条 + 数值"，返回创建的滑条（回调绑定由 BuildPanel 统一完成） */
    USlider* MakeSliderRow(UVerticalBox* Parent, const FString& Name, ESliderIndex Index,
        float Min, float Max, float Value);
    UButton* MakeButton(const FString& Text, bool bPrimary = false);
    void AddSectionHeader(UVerticalBox* Parent, const FString& Title);
    void OnSliderChanged(ESliderIndex Index, float Value);
    /** 把当前面板状态（天气/风/暂停）即时应用到 AirSim 运行时 */
    void ApplyLiveNow();
    void UpdateValueLabel(ESliderIndex Index);
    void SetStatusText(const FString& Text);

    UPROPERTY()
    UCanvasPanel* RootCanvas = nullptr;

    UPROPERTY()
    UCanvasPanelSlot* PanelSlot = nullptr;

    UPROPERTY()
    TArray<TObjectPtr<USlider>> Sliders;

    UPROPERTY()
    TArray<TObjectPtr<UTextBlock>> ValueLabels;

    UPROPERTY()
    TObjectPtr<UCheckBox> PauseCheck = nullptr;

    UPROPERTY()
    TObjectPtr<UTextBlock> StatusLabel = nullptr;

    TWeakObjectPtr<ASimConfigManager> Manager;

    bool bOpen = false;
    static constexpr float ClosedX = 400.f + 60.f;
    float CurrentX = ClosedX;
    float TargetX = ClosedX;
};
