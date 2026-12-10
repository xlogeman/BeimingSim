#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Camera/PiP/PiPCameraTypes.h"
#include "CameraPiPWindowWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UCanvasPanelSlot;
class UButton;
class UTextBlock;
class UTextureRenderTarget2D;

/**
 * 单个画中画镜头窗口（纯 C++ 构建 UMG，可多开）。
 * 标题栏（镜头名 + 关闭按钮）+ 实时画面（SceneCapture 渲染到 RT，
 * 由 CameraPiPManager 以固定频率手动驱动 CaptureScene）。
 * 窗口位置由创建方（Manager）按已开窗口数量级联排布，之后可按住标题栏拖动。
 */
UCLASS()
class BEIMINGSIM_API UCameraPiPWindowWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    /** 点击关闭按钮时广播（Manager 据此销毁捕捉组件并清理窗口） */
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPiPWindowClosed, UCameraPiPWindowWidget*, Window);
    FOnPiPWindowClosed OnWindowClosed;

    /** 构建窗口内容；Position 为屏幕左上角绝对坐标，需在 AddToViewport 之前调用 */
    void SetupWindow(const FPiPCameraEntry& InEntry, UTextureRenderTarget2D* RT,
        const FVector2D& Position);

    UFUNCTION()
    void HandleCloseClicked();

protected:
    // 拖拽实现：按下/移动/抬起事件由窗口内命中的子控件（标题栏）冒泡到这里，
    // 按下时判定是否落在标题栏条带内，是则捕获鼠标跟随移动
    virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry,
        const FPointerEvent& InMouseEvent) override;
    virtual FReply NativeOnMouseMove(const FGeometry& InGeometry,
        const FPointerEvent& InMouseEvent) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry,
        const FPointerEvent& InMouseEvent) override;

private:
    /** 标题栏可拖拽判定条带高度（含内边距余量） */
    static constexpr float TitleHitHeight = 38.f;

    UPROPERTY()
    TObjectPtr<UCanvasPanel> RootCanvas = nullptr;

    UPROPERTY()
    TObjectPtr<UCanvasPanelSlot> WindowSlot = nullptr;

    UPROPERTY()
    TObjectPtr<UBorder> WindowShell = nullptr;

    /** 窗口当前左上角屏幕坐标（拖拽跟随更新，限制在视口范围内） */
    FVector2D WindowPosition = FVector2D::ZeroVector;
    FVector2D DragOffset = FVector2D::ZeroVector;
    bool bDragging = false;
};
