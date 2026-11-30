#include "Config/UI/SimSettingsParamRowWidget.h"

#include "UI/Common/SimPanelStyle.h"
#include "Styling/CoreStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CheckBox.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"

using namespace SimPanelStyle;

namespace
{
    const FLinearColor InputBg(0.09f, 0.11f, 0.17f, 1.f);
    const FLinearColor InputFocusBg(0.07f, 0.09f, 0.14f, 1.f);
    /** 数值参数输入框宽度：数值通常只有几位数字，固定窄宽度避免拉满整行 */
    constexpr float NumericInputWidth = 120.f;
    /** 键名列固定宽度：所有常规参数的值按此列左对齐（加宽以容纳较长的参数名） */
    constexpr float KeyColumnWidth = 250.f;
    /** 长名参数解除限宽后，名字与值之间的间距（避免紧挨着键名） */
    constexpr float KeyShiftGap = 16.f;
    constexpr float KeyCharWidthAscii = 8.f;
    constexpr float KeyCharWidthWide = 15.f;
}

namespace SimSettingsRowStyle
{
    FEditableTextBoxStyle MakeTextBoxStyle()
    {
        FEditableTextBoxStyle Style = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
        Style.SetBackgroundImageNormal(MakeRoundBrush(InputBg, 4.f));
        Style.SetBackgroundImageHovered(MakeRoundBrush(InputBg, 4.f, FLinearColor::White, 1.f));
        Style.SetBackgroundImageFocused(MakeRoundBrush(InputFocusBg, 4.f, Accent, 1.f));
        Style.SetBackgroundImageReadOnly(MakeRoundBrush(InputBg, 4.f));
        Style.SetForegroundColor(FSlateColor(FLinearColor::White));
        Style.SetReadOnlyForegroundColor(FSlateColor(ParamLabelColor));
        Style.SetPadding(FMargin(6, 3));
        // 输入框/提示文字放大加粗到与整体面板一致（默认核心样式字号偏小偏细）
        Style.TextStyle.Font = FCoreStyle::GetDefaultFontStyle("Bold", 14);
        return Style;
    }

    float EstimateKeyWidth(const FString& Key)
    {
        float Width = 0.f;
        for (const TCHAR C : Key)
        {
            Width += (static_cast<uint32>(C) > 127) ? KeyCharWidthWide : KeyCharWidthAscii;
        }
        return Width;
    }
}

void USimSettingsParamRowWidget::SetupParamRow(const FSimSettingParam& Param)
{
    OriginalValue = Param.RawValue;
    RowType = Param.Type == 0 || Param.Type == 1 || Param.Type == 2 ? Param.Type : 3;

    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
        *FString::Printf(TEXT("ParamRow_%s"), *Param.Key));
    WidgetTree->RootWidget = Row;

    // 键名：常规参数固定列宽对齐；仅当估算宽度超过固定列宽时才解除限宽并留出间距
    if (SimSettingsRowStyle::EstimateKeyWidth(Param.Key) > KeyColumnWidth)
    {
        KeyLabel = MakeLabel(WidgetTree, Param.Key, 14, ParamLabelColor, true);
        UHorizontalBoxSlot* LongKeySlot = Row->AddChildToHorizontalBox(KeyLabel);
        LongKeySlot->SetVerticalAlignment(VAlign_Center);
        LongKeySlot->SetPadding(FMargin(0, 0, KeyShiftGap, 0));
    }
    else
    {
        USizeBox* KeyBox = WidgetTree->ConstructWidget<USizeBox>();
        KeyBox->SetWidthOverride(KeyColumnWidth);
        KeyLabel = MakeLabel(WidgetTree, Param.Key, 14, ParamLabelColor, true);
        KeyBox->SetContent(KeyLabel);
        Row->AddChildToHorizontalBox(KeyBox)->SetVerticalAlignment(VAlign_Center);
    }

    if (RowType == 0)
    {
        // 布尔 → 复选框
        CheckBox = WidgetTree->ConstructWidget<UCheckBox>();
        CheckBox->SetWidgetStyle(MakeCheckBoxStyle());
        CheckBox->SetIsChecked(Param.RawValue == TEXT("true"));
        Row->AddChildToHorizontalBox(CheckBox)->SetVerticalAlignment(VAlign_Center);
    }
    else if (RowType == 1 || RowType == 2)
    {
        // 数值/字符串 → 文本框；数值固定窄宽度，字符串拉满整行
        TextBox = WidgetTree->ConstructWidget<UEditableTextBox>();
        TextBox->SetWidgetStyle(SimSettingsRowStyle::MakeTextBoxStyle());
        TextBox->SetText(FText::FromString(Param.RawValue));
        UWidget* ValueWidget = TextBox;
        if (RowType == 1)
        {
            USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>();
            ValueBox->SetWidthOverride(NumericInputWidth);
            ValueBox->SetContent(TextBox);
            ValueWidget = ValueBox;
        }
        UHorizontalBoxSlot* BoxSlot = Row->AddChildToHorizontalBox(ValueWidget);
        BoxSlot->SetVerticalAlignment(VAlign_Center);
        if (RowType != 1)
        {
            BoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        }
    }
    else
    {
        // 复合值：只读展示
        UTextBlock* ReadOnly = MakeLabel(WidgetTree, Param.RawValue, 13, NoteColor);
        ReadOnly->SetAutoWrapText(true);
        Row->AddChildToHorizontalBox(ReadOnly);
    }
}

FString USimSettingsParamRowWidget::GetValue() const
{
    switch (RowType)
    {
    case 0:
        return CheckBox && CheckBox->IsChecked() ? TEXT("true") : TEXT("false");
    case 1:
    case 2:
        return TextBox ? TextBox->GetText().ToString() : OriginalValue;
    default:
        return OriginalValue;
    }
}
