#include "VideoSettingsPage.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Blueprint/WidgetTree.h"
#include "UI/Common/SimPanelStyle.h"

UWidget* UVideoSettingsPage::BuildContent()
{
    using namespace SimPanelStyle;

    UVerticalBox* PageBox = WidgetTree->ConstructWidget<UVerticalBox>();
    UVerticalBoxSlot* HintSlot = PageBox->AddChildToVerticalBox(
        MakeLabel(WidgetTree, TEXT("视频设置功能待开发"), 14, ParamLabelColor));
    HintSlot->SetPadding(FMargin(0, 24, 0, 0));
    HintSlot->SetHorizontalAlignment(HAlign_Center);
    return PageBox;
}

void UVideoSettingsPage::LoadFromSettings()
{
}

void UVideoSettingsPage::ApplySettings()
{
}

void UVideoSettingsPage::ApplyDefaults()
{
}
