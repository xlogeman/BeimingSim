#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Camera/PiP/PiPCameraTypes.h"
#include "CameraPiPWindowWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UCanvasPanelSlot;
class UButton;
class USizeBox;
class UTextBlock;
class UTextureRenderTarget2D;

/**
 * 单个画中画镜头窗口（纯 C++ 构建 UMG，可多开）。
 * 标题栏（镜头名 + 关闭按钮）+ 实时画面（SceneCapture 渲染到 RT，
 * 由 CameraPiPManager 以固定频率手动驱动 CaptureScene）。
 * 窗口位置由创建方（Manager）按已开窗口数量级联排布，之后可按住标题栏拖动；
 * 边缘/四角可拖拽缩放（保持 16:9 画面比例）。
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

    /** 初始窗口近似总高（画面 270 + 标题栏/边框/边距余量），Manager 计算级联初始 Y 用 */
    static constexpr float InitialWindowHeight = 330.f;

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

    /** 边缘缩放方向位掩码（窗口四边/四角命中判定用） */
    enum EResizeEdge : uint8
    {
        EdgeNone    = 0,
        EdgeTop     = 1 << 0,
        EdgeBottom  = 1 << 1,
        EdgeLeft    = 1 << 2,
        EdgeRight   = 1 << 3,
    };

    /** 鼠标位置相对窗口的边缘命中判定（含角 = 相邻两位同时置位），不在边缘则返回 EdgeNone */
    static uint8 GetResizeEdge(const FVector2D& ShellLocal, const FVector2D& ShellSize);

    /** 边缘命中区对应的鼠标光标形状 */
    static EMouseCursor::Type GetResizeCursor(uint8 Edge);

    /** 屏幕坐标转视口逻辑坐标（UMG Canvas slot 的 Position 与拖拽钳制均在逻辑坐标系） */
    FVector2D ScreenToViewportLocal(const FVector2D& ScreenPos) const;

    UPROPERTY()
    TObjectPtr<UCanvasPanel> RootCanvas = nullptr;

    UPROPERTY()
    TObjectPtr<UCanvasPanelSlot> WindowSlot = nullptr;

    UPROPERTY()
    TObjectPtr<UBorder> WindowShell = nullptr;

    UPROPERTY()
    TObjectPtr<USizeBox> FrameBox = nullptr;

    /** 画面区当前尺寸（16:9，初始 480x270；边缘缩放时更新，标题栏拖拽钳制也依赖它） */
    FVector2D FrameSize = FVector2D(480.f, 270.f);

    /** 窗口当前左上角屏幕坐标（拖拽/缩放跟随更新，限制在视口范围内） */
    FVector2D WindowPosition = FVector2D::ZeroVector;
    FVector2D DragOffset = FVector2D::ZeroVector;
    bool bDragging = false;

    /** 缩放开始时的基准值：尺寸/窗口左上角/鼠标位置用于反算新尺寸，边缘掩码决定固定哪一侧 */
    bool bResizing = false;
    uint8 ResizeEdge = EdgeNone;
    FVector2D ResizeStartFrameSize = FVector2D::ZeroVector;
    FVector2D ResizeStartShellSize = FVector2D::ZeroVector;
    FVector2D ResizeStartPosition = FVector2D::ZeroVector;
    FVector2D ResizeStartMousePos = FVector2D::ZeroVector;

    /** 空闲悬停时是否已把光标改为方向箭头（离开边缘区时恢复默认） */
    bool bHoverCursorSet = false;
};
