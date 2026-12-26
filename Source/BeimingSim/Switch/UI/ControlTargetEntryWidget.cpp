#include "Switch/UI/ControlTargetEntryWidget.h"

#include "Switch/UI/ControlSwitchStyle.h"
// 背包图标归属 Character 模块的背包样式
#include "Character/UI/InventoryStyle.h"
#include "UI/Common/SimPanelStyle.h"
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
using namespace ControlSwitchStyle;

void UControlTargetEntryWidget::SetupEntry(int32 InIndex, FControlTargetEntryData InData, bool bInShowSettings,
    bool bInShowBackpack, bool bInShowPayload)
{
    EntryIndex = InIndex;
    Data = MoveTemp(InData);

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
    // 默认占位底色：预览截图缺失时方块显示深灰而非刺眼白色
    ThumbImage->SetColorAndOpacity(ThumbPlaceholder);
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
    NameLabel = MakeLabel(WidgetTree, Data.Name, 16, FLinearColor::White, true);
    NameLabel->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(NameLabel);
    LabelSlot->SetVerticalAlignment(VAlign_Center);
    LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    LabelSlot->SetPadding(FMargin(0, 0, 12, 0));

    // 行尾方形小图标按钮的公共构建逻辑（齿轮/背包共用样式与图标排版）
    auto MakeIconButton = [this, InIndex](const FString& BtnName, UTexture2D* Icon,
        const FString& TipText) -> UButton*
    {
        UButton* IconBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),
            *FString::Printf(TEXT("%s%d"), *BtnName, InIndex));
        FButtonStyle IconBtnStyle = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
        IconBtnStyle.Normal = FSlateRoundedBoxBrush(GearBtnBg, EntryRadius, GearBtnOutline, 1.f);
        IconBtnStyle.Hovered = FSlateRoundedBoxBrush(GearBtnHoverBg, EntryRadius, GearBtnOutline, 1.f);
        IconBtnStyle.Pressed = FSlateRoundedBoxBrush(GearBtnPressBg, EntryRadius, GearBtnOutline, 1.f);
        IconBtnStyle.SetNormalPadding(FMargin(GearButtonPad));
        IconBtnStyle.SetPressedPadding(FMargin(GearButtonPad));
        IconBtn->SetStyle(IconBtnStyle);
        IconBtn->SetToolTipText(FText::FromString(TipText));

        if (Icon)
        {
            UImage* IconImg = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),
                *FString::Printf(TEXT("%sIcon%d"), *BtnName, InIndex));
            FSlateBrush IconBrush;
            IconBrush.DrawAs = ESlateBrushDrawType::Image;
            IconBrush.ImageSize = FVector2D(GearIconDisplaySize, GearIconDisplaySize);
            IconBrush.SetResourceObject(Icon);
            IconImg->SetBrush(IconBrush);
            IconImg->SetColorAndOpacity(ParamLabelColor);
            IconBtn->AddChild(IconImg);
            if (UButtonSlot* ImgSlot = Cast<UButtonSlot>(IconImg->Slot))
            {
                ImgSlot->SetHorizontalAlignment(HAlign_Center);
                ImgSlot->SetVerticalAlignment(VAlign_Center);
            }
        }
        else
        {
            UTextBlock* FallbackLabel = MakeLabel(WidgetTree, BtnName, 12, ParamLabelColor, true);
            FallbackLabel->SetJustification(ETextJustify::Center);
            FallbackLabel->SetMinDesiredWidth(48.f);
            IconBtn->AddChild(FallbackLabel);
        }
        return IconBtn;
    };

    if (bInShowSettings)
    {
        // 行尾"设置"按钮：嵌套按钮，点击不会触发外层条目选中
        SettingsButton = MakeIconButton(TEXT("Settings"), GetGearIconTexture(),
            TEXT("设置：打开该机型的仿真参数配置"));
        SettingsButton->OnClicked.AddDynamic(this, &UControlTargetEntryWidget::HandleSettingsClicked);
        Row->AddChildToHorizontalBox(SettingsButton)->SetVerticalAlignment(VAlign_Center);
    }

    if (bInShowPayload)
    {
        // 行尾"挂载"按钮：打开该机型的外设挂载面板（无图标时回退文字标签）
        PayloadButton = MakeIconButton(TEXT("挂载"), nullptr,
            TEXT("挂载：打开该机型的外设挂载面板"));
        PayloadButton->OnClicked.AddDynamic(this, &UControlTargetEntryWidget::HandlePayloadClicked);
        UHorizontalBoxSlot* PayloadSlot = Row->AddChildToHorizontalBox(PayloadButton);
        PayloadSlot->SetPadding(FMargin(8, 0, 0, 0));
        PayloadSlot->SetVerticalAlignment(VAlign_Center);
    }

    if (bInShowBackpack)
    {
        // 行尾"背包"按钮：打开该角色的装备/背包面板
        BackpackButton = MakeIconButton(TEXT("Backpack"), InventoryStyle::GetBagIconTexture(),
            TEXT("背包：打开该角色的装备与背包"));
        BackpackButton->OnClicked.AddDynamic(this, &UControlTargetEntryWidget::HandleBackpackClicked);
        UHorizontalBoxSlot* BackpackSlot = Row->AddChildToHorizontalBox(BackpackButton);
        BackpackSlot->SetPadding(FMargin(8, 0, 0, 0));
        BackpackSlot->SetVerticalAlignment(VAlign_Center);
    }

    EntryButton->AddChild(Row);
    if (UButtonSlot* BtnContentSlot = Cast<UButtonSlot>(Row->Slot))
    {
        BtnContentSlot->SetPadding(FMargin(0.f));
        BtnContentSlot->SetHorizontalAlignment(HAlign_Fill);
        BtnContentSlot->SetVerticalAlignment(VAlign_Fill);
    }

    EntryButton->OnClicked.AddDynamic(this, &UControlTargetEntryWidget::HandleEntryClicked);
    EntryButton->OnHovered.AddDynamic(this, &UControlTargetEntryWidget::HandleEntryHovered);
    EntryButton->OnUnhovered.AddDynamic(this, &UControlTargetEntryWidget::HandleEntryUnhovered);

    SetThumbnail(Data.Thumbnail.Get());
    ApplyStyle();
}

void UControlTargetEntryWidget::SetThumbnail(UTexture* InThumbnail)
{
    if (!ThumbImage || !InThumbnail)
    {
        return;
    }
    FSlateBrush ImgBrush = ThumbImage->GetBrush();
    ImgBrush.SetResourceObject(InThumbnail);
    ImgBrush.ImageSize = ThumbSize;
    ThumbImage->SetBrush(ImgBrush);
    ThumbImage->SetColorAndOpacity(FLinearColor::White);
}

void UControlTargetEntryWidget::SetSelected(bool bInSelected)
{
    if (bSelected == bInSelected)
    {
        return;
    }
    bSelected = bInSelected;
    ApplyStyle();
}

UButton* UControlTargetEntryWidget::GetEntryButton() const
{
    return EntryButton.Get();
}

void UControlTargetEntryWidget::ApplyStyle()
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

void UControlTargetEntryWidget::HandleEntryClicked()
{
    OnEntryClicked.Broadcast(EntryIndex);
}

void UControlTargetEntryWidget::HandleEntryHovered()
{
    OnEntryHovered.Broadcast(EntryIndex);
}

void UControlTargetEntryWidget::HandleEntryUnhovered()
{
    OnEntryUnhovered.Broadcast();
}

void UControlTargetEntryWidget::HandleSettingsClicked()
{
    OnEntrySettings.Broadcast(EntryIndex);
}

void UControlTargetEntryWidget::HandlePayloadClicked()
{
    OnEntryPayload.Broadcast(EntryIndex);
}

void UControlTargetEntryWidget::HandleBackpackClicked()
{
    OnEntryBackpack.Broadcast(EntryIndex);
}
