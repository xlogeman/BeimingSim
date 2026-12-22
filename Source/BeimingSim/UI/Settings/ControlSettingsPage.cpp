#include "ControlSettingsPage.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Blueprint/WidgetTree.h"
#include "UI/Common/SimPanelStyle.h"

UWidget* UControlSettingsPage::BuildContent()
{
    using namespace SimPanelStyle;

    UVerticalBox* PageBox = WidgetTree->ConstructWidget<UVerticalBox>();
    UVerticalBoxSlot* HintSlot = PageBox->AddChildToVerticalBox(
        MakeLabel(WidgetTree, TEXT("操作设置功能开发中"), 14, ParamLabelColor));
    HintSlot->SetPadding(FMargin(0, 24, 0, 0));
    HintSlot->SetHorizontalAlignment(HAlign_Center);
    return PageBox;
}
