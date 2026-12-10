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
#include "Styling/CoreStyle.h"

using namespace SimPanelStyle;

// 画中画窗口尺寸：画面 16:9，标题栏叠高计入总高
namespace
{
    constexpr float FrameWidth = 480.f;
    constexpr float FrameHeight = 270.f;
    constexpr float TitleBarHeight = 30.f;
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

    // 画面：固定 16:9 尺寸显示 RT
    USizeBox* FrameBox = WidgetTree->ConstructWidget<USizeBox>();
    FrameBox->SetWidthOverride(FrameWidth);
    FrameBox->SetHeightOverride(FrameHeight);

    UBorder* FrameBorder = WidgetTree->ConstructWidget<UBorder>();
    FrameBorder->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.03f, 0.06f, 1.f), 4.f));
    FrameBorder->SetPadding(FMargin(2.f));

    UImage* FrameImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
    if (RT)
    {
        FSlateBrush ImgBrush;
        ImgBrush.DrawAs = ESlateBrushDrawType::Image;
        ImgBrush.ImageSize = FVector2D(FrameWidth, FrameHeight);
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
            const float LocalY = ShellGeo.AbsoluteToLocal(ScreenPos).Y;
            if (LocalY <= TitleHitHeight)
            {
                bDragging = true;
                DragOffset = ScreenPos - WindowPosition;
                return FReply::Handled().CaptureMouse(TakeWidget());
            }
        }
    }
    return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply UCameraPiPWindowWidget::NativeOnMouseMove(const FGeometry& InGeometry,
    const FPointerEvent& InMouseEvent)
{
    if (bDragging && WindowSlot)
    {
        FVector2D ViewSize(0.f, 0.f);
        if (UGameViewportClient* VP = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
        {
            ViewSize = VP->Viewport->GetSizeXY();
        }
        // 拖动中至少保留 60px 宽的窗口边缘在屏幕内，避免整个窗口甩出视口找不回来
        FVector2D NewPos = InMouseEvent.GetScreenSpacePosition() - DragOffset;
        NewPos.X = FMath::Clamp(NewPos.X, -(FrameWidth - 60.f), ViewSize.X - 60.f);
        NewPos.Y = FMath::Clamp(NewPos.Y, 0.f, ViewSize.Y - TitleHitHeight);
        WindowPosition = NewPos;
        WindowSlot->SetPosition(NewPos);
        return FReply::Handled();
    }
    return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

FReply UCameraPiPWindowWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry,
    const FPointerEvent& InMouseEvent)
{
    if (bDragging && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
    {
        bDragging = false;
        return FReply::Handled().ReleaseMouseCapture();
    }
    return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}
