#include "ControlTargetCategoryWidget.h"

#include "Switch/UI/ControlSwitchStyle.h"
#include "UI/Common/SimPanelStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/TextBlock.h"

using namespace SimPanelStyle;
using namespace ControlSwitchStyle;

void UControlTargetCategoryWidget::SetupCategory(int32 InIndex, const FString& InLabel)
{
    CategoryIndex = InIndex;
    TabButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),
        *FString::Printf(TEXT("Category%d"), InIndex));
    WidgetTree->RootWidget = TabButton;

    UTextBlock* Label = MakeLabel(WidgetTree, InLabel, 15, FLinearColor::White, true);
    TabButton->AddChild(Label);
    if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(Label->Slot))
    {
        ContentSlot->SetHorizontalAlignment(HAlign_Center);
        ContentSlot->SetVerticalAlignment(VAlign_Center);
    }
    TabButton->OnClicked.AddDynamic(this, &UControlTargetCategoryWidget::HandleClicked);
    ApplyStyle();
}

void UControlTargetCategoryWidget::SetSelected(bool bInSelected)
{
    if (bSelected == bInSelected)
    {
        return;
    }
    bSelected = bInSelected;
    ApplyStyle();
}

void UControlTargetCategoryWidget::ApplyStyle()
{
    if (!TabButton)
    {
        return;
    }
    const FLinearColor Outline = bSelected ? Accent : FLinearColor(0.f, 0.f, 0.f, 0.f);
    FButtonStyle Style = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
    Style.Normal = FSlateRoundedBoxBrush(bSelected ? EntryHoverBg : EntryBg, 6.f, Outline, 1.5f);
    Style.Hovered = FSlateRoundedBoxBrush(EntryHoverBg, 6.f, Outline, 1.5f);
    Style.Pressed = FSlateRoundedBoxBrush(EntryPressBg, 6.f, bSelected ? Accent : Outline, 1.5f);
    Style.SetNormalPadding(FMargin(18.f, 5.f));
    Style.SetPressedPadding(FMargin(18.f, 5.f));
    TabButton->SetStyle(Style);
}

void UControlTargetCategoryWidget::HandleClicked()
{
    OnCategoryClicked.Broadcast(CategoryIndex);
}
