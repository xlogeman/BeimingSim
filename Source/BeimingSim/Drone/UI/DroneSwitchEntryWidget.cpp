#include "Drone/UI/DroneSwitchEntryWidget.h"

#include "Drone/UI/DroneSwitchStyle.h"
#include "Config/UI/SimPanelStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"

using namespace SimPanelStyle;
using namespace DroneSwitchStyle;

void UDroneSwitchEntryWidget::SetupEntry(int32 InIndex, const FString& InLabel, bool bInShowSettings)
{
    EntryIndex = InIndex;

    EntryButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),
        *FString::Printf(TEXT("EntryButton%d"), InIndex));
    WidgetTree->RootWidget = EntryButton;

    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
        *FString::Printf(TEXT("EntryRow%d"), InIndex));

    // 预览图：固定尺寸方块，固定放行首，所有条目天然左对齐
    UBorder* ThumbFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),
        *FString::Printf(TEXT("ThumbFrame%d"), InIndex));
    ThumbFrame->SetBrush(FSlateRoundedBoxBrush(ThumbBg, 4.f));
    ThumbFrame->SetPadding(FMargin(3.f));
    ThumbFrame->SetHorizontalAlignment(HAlign_Center);
    ThumbFrame->SetVerticalAlignment(VAlign_Center);

    ThumbImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),
        *FString::Printf(TEXT("Thumb%d"), InIndex));
    FSlateBrush ImgBrush;
    ImgBrush.DrawAs = ESlateBrushDrawType::Image;
    ImgBrush.ImageSize = ThumbSize;
    ThumbImage->SetBrush(ImgBrush);
    ThumbFrame->SetContent(ThumbImage);

    USizeBox* ThumbBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),
        *FString::Printf(TEXT("ThumbBox%d"), InIndex));
    ThumbBox->SetWidthOverride(ThumbSize.X + 6.f);
    ThumbBox->SetHeightOverride(ThumbSize.Y + 6.f);
    ThumbBox->SetContent(ThumbFrame);

    UHorizontalBoxSlot* ImgSlot = Row->AddChildToHorizontalBox(ThumbBox);
    ImgSlot->SetPadding(FMargin(0, 0, 14, 0));
    ImgSlot->SetVerticalAlignment(VAlign_Center);

    // 名称：Fill 槽位下超长名字不挤压行尾按钮，超出宽度用省略号截断
    NameLabel = MakeLabel(WidgetTree, InLabel, 16, FLinearColor::White, true);
    NameLabel->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(NameLabel);
    LabelSlot->SetVerticalAlignment(VAlign_Center);
    LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    LabelSlot->SetPadding(FMargin(0, 0, 12, 0));

    if (bInShowSettings)
    {
        // 行尾"设置"按钮：嵌套按钮，点击不会触发外层条目选中
        SettingsButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),
            *FString::Printf(TEXT("Settings%d"), InIndex));
        FButtonStyle SettingsStyle = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
        SettingsStyle.Normal = FSlateRoundedBoxBrush(GearBtnBg, EntryRadius, GearBtnOutline, 1.f);
        SettingsStyle.Hovered = FSlateRoundedBoxBrush(GearBtnHoverBg, EntryRadius, GearBtnOutline, 1.f);
        SettingsStyle.Pressed = FSlateRoundedBoxBrush(GearBtnPressBg, EntryRadius, GearBtnOutline, 1.f);
        SettingsStyle.SetNormalPadding(FMargin(GearButtonPad));
        SettingsStyle.SetPressedPadding(FMargin(GearButtonPad));
        SettingsButton->SetStyle(SettingsStyle);

        if (UTexture2D* GearTex = GetGearIconTexture())
        {
            SettingsButton->SetToolTipText(FText::FromString(TEXT("设置：打开该机型的仿真参数配置")));
            UImage* GearImg = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),
                *FString::Printf(TEXT("GearIcon%d"), InIndex));
            FSlateBrush GearBrush;
            GearBrush.DrawAs = ESlateBrushDrawType::Image;
            GearBrush.ImageSize = FVector2D(GearIconDisplaySize, GearIconDisplaySize);
            GearBrush.SetResourceObject(GearTex);
            GearImg->SetBrush(GearBrush);
            GearImg->SetColorAndOpacity(ParamLabelColor);
            SettingsButton->AddChild(GearImg);
            if (UButtonSlot* GearSlot = Cast<UButtonSlot>(GearImg->Slot))
            {
                GearSlot->SetHorizontalAlignment(HAlign_Center);
                GearSlot->SetVerticalAlignment(VAlign_Center);
            }
        }
        else
        {
            UTextBlock* SettingsLabel = MakeLabel(WidgetTree, TEXT("设置"), 12, ParamLabelColor, true);
            SettingsLabel->SetJustification(ETextJustify::Center);
            SettingsLabel->SetMinDesiredWidth(48.f);
            SettingsButton->AddChild(SettingsLabel);
        }
        SettingsButton->OnClicked.AddDynamic(this, &UDroneSwitchEntryWidget::HandleSettingsClicked);
        Row->AddChildToHorizontalBox(SettingsButton)->SetVerticalAlignment(VAlign_Center);
    }

    EntryButton->AddChild(Row);
    if (UButtonSlot* BtnContentSlot = Cast<UButtonSlot>(Row->Slot))
    {
        BtnContentSlot->SetPadding(FMargin(0.f));
        BtnContentSlot->SetHorizontalAlignment(HAlign_Fill);
        BtnContentSlot->SetVerticalAlignment(VAlign_Fill);
    }

    EntryButton->OnClicked.AddDynamic(this, &UDroneSwitchEntryWidget::HandleEntryClicked);
    EntryButton->OnHovered.AddDynamic(this, &UDroneSwitchEntryWidget::HandleEntryHovered);
    EntryButton->OnUnhovered.AddDynamic(this, &UDroneSwitchEntryWidget::HandleEntryUnhovered);

    ApplyStyle();
}

void UDroneSwitchEntryWidget::SetThumbnail(UTexture* InThumbnail)
{
    if (!ThumbImage || !InThumbnail)
    {
        return;
    }
    FSlateBrush ImgBrush = ThumbImage->GetBrush();
    ImgBrush.SetResourceObject(InThumbnail);
    ImgBrush.ImageSize = ThumbSize;
    ThumbImage->SetBrush(ImgBrush);
}

void UDroneSwitchEntryWidget::SetSelected(bool bInSelected)
{
    if (bSelected == bInSelected)
    {
        return;
    }
    bSelected = bInSelected;
    ApplyStyle();
}

UButton* UDroneSwitchEntryWidget::GetEntryButton() const
{
    return EntryButton.Get();
}

void UDroneSwitchEntryWidget::ApplyStyle()
{
    if (!EntryButton)
    {
        return;
    }
    // 描边宽度所有条目保持一致（仅颜色区分选中态），
    // 否则选中行会因描边向外多画一圈，导致整体比其他行大、向左凸出
    constexpr float OutlineWidth = 1.5f;
    const FLinearColor Outline = bSelected ? Accent : FLinearColor(0.f, 0.f, 0.f, 0.f);

    FButtonStyle Style = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
    // 行按钮保持可用（禁用整行会连同行内嵌套的"设置"按钮一起失效），
    // 选中态外观通过 Normal/Hovered/Pressed 样式表达
    Style.Normal = FSlateRoundedBoxBrush(EntryBg, EntryRadius, Outline, OutlineWidth);
    Style.Hovered = FSlateRoundedBoxBrush(bSelected ? EntryBg : EntryHoverBg, EntryRadius, Outline, OutlineWidth);
    Style.Pressed = FSlateRoundedBoxBrush(bSelected ? EntryBg : EntryPressBg, EntryRadius,
        bSelected ? Accent : Outline, OutlineWidth);
    Style.SetNormalPadding(FMargin(12.f, 8.f));
    Style.SetPressedPadding(FMargin(12.f, 8.f));
    EntryButton->SetStyle(Style);

    if (NameLabel)
    {
        NameLabel->SetColorAndOpacity(FSlateColor(bSelected ? Accent : FLinearColor::White));
    }
}

void UDroneSwitchEntryWidget::HandleEntryClicked()
{
    OnEntryClicked.Broadcast(EntryIndex);
}

void UDroneSwitchEntryWidget::HandleEntryHovered()
{
    OnEntryHovered.Broadcast(EntryIndex);
}

void UDroneSwitchEntryWidget::HandleEntryUnhovered()
{
    OnEntryUnhovered.Broadcast();
}

void UDroneSwitchEntryWidget::HandleSettingsClicked()
{
    OnEntrySettings.Broadcast(EntryIndex);
}

void UDroneSwitchCategoryWidget::SetupCategory(int32 InIndex, const FString& InLabel)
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
    TabButton->OnClicked.AddDynamic(this, &UDroneSwitchCategoryWidget::HandleClicked);
    ApplyStyle();
}

void UDroneSwitchCategoryWidget::SetSelected(bool bInSelected)
{
    if (bSelected == bInSelected)
    {
        return;
    }
    bSelected = bInSelected;
    ApplyStyle();
}

void UDroneSwitchCategoryWidget::ApplyStyle()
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

void UDroneSwitchCategoryWidget::HandleClicked()
{
    OnCategoryClicked.Broadcast(CategoryIndex);
}
