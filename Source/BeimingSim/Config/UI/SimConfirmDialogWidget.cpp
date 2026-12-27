#include "Config/UI/SimConfirmDialogWidget.h"

#include "UI/Common/SimPanelStyle.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

using namespace SimPanelStyle;

// 注：本文件不定义匿名命名空间辅助函数，避免 Unity Build 中与其它 cpp 同名冲突。

void USimConfirmDialogWidget::BuildInto(UCanvasPanel* HostCanvas, int32 BaseZOrder)
{
    // 子 Widget 根画布：自身铺满宿主画布，内部再放遮罩（铺满）与居中小框
    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("ConfirmRoot"));
    WidgetTree->RootWidget = Root;

    Overlay = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ConfirmOverlay"));
    Overlay->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f));
    Overlay->SetVisibility(ESlateVisibility::Collapsed);
    UCanvasPanelSlot* OverlaySlot = Root->AddChildToCanvas(Overlay);
    OverlaySlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
    OverlaySlot->SetOffsets(FMargin(0.f));

    Box = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ConfirmBox"));
    Box->SetBrush(FSlateRoundedBoxBrush(PanelBg, PanelRadius, DangerBg, 1.f));
    Box->SetPadding(FMargin(20.f, 14.f));
    // 控件默认可见，必须显式收起，否则一启动就会弹出空确认框（遮罩与小框显隐始终同步）
    Box->SetVisibility(ESlateVisibility::Collapsed);
    UCanvasPanelSlot* BoxSlot = Root->AddChildToCanvas(Box);
    BoxSlot->SetAnchors(FAnchors(0.5f, 0.5f));
    BoxSlot->SetAlignment(FVector2D(0.5f, 0.5f));
    BoxSlot->SetAutoSize(true);
    BoxSlot->SetZOrder(1);

    UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ConfirmContent"));
    Box->SetContent(Content);
    MessageLabel = MakeLabel(WidgetTree, TEXT(""), 14, FLinearColor::White, true);
    MessageLabel->SetAutoWrapText(true);
    USizeBox* MessageBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ConfirmTextBox"));
    MessageBox->SetWidthOverride(340.f);
    MessageBox->SetContent(MessageLabel);
    Content->AddChildToVerticalBox(MessageBox)->SetPadding(FMargin(0, 0, 0, 10));

    UHorizontalBox* BtnRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ConfirmBtnRow"));
    UButton* YesBtn = MakeButton(WidgetTree, TEXT("确认删除"), false, true);
    YesBtn->OnClicked.AddDynamic(this, &USimConfirmDialogWidget::OnYesClicked);
    UHorizontalBoxSlot* YesSlot = BtnRow->AddChildToHorizontalBox(YesBtn);
    YesSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    YesSlot->SetPadding(FMargin(0, 0, 6, 0));
    UButton* NoBtn = MakeButton(WidgetTree, TEXT("取消"));
    NoBtn->OnClicked.AddDynamic(this, &USimConfirmDialogWidget::OnNoClicked);
    UHorizontalBoxSlot* NoSlot = BtnRow->AddChildToHorizontalBox(NoBtn);
    NoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    NoSlot->SetPadding(FMargin(6, 0, 0, 0));
    Content->AddChildToVerticalBox(BtnRow);

    // 子 Widget 挂宿主画布并铺满（BaseZOrder 应盖过主面板）
    UCanvasPanelSlot* SelfSlot = HostCanvas->AddChildToCanvas(this);
    SelfSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
    SelfSlot->SetOffsets(FMargin(0.f));
    SelfSlot->SetZOrder(BaseZOrder);
}

void USimConfirmDialogWidget::Open(const FText& Message)
{
    if (MessageLabel)
    {
        MessageLabel->SetText(Message);
    }
    // 遮罩参与命中测试，阻止点击下层设置面板。
    const ESlateVisibility Vis = ESlateVisibility::Visible;
    if (Overlay)
    {
        Overlay->SetVisibility(Vis);
    }
    if (Box)
    {
        Box->SetVisibility(Vis);
    }
}

void USimConfirmDialogWidget::Close()
{
    const ESlateVisibility Vis = ESlateVisibility::Collapsed;
    if (Overlay)
    {
        Overlay->SetVisibility(Vis);
    }
    if (Box)
    {
        Box->SetVisibility(Vis);
    }
}

void USimConfirmDialogWidget::OnYesClicked()
{
    Close();
    OnConfirmed.Broadcast();
}

void USimConfirmDialogWidget::OnNoClicked()
{
    Close();
    OnCancelled.Broadcast();
}
