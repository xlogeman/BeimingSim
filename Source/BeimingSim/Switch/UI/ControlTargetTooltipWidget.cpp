#include "ControlTargetTooltipWidget.h"
#include "ControlTargetEntryData.h"
#include "Engine/Texture.h"
#include "Switch/UI/ControlSwitchStyle.h"
#include "UI/Common/SimPanelStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Blueprint/WidgetTree.h"

using namespace SimPanelStyle;
using namespace ControlSwitchStyle;

void UControlTargetTooltipWidget::Build()
{
    UBorder* TooltipBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TooltipBorder"));
    WidgetTree->RootWidget = TooltipBorder;
    TooltipBorder->SetBrush(FSlateRoundedBoxBrush(TooltipBg, TooltipRadius, Accent, 1.f));
    TooltipBorder->SetPadding(FMargin(12.f));

    UVerticalBox* TipBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TipBox"));
    TooltipBorder->SetContent(TipBox);

    // 大图预览
    UBorder* TipFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TipFrame"));
    TipFrame->SetBrush(FSlateRoundedBoxBrush(ThumbBg, 6.f));
    TipFrame->SetPadding(FMargin(4.f));
    TipFrame->SetHorizontalAlignment(HAlign_Fill);
    TooltipImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("TipImage"));
    FSlateBrush ImgBrush;
    ImgBrush.DrawAs = ESlateBrushDrawType::Image;
    ImgBrush.ImageSize = TooltipImageSize;
    TooltipImage->SetBrush(ImgBrush);
    TipFrame->SetContent(TooltipImage);

    USizeBox* ImageBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TipImageBox"));
    ImageBox->SetWidthOverride(TooltipImageSize.X + 8.f);
    ImageBox->SetHeightOverride(TooltipImageSize.Y + 8.f);
    ImageBox->SetContent(TipFrame);
    TipBox->AddChildToVerticalBox(ImageBox);
    TooltipImageBox = ImageBox;

    // 机型名
    TooltipNameLabel = MakeLabel(TEXT(""), 18, Accent);
    TipBox->AddChildToVerticalBox(TooltipNameLabel)->SetPadding(FMargin(0, 10, 0, 4));

    // 介绍文字（固定宽度强制换行）
    TooltipDescLabel = MakeLabel(TEXT(""), 13, FLinearColor::White);
    TooltipDescLabel->SetAutoWrapText(true);
    USizeBox* DescBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TipDescBox"));
    DescBox->SetWidthOverride(TooltipTextWidth);
    DescBox->SetContent(TooltipDescLabel);
    TipBox->AddChildToVerticalBox(DescBox);

    // 参数列表（每行"名称：值"，显示时按内容重建）
    TooltipParamBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TipParams"));
    TipBox->AddChildToVerticalBox(TooltipParamBox)->SetPadding(FMargin(0, 8, 0, 0));
    SetVisibility(ESlateVisibility::Collapsed);
}

void UControlTargetTooltipWidget::Present(const FControlTargetEntryData& Entry,
    const FString& Fallback, bool bKeepImageSpace)
{
    TooltipImageBox->SetVisibility(Entry.Thumbnail || bKeepImageSpace
        ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    FSlateBrush Brush;
    Brush.DrawAs = ESlateBrushDrawType::Image;
    Brush.ImageSize = TooltipImageSize;
    Brush.SetResourceObject(Entry.Thumbnail.Get());
    TooltipImage->SetBrush(Brush);
    TooltipNameLabel->SetText(FText::FromString(Entry.Name));
    TooltipDescLabel->SetText(Entry.Description.IsEmpty() ? FText::FromString(Fallback) : Entry.Description);
    if (TooltipParamBox)
    {
        TooltipParamBox->ClearChildren();
        for (const FDroneModelParam& Param : Entry.Params)
        {
            if (Param.Name.IsEmpty())
            {
                continue;
            }
            UTextBlock* Row = MakeLabel(Param.Name + TEXT("：") + Param.Value.ToString(), 12, ParamLabelColor);
            TooltipParamBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 2));
        }
        // 没有可展示的参数时隐藏参数区，避免残留空白
        TooltipParamBox->SetVisibility(TooltipParamBox->GetChildrenCount() > 0
            ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    }
    SetVisibility(ESlateVisibility::HitTestInvisible);
}

UTextBlock* UControlTargetTooltipWidget::MakeLabel(const FString& Text, int32 FontSize, FLinearColor Color) const
{
    // 本面板所有文字均为粗体（保持既有视觉），走共享样式工厂
    return SimPanelStyle::MakeLabel(WidgetTree, Text, FontSize, Color, /*bBold*/ true);
}
