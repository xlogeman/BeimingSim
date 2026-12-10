#include "Camera/PiP/UI/CameraPiPEntryWidget.h"

#include "UI/Common/SimPanelStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

using namespace SimPanelStyle;

void UCameraPiPEntryWidget::SetupEntry(int32 InIndex, const FString& InLabel)
{
    EntryIndex = InIndex;

    EntryButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
    WidgetTree->RootWidget = EntryButton;

    FButtonStyle Style = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
    Style.Normal = MakeRoundBrush(BtnBg, 6.f);
    Style.Hovered = MakeRoundBrush(BtnHoverBg, 6.f);
    Style.Pressed = MakeRoundBrush(BtnPressBg, 6.f);
    Style.SetNormalPadding(FMargin(10, 6));
    Style.SetPressedPadding(FMargin(10, 6));
    EntryButton->SetStyle(Style);
    EntryButton->SetToolTipText(FText::FromString(TEXT("点击弹出该镜头的画中画窗口")));

    NameLabel = MakeLabel(WidgetTree, InLabel, 14, FLinearColor::White, false);
    NameLabel->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    EntryButton->AddChild(NameLabel);
    if (UButtonSlot* LabelSlot = Cast<UButtonSlot>(NameLabel->Slot))
    {
        LabelSlot->SetHorizontalAlignment(HAlign_Fill);
        LabelSlot->SetVerticalAlignment(VAlign_Fill);
    }

    EntryButton->OnClicked.AddDynamic(this, &UCameraPiPEntryWidget::HandleClicked);
}

void UCameraPiPEntryWidget::HandleClicked()
{
    OnEntryClicked.Broadcast(EntryIndex);
}
