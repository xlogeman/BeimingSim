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

void USimToolbarWidget::SetShown(bool bShown)
{
    if (bTargetShown == bShown)
    {
        return;
    }
    bTargetShown = bShown;
    // 渐隐立即停止命中。渐显时解除折叠，让 NativeTick 继续推进。
    SetVisibility(bShown && RevealProgress >= 1.f
        ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::HitTestInvisible);
}

void USimToolbarWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (bTargetShown && RevealProgress >= 1.f)
    {
        return;
    }

    // 保留当前进度，快速开关面板时从当前位置反向播放。
    const float Rate = bTargetShown ? 1.f / 0.18f : -1.f / 0.14f;
    RevealProgress = FMath::Clamp(RevealProgress + InDeltaTime * Rate, 0.f, 1.f);
    const float Alpha = FMath::SmoothStep(0.f, 1.f, RevealProgress);
    SetRenderOpacity(Alpha);
    SetRenderTranslation(FVector2D(0.f, -12.f * (1.f - Alpha)));
    if (RevealProgress <= 0.f)
    {
        SetVisibility(ESlateVisibility::Collapsed);
    }
    else if (RevealProgress >= 1.f)
    {
        SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    }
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

