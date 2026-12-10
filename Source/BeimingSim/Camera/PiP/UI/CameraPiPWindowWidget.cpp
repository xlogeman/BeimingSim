#include "Camera/PiP/UI/CameraPiPWindowWidget.h"

#include "UI/Common/SimPanelStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/GameViewportClient.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Styling/CoreStyle.h"

using namespace SimPanelStyle;

// 画中画窗口：画面固定 16:9（初始 480x270），标题栏叠高计入总高；
// 边缘/四角可拖拽缩放，缩放时以画面宽为基准驱动、高按比例反算
namespace
{
    constexpr float InitialFrameWidth = 480.f;
    constexpr float InitialFrameHeight = 270.f;
    constexpr float TitleBarHeight = 30.f;
    constexpr float FrameAspect = 16.f / 9.f;
    constexpr float MinFrameWidth = 240.f;
    constexpr float MaxFrameWidth = 1600.f;
    constexpr float EdgeHitSize = 8.f;

    // 视口逻辑尺寸（UMG 坐标系，与 Canvas slot 的 Position 同一空间）：
    // Viewport::GetSizeXY 是物理像素，必须按 DPI 缩放换算，否则拖拽钳制/级联排布错位
    FVector2D GetViewportLogicalSize(const UCameraPiPWindowWidget* Widget)
    {
        FVector2D ViewSize(0.f, 0.f);
        const UWorld* World = Widget->GetWorld();
        if (const UGameViewportClient* VP = World ? World->GetGameViewport() : nullptr)
        {
            const float Scale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(VP), 0.01f);
            ViewSize = FVector2D(VP->Viewport->GetSizeXY()) / Scale;
        }
        return ViewSize;
    }
}

// 屏幕坐标转视口逻辑坐标（经根 Canvas 几何换算，含 DPI 与偏移）
FVector2D UCameraPiPWindowWidget::ScreenToViewportLocal(const FVector2D& ScreenPos) const
{
    if (RootCanvas)
    {
        return RootCanvas->GetCachedGeometry().AbsoluteToLocal(ScreenPos);
    }
    return ScreenPos;
}

void UCameraPiPWindowWidget::SetupWindow(const FPiPCameraEntry& InEntry,
    UTextureRenderTarget2D* RT, const FVector2D& Position)
{
    RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
    WidgetTree->RootWidget = RootCanvas;

    // 窗口容器：圆角深色底 + 描边，左上角绝对定位（级联偏移由 Manager 计算）
    UBorder* WindowBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
    WindowBorder->SetBrush(MakeRoundBrush(PanelBg, PanelRadius,
        FLinearColor(0.30f, 0.36f, 0.48f, 0.85f), 1.f));
    WindowBorder->SetPadding(FMargin(8.f));

    UVerticalBox* Layout = WidgetTree->ConstructWidget<UVerticalBox>();

    // 标题栏：镜头名（Fill）+ 关闭按钮
    UHorizontalBox* TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    UTextBlock* TitleLabel = MakeLabel(WidgetTree, InEntry.DisplayName, 14, FLinearColor::White, true);
    UHorizontalBoxSlot* TitleSlot = TitleRow->AddChildToHorizontalBox(TitleLabel);
    TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    TitleSlot->SetVerticalAlignment(VAlign_Center);
    TitleSlot->SetPadding(FMargin(4, 0, 8, 0));

    UButton* CloseBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
    CloseBtn->SetStyle(MakeButtonStyle(false, true));
    CloseBtn->SetCursor(EMouseCursor::Hand);
    UTextBlock* CloseLabel = MakeLabel(WidgetTree, TEXT("✕"), 13, FLinearColor::White, true);
    CloseBtn->AddChild(CloseLabel);
    if (UButtonSlot* CloseContent = Cast<UButtonSlot>(CloseLabel->Slot))
    {
        CloseContent->SetPadding(FMargin(0.f));
        CloseContent->SetHorizontalAlignment(HAlign_Fill);
        CloseContent->SetVerticalAlignment(VAlign_Fill);
    }
    CloseBtn->OnClicked.AddDynamic(this, &UCameraPiPWindowWidget::HandleCloseClicked);
    TitleRow->AddChildToHorizontalBox(CloseBtn)->SetVerticalAlignment(VAlign_Center);
    Layout->AddChildToVerticalBox(TitleRow)->SetPadding(FMargin(0, 0, 0, 6));

    // 画面：16:9 尺寸显示 RT（FrameBox 成员引用，供边缘缩放实时改宽高）
    FrameBox = WidgetTree->ConstructWidget<USizeBox>();
    FrameBox->SetWidthOverride(FrameSize.X);
    FrameBox->SetHeightOverride(FrameSize.Y);

    UBorder* FrameBorder = WidgetTree->ConstructWidget<UBorder>();
    FrameBorder->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.03f, 0.06f, 1.f), 4.f));
    FrameBorder->SetPadding(FMargin(2.f));

    UImage* FrameImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
    if (RT)
    {
        FSlateBrush ImgBrush;
        ImgBrush.DrawAs = ESlateBrushDrawType::Image;
        ImgBrush.ImageSize = FVector2D(InitialFrameWidth, InitialFrameHeight);
        ImgBrush.SetResourceObject(RT);
        FrameImage->SetBrush(ImgBrush);
    }
    FrameBorder->SetContent(FrameImage);
    FrameBox->SetContent(FrameBorder);
    Layout->AddChildToVerticalBox(FrameBox);

    WindowBorder->SetContent(Layout);

    UCanvasPanelSlot* NewSlot = RootCanvas->AddChildToCanvas(WindowBorder);
    NewSlot->SetAnchors(FAnchors(0.f, 0.f));
    NewSlot->SetPosition(FVector2D(Position));
    NewSlot->SetAutoSize(true);
    NewSlot->SetZOrder(95);

    WindowSlot = NewSlot;
    WindowShell = WindowBorder;
    WindowPosition = FVector2D(Position);
}

void UCameraPiPWindowWidget::HandleCloseClicked()
{
    OnWindowClosed.Broadcast(this);
}

uint8 UCameraPiPWindowWidget::GetResizeEdge(const FVector2D& ShellLocal,
    const FVector2D& ShellSize)
{
    uint8 Edge = EdgeNone;
    if (ShellLocal.Y <= EdgeHitSize)
    {
        Edge |= EdgeTop;
    }
    else if (ShellLocal.Y >= ShellSize.Y - EdgeHitSize)
    {
        Edge |= EdgeBottom;
    }
    if (ShellLocal.X <= EdgeHitSize)
    {
        Edge |= EdgeLeft;
    }
    else if (ShellLocal.X >= ShellSize.X - EdgeHitSize)
    {
        Edge |= EdgeRight;
    }
    return Edge;
}

EMouseCursor::Type UCameraPiPWindowWidget::GetResizeCursor(uint8 Edge)
{
    const bool bVert = (Edge & (EdgeTop | EdgeBottom)) != 0;
    const bool bHorz = (Edge & (EdgeLeft | EdgeRight)) != 0;
    if (bVert && bHorz)
    {
        // 对角方向：TL/BR 与 TR/BL 分别用两条对角线光标
        const bool bSameSign = ((Edge & EdgeTop) != 0) == ((Edge & EdgeLeft) != 0);
        return bSameSign ? EMouseCursor::ResizeSouthEast : EMouseCursor::ResizeSouthWest;
    }
    return bVert ? EMouseCursor::ResizeUpDown : EMouseCursor::ResizeLeftRight;
}

FReply UCameraPiPWindowWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry,
    const FPointerEvent& InMouseEvent)
{
    if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton &&
        WindowShell && WindowSlot)
    {
        const FVector2D ScreenPos = InMouseEvent.GetScreenSpacePosition();
        const FGeometry& ShellGeo = WindowShell->GetCachedGeometry();
        if (ShellGeo.IsUnderLocation(ScreenPos))
        {
            const FVector2D ShellLocal = ShellGeo.AbsoluteToLocal(ScreenPos);
            // 边缘/四角缩放优先于标题栏拖拽（顶部缩放条带与标题栏重叠）
            const uint8 Edge = GetResizeEdge(ShellLocal, ShellGeo.GetLocalSize());
            if (Edge != EdgeNone)
            {
                bResizing = true;
                ResizeEdge = Edge;
                ResizeStartFrameSize = FrameSize;
                ResizeStartShellSize = ShellGeo.GetLocalSize();
                ResizeStartPosition = WindowPosition;
                ResizeStartMousePos = ScreenToViewportLocal(ScreenPos);
                return FReply::Handled().CaptureMouse(TakeWidget());
            }

            const FVector2D MouseLocal = ScreenToViewportLocal(ScreenPos);
            const float LocalY = ShellLocal.Y;
            if (LocalY <= TitleHitHeight)
            {
                bDragging = true;
                DragOffset = MouseLocal - WindowPosition;
                return FReply::Handled().CaptureMouse(TakeWidget());
            }
        }
    }
    return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply UCameraPiPWindowWidget::NativeOnMouseMove(const FGeometry& InGeometry,
    const FPointerEvent& InMouseEvent)
{
    if (bResizing && WindowShell && WindowSlot)
    {
        const FVector2D MouseLocal = ScreenToViewportLocal(InMouseEvent.GetScreenSpacePosition());
        const FVector2D Delta = MouseLocal - ResizeStartMousePos;
        const FVector2D StartSize = ResizeStartFrameSize;

        // 各方向独立计算候选宽/高，角点时取变化比例更大的方向作驱动值，另一维按 16:9 反算
        float NewW = StartSize.X;
        float NewH = StartSize.Y;
        if (ResizeEdge & EdgeRight)
        {
            NewW = StartSize.X + Delta.X;
        }
        else if (ResizeEdge & EdgeLeft)
        {
            NewW = StartSize.X - Delta.X;
        }
        if (ResizeEdge & EdgeBottom)
        {
            NewH = StartSize.Y + Delta.Y;
        }
        else if (ResizeEdge & EdgeTop)
        {
            NewH = StartSize.Y - Delta.Y;
        }

        const bool bHorz = (ResizeEdge & (EdgeLeft | EdgeRight)) != 0;
        const bool bVert = (ResizeEdge & (EdgeTop | EdgeBottom)) != 0;
        if (bHorz && bVert)
        {
            if (FMath::Abs(NewW - StartSize.X) / StartSize.X >=
                FMath::Abs(NewH - StartSize.Y) / StartSize.Y)
            {
                NewH = NewW / FrameAspect;
            }
            else
            {
                NewW = NewH * FrameAspect;
            }
        }
        else if (bHorz)
        {
            NewH = NewW / FrameAspect;
        }
        else if (bVert)
        {
            NewW = NewH * FrameAspect;
        }

        NewW = FMath::Clamp(NewW, MinFrameWidth, MaxFrameWidth);
        NewH = NewW / FrameAspect;

        // 固定对侧边缘：拖 W/N 边时窗口左上角反向移动，保持对侧不动
        FVector2D NewPos = ResizeStartPosition;
        if (ResizeEdge & EdgeLeft)
        {
            NewPos.X -= NewW - StartSize.X;
        }
        if (ResizeEdge & EdgeTop)
        {
            NewPos.Y -= NewH - StartSize.Y;
        }

        FVector2D ViewSize = GetViewportLogicalSize(this);
        const float ShellW = ResizeStartShellSize.X + (NewW - StartSize.X);
        // 缩放中与拖动一致：至少保留 60px 宽的窗口边缘在屏幕内
        NewPos.X = FMath::Clamp(NewPos.X, -(ShellW - 60.f), ViewSize.X - 60.f);
        NewPos.Y = FMath::Clamp(NewPos.Y, 0.f, ViewSize.Y - TitleHitHeight);

        FrameSize = FVector2D(NewW, NewH);
        FrameBox->SetWidthOverride(NewW);
        FrameBox->SetHeightOverride(NewH);
        WindowPosition = NewPos;
        WindowSlot->SetPosition(NewPos);
        return FReply::Handled();
    }

    if (bDragging && WindowSlot)
    {
        const FVector2D ViewSize = GetViewportLogicalSize(this);
        // 拖动中至少保留 60px 宽的窗口边缘在屏幕内，避免整个窗口甩出视口找不回来
        const FVector2D MouseLocal = ScreenToViewportLocal(InMouseEvent.GetScreenSpacePosition());
        FVector2D NewPos = MouseLocal - DragOffset;
        NewPos.X = FMath::Clamp(NewPos.X, -(FrameSize.X - 60.f), ViewSize.X - 60.f);
        NewPos.Y = FMath::Clamp(NewPos.Y, 0.f, ViewSize.Y - TitleHitHeight);
        WindowPosition = NewPos;
        WindowSlot->SetPosition(NewPos);
        return FReply::Handled();
    }

    // 空闲态悬停：在边缘/四角给出对应方向光标，离开后恢复默认光标
    if (WindowShell)
    {
        const FVector2D ScreenPos = InMouseEvent.GetScreenSpacePosition();
        const FGeometry& ShellGeo = WindowShell->GetCachedGeometry();
        if (ShellGeo.IsUnderLocation(ScreenPos))
        {
            const uint8 Edge = GetResizeEdge(ShellGeo.AbsoluteToLocal(ScreenPos),
                ShellGeo.GetLocalSize());
            if (Edge != EdgeNone)
            {
                TakeWidget()->SetCursor(GetResizeCursor(Edge));
            }
            else if (bHoverCursorSet)
            {
                TakeWidget()->SetCursor(TOptional<EMouseCursor::Type>());
            }
            bHoverCursorSet = Edge != EdgeNone;
        }
    }
    return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

FReply UCameraPiPWindowWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry,
    const FPointerEvent& InMouseEvent)
{
    if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
    {
        if (bResizing)
        {
            bResizing = false;
            ResizeEdge = EdgeNone;
            return FReply::Handled().ReleaseMouseCapture();
        }
        if (bDragging)
        {
            bDragging = false;
            return FReply::Handled().ReleaseMouseCapture();
        }
    }
    return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}
