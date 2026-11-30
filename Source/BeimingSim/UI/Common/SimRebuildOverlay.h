#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SimRebuildOverlay.generated.h"

class UBorder;
class UImage;

/**
 * SimMode 重建转圈提示框（纯 C++ UMG，无需资产）：
 * 屏幕居中半透明卡片 + 旋转的加载条 + "正在重建仿真"文案，整体淡入淡出。
 * 由 ASimConfigManager 在重建开始时 Show()；ASimHUD 重建完成（成功或失败）后
 * Hide()——重建期间游戏线程会因旧 SimMode 销毁/强 GC 卡顿，恢复后自然继续淡出。
 */
UCLASS()
class BEIMINGSIM_API USimRebuildOverlay : public UUserWidget
{
    GENERATED_BODY()

public:
    /** 构建提示框 UI（纯代码），需在 AddToViewport 之前调用 */
    void BuildOverlay();

    /** 显示提示框（淡入） */
    void Show();

    /** 隐藏提示框（淡出，收起后彻底 Collapsed 不遮挡交互） */
    void Hide();

protected:
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
    UPROPERTY()
    TObjectPtr<UBorder> Card = nullptr;

    UPROPERTY()
    TObjectPtr<UImage> Spinner = nullptr;

    bool bVisible = false;
    /** 提示框透明度（0 隐藏 → 1 显示，淡入淡出插值） */
    float CurrentAlpha = 0.f;
    /** 加载条累计旋转角度（度） */
    float SpinAngle = 0.f;
};
