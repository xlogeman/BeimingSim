#include "Character/UI/InventorySlotWidget.h"

#include "Switch/UI/ControlSwitchStyle.h"
#include "UI/Common/SimPanelStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"

using namespace SimPanelStyle;
using namespace ControlSwitchStyle;

namespace
{
    // 格子内配色（比面板底色更深一档，与卡片区分）
    const FLinearColor SlotBg(0.03f, 0.04f, 0.07f, 0.85f);
    const FLinearColor SlotHoverBg(0.10f, 0.13f, 0.21f, 0.95f);
    const FLinearColor SlotCellOutline(0.28f, 0.34f, 0.46f, 0.55f);
    const FLinearColor SlotFilledOutline(0.85f, 0.68f, 0.25f, 0.80f); // 有物品时描边泛金
}

void UInventorySlotWidget::SetupSlot(ESlotKind InKind, int32 InKey, const FString& TipText)
{
    SlotKind = InKind;
    SlotKey = InKey;

    SlotButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),
        *FString::Printf(TEXT("SlotBtn%d_%d"), static_cast<int32>(InKind), InKey));
    WidgetTree->RootWidget = SlotButton;

    FButtonStyle Style = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
    Style.Normal = FSlateRoundedBoxBrush(SlotBg, SlotRadius, SlotCellOutline, 1.f);
    Style.Hovered = FSlateRoundedBoxBrush(SlotHoverBg, SlotRadius, SlotCellOutline, 1.f);
    Style.Pressed = FSlateRoundedBoxBrush(SlotBg, SlotRadius, SlotCellOutline, 1.f);
    Style.SetNormalPadding(FMargin(0.f));
    Style.SetPressedPadding(FMargin(0.f));
    SlotButton->SetStyle(Style);
    if (!TipText.IsEmpty())
    {
        SlotButton->SetToolTipText(FText::FromString(TipText));
    }

    SlotBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SlotBorder"));
    SlotBorder->SetPadding(FMargin(6.f));

    UOverlay* Content = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("SlotContent"));
    SlotBorder->SetContent(Content);

    IconImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("SlotIcon"));
    FSlateBrush ImgBrush;
    ImgBrush.DrawAs = ESlateBrushDrawType::Image;
    ImgBrush.ImageSize = FVector2D(SlotSize - 14.f, SlotSize - 14.f);
    IconImage->SetBrush(ImgBrush);
    UOverlaySlot* IconSlot = Content->AddChildToOverlay(IconImage);
    IconSlot->SetHorizontalAlignment(HAlign_Fill);
    IconSlot->SetVerticalAlignment(VAlign_Fill);

    // 数量角标：右下角小字（x1 起），仅数量 > 1 时显示
    CountLabel = MakeLabel(WidgetTree, TEXT(""), 12, FLinearColor::White, true);
    UOverlaySlot* CountSlot = Content->AddChildToOverlay(CountLabel);
    CountSlot->SetHorizontalAlignment(HAlign_Right);
    CountSlot->SetVerticalAlignment(VAlign_Bottom);
    CountSlot->SetPadding(FMargin(0, 0, 2, 0));
    CountLabel->SetVisibility(ESlateVisibility::HitTestInvisible);

    SlotButton->AddChild(SlotBorder);
    if (UButtonSlot* BorderSlot = Cast<UButtonSlot>(SlotBorder->Slot))
    {
        BorderSlot->SetPadding(FMargin(0.f));
        BorderSlot->SetHorizontalAlignment(HAlign_Fill);
        BorderSlot->SetVerticalAlignment(VAlign_Fill);
    }

    SlotButton->OnClicked.AddDynamic(this, &UInventorySlotWidget::HandleClicked);
    ClearItem();
}

void UInventorySlotWidget::SetItem(UTexture2D* Icon, int32 Count, const FString& ItemName)
{
    if (IconImage)
    {
        FSlateBrush ImgBrush = IconImage->GetBrush();
        ImgBrush.DrawAs = ESlateBrushDrawType::Image;
        ImgBrush.ImageSize = FVector2D(SlotSize - 14.f, SlotSize - 14.f);
        if (Icon)
        {
            ImgBrush.SetResourceObject(Icon);
        }
        else
        {
            // 暂无图标时给个纯色占位（灰色块），接口阶段视觉可辨识
            ImgBrush.TintColor = FSlateColor(FLinearColor(0.35f, 0.38f, 0.45f, 0.9f));
            ImgBrush.SetResourceObject(nullptr);
        }
        IconImage->SetBrush(ImgBrush);
    }
    if (CountLabel)
    {
        CountLabel->SetText(Count > 1 ? FText::FromString(FString::Printf(TEXT("x%d"), Count)) : FText::GetEmpty());
    }
    if (SlotButton && !ItemName.IsEmpty())
    {
        SlotButton->SetToolTipText(FText::FromString(ItemName));
    }
    if (SlotBorder)
    {
        SlotBorder->SetBrush(FSlateRoundedBoxBrush(SlotBg, SlotRadius, SlotFilledOutline, 1.f));
    }
}

void UInventorySlotWidget::ClearItem()
{
    if (IconImage)
    {
        // 清空：透明空刷（ESlateBrushDrawType 无 NoImage，用透明色 Image 等效）
        FSlateBrush ImgBrush;
        ImgBrush.DrawAs = ESlateBrushDrawType::Image;
        ImgBrush.TintColor = FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
        ImgBrush.SetResourceObject(nullptr);
        ImgBrush.ImageSize = FVector2D(SlotSize - 14.f, SlotSize - 14.f);
        IconImage->SetBrush(ImgBrush);
    }
    if (CountLabel)
    {
        CountLabel->SetText(FText::GetEmpty());
    }
    if (SlotBorder)
    {
        SlotBorder->SetBrush(FSlateRoundedBoxBrush(SlotBg, SlotRadius, SlotCellOutline, 1.f));
    }
}

void UInventorySlotWidget::HandleClicked()
{
    OnSlotClicked.Broadcast(static_cast<int32>(SlotKind), SlotKey);
}
