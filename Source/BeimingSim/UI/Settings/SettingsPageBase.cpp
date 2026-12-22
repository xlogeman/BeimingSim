#include "SettingsPageBase.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Blueprint/WidgetTree.h"
#include "UI/Common/SimPanelStyle.h"

void USettingsPageBase::BuildPage()
{
    WidgetTree->RootWidget = BuildContent();
}

void USettingsPageBase::AddOptionRow(UVerticalBox* Parent, const FString& Label, UWidget* Content)
{
    using namespace SimPanelStyle;

    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();

    UTextBlock* LabelText = MakeLabel(WidgetTree, Label, 14, ParamLabelColor);
    USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>();
    LabelBox->SetWidthOverride(130.f);
    LabelBox->SetContent(LabelText);
    UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(LabelBox);
    LabelSlot->SetVerticalAlignment(VAlign_Center);

    USizeBox* ContentBox = WidgetTree->ConstructWidget<USizeBox>();
    ContentBox->SetWidthOverride(300.f);
    ContentBox->SetHeightOverride(32.f);
    ContentBox->SetContent(Content);
    UHorizontalBoxSlot* ContentSlot = Row->AddChildToHorizontalBox(ContentBox);
    ContentSlot->SetVerticalAlignment(VAlign_Center);
    ContentSlot->SetHorizontalAlignment(HAlign_Fill);

    Parent->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 6));
}
