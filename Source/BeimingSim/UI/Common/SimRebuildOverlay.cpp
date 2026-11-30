#include "UI/Common/SimRebuildOverlay.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "UI/Common/SimPanelStyle.h"

using namespace SimPanelStyle;

void USimRebuildOverlay::BuildOverlay()
{
    UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
    WidgetTree->RootWidget = RootCanvas;

    // 居中半透明卡片（样式与其它配置面板一致）
    Card = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Card"));
    Card->SetBrush(FSlateRoundedBoxBrush(PanelBg, PanelRadius, Accent, 1.f));
    Card->SetPadding(FMargin(32.f, 22.f));
    UCanvasPanelSlot* CardSlot = RootCanvas->AddChildToCanvas(Card);
    CardSlot->SetAnchors(FAnchors(0.5f, 0.5f));
    CardSlot->SetAlignment(FVector2D(0.5f, 0.5f));
    CardSlot->SetAutoSize(true);
    CardSlot->SetZOrder(200);

    UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Box"));
    Card->SetContent(Box);

    // 旋转加载条：强调色圆角短条绕自身中心持续旋转（纯代码无资产）
    Spinner = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Spinner"));
    Spinner->SetBrush(MakeRoundBrush(Accent, 4.f, FVector2D(28.f, 8.f)));
    Spinner->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
    UVerticalBoxSlot* SpinnerSlot = Box->AddChildToVerticalBox(Spinner);
    SpinnerSlot->SetHorizontalAlignment(HAlign_Center);
    SpinnerSlot->SetPadding(FMargin(0, 0, 0, 10));

    UTextBlock* Label = SimPanelStyle::MakeLabel(WidgetTree, TEXT("正在重建仿真，请稍候…"), 15, FLinearColor::White, true);
    UVerticalBoxSlot* LabelSlot = Box->AddChildToVerticalBox(Label);
    LabelSlot->SetHorizontalAlignment(HAlign_Center);

    // 初始隐藏（由淡入淡出动画控制显示）
    Card->SetVisibility(ESlateVisibility::Collapsed);
    Card->SetRenderOpacity(0.f);
}

void USimRebuildOverlay::Show()
{
    bVisible = true;
}

void USimRebuildOverlay::Hide()
{
    bVisible = false;
}

void USimRebuildOverlay::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    // 淡入淡出（收起后彻底隐藏，不遮挡视野/交互）
    if (Card)
    {
        const float TargetAlpha = bVisible ? 1.f : 0.f;
        if (!FMath::IsNearlyEqual(CurrentAlpha, TargetAlpha, 0.01f))
        {
            CurrentAlpha = FMath::FInterpTo(CurrentAlpha, TargetAlpha, InDeltaTime, 14.f);
            Card->SetRenderOpacity(CurrentAlpha);
            Card->SetVisibility(CurrentAlpha > 0.05f
                ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
        }
    }

    // 加载条持续旋转
    if (Spinner)
    {
        SpinAngle = FMath::Fmod(SpinAngle + InDeltaTime * 240.f, 360.f);
        Spinner->SetRenderTransformAngle(SpinAngle);
    }
}
