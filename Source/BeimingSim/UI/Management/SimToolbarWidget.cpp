#include "SimToolbarWidget.h"
#include "UI/Common/SimPanelStyle.h"
#include "Components/Image.h"
#include "Components/SizeBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Engine/Texture2D.h"
#include "Misc/PackageName.h"

void USimToolbarWidget::Build()
{
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    auto* Root = WidgetTree->ConstructWidget<UOverlay>();
    WidgetTree->RootWidget = Root;
    Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Row = WidgetTree->ConstructWidget<UHorizontalBox>();
    Row->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    auto* Anchor = Root->AddChildToOverlay(Row);
    Anchor->SetHorizontalAlignment(HAlign_Right);
    Anchor->SetVerticalAlignment(VAlign_Top);
    Anchor->SetPadding(FMargin(0, 22, 24, 0));
}

UButton* USimToolbarWidget::AddAction(const FString& Label, const FString& Key, const FString& Icon,
    EHorizontalAlignment Side)
{
    using namespace SimPanelStyle;
    auto* Box = WidgetTree->ConstructWidget<USizeBox>();
    Box->SetWidthOverride(68);
    Box->SetHeightOverride(64);
    Box->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    if (Side == HAlign_Left)
    {
        auto* Anchor = CastChecked<UOverlay>(WidgetTree->RootWidget)->AddChildToOverlay(Box);
        Anchor->SetHorizontalAlignment(HAlign_Left);
        Anchor->SetVerticalAlignment(VAlign_Top);
        Anchor->SetPadding(FMargin(24, 22, 0, 0));
    }
    else
    {
        Row->AddChildToHorizontalBox(Box)->SetPadding(FMargin(8, 0, 0, 0));
    }

    auto* Button = WidgetTree->ConstructWidget<UButton>();
    Box->AddChild(Button);
    auto Style = MakeButtonStyle(false);
    Style.SetNormal(FSlateRoundedBoxBrush(PanelBg, 12.f));
    Style.SetHovered(FSlateRoundedBoxBrush(AccentPress, 12.f));
    Style.SetPressed(FSlateRoundedBoxBrush(BtnPressBg, 12.f));
    Button->SetStyle(Style);
    Button->SetCursor(EMouseCursor::Hand);
    Button->SetToolTipText(FText::FromString(Label + TEXT(" (") + Key + TEXT(")")));

    auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
    auto* SlotContent = CastChecked<UButtonSlot>(Button->AddChild(Column));
    SlotContent->SetHorizontalAlignment(HAlign_Center);
    SlotContent->SetVerticalAlignment(VAlign_Center);
    SlotContent->SetPadding(FMargin(0));
    auto* Face = WidgetTree->ConstructWidget<USizeBox>();
    Face->SetHeightOverride(32);
    Column->AddChildToVerticalBox(Face)->SetHorizontalAlignment(HAlign_Center);
    const FString Package = TEXT("/Game/UI/HUD/Icons/T_Icon_") + Icon;
    auto* Texture = FPackageName::DoesPackageExist(Package)
        ? LoadObject<UTexture2D>(nullptr, *(Package + TEXT(".T_Icon_") + Icon)) : nullptr;
    if (Texture)
    {
        Face->SetWidthOverride(32);
        auto* Image = WidgetTree->ConstructWidget<UImage>();
        Image->SetBrushFromTexture(Texture);
        Face->AddChild(Image);
    }
    else
    {
        auto* Text = MakeLabel(WidgetTree, Label, 14, FLinearColor::White, true);
        CastChecked<USizeBoxSlot>(Face->AddChild(Text))->SetVerticalAlignment(VAlign_Center);
    }
    Column->AddChildToVerticalBox(MakeLabel(WidgetTree, Key, 10, FLinearColor(0.55f, 0.84f, 1.f), true))
        ->SetHorizontalAlignment(HAlign_Center);
    return Button;
}

