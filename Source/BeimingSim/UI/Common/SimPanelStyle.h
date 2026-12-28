#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/Border.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Blueprint/WidgetTree.h"
#include "UObject/UnrealType.h"

/**
 * 三个纯 C++ 面板（ControlTargetSwitchWidget / SimEnvironmentWidget / SimSettingsWidget）
 * 共享的配色与控件样式工厂，保证各面板视觉一致。
 * 使用处 #include 后直接以 using namespace SimPanelStyle 引入。
 */
namespace SimPanelStyle
{
    // ---- 配色 ----
    inline const FLinearColor PanelBg(0.04f, 0.05f, 0.09f, 0.94f);
    inline const FLinearColor Accent(0.15f, 0.62f, 0.95f, 1.f);
    inline const FLinearColor AccentHover(0.24f, 0.72f, 1.f, 1.f);
    inline const FLinearColor AccentPress(0.10f, 0.48f, 0.78f, 1.f);
    inline const FLinearColor ParamLabelColor(0.62f, 0.68f, 0.76f, 1.f);
    inline const FLinearColor NoteColor(0.55f, 0.60f, 0.68f, 1.f);
    inline const FLinearColor TrackBg(0.24f, 0.27f, 0.34f, 1.f);
    inline const FLinearColor BtnBg(0.13f, 0.16f, 0.24f, 1.f);
    inline const FLinearColor BtnHoverBg(0.19f, 0.24f, 0.35f, 1.f);
    inline const FLinearColor BtnPressBg(0.10f, 0.12f, 0.19f, 1.f);
    // 危险操作（删除等）：红色系三态
    inline const FLinearColor DangerBg(0.72f, 0.18f, 0.16f, 1.f);
    inline const FLinearColor DangerHoverBg(0.86f, 0.26f, 0.23f, 1.f);
    inline const FLinearColor DangerPressBg(0.55f, 0.13f, 0.12f, 1.f);

    inline constexpr float PanelRadius = 12.f;

    /** 圆角矩形刷子（可指定尺寸，用于复选框/滑条拇指等需要固定大小的场合） */
    inline FSlateRoundedBoxBrush MakeRoundBrush(const FLinearColor& Color, float Radius,
        FVector2D Size = FVector2D::ZeroVector)
    {
        FSlateRoundedBoxBrush Brush(Color, Radius);
        if (Size != FVector2D::ZeroVector)
        {
            Brush.ImageSize = Size;
        }
        return Brush;
    }

    /** 带描边的圆角矩形刷子 */
    inline FSlateRoundedBoxBrush MakeRoundBrush(const FLinearColor& Color, float Radius,
        const FLinearColor& OutlineColor, float OutlineWidth, FVector2D Size = FVector2D::ZeroVector)
    {
        FSlateRoundedBoxBrush Brush(Color, Radius, OutlineColor, OutlineWidth);
        if (Size != FVector2D::ZeroVector)
        {
            Brush.ImageSize = Size;
        }
        return Brush;
    }

    inline FButtonStyle MakeButtonStyle(bool bPrimary, bool bDanger = false)
    {
        const FLinearColor Normal = bDanger ? DangerBg : (bPrimary ? Accent : BtnBg);
        const FLinearColor Hover = bDanger ? DangerHoverBg : (bPrimary ? AccentHover : BtnHoverBg);
        const FLinearColor Pressed = bDanger ? DangerPressBg : (bPrimary ? AccentPress : BtnPressBg);
        FButtonStyle Style;
        Style.SetNormal(MakeRoundBrush(Normal, 6.f));
        Style.SetHovered(MakeRoundBrush(Hover, 6.f));
        Style.SetPressed(MakeRoundBrush(Pressed, 6.f));
        Style.SetNormalPadding(FMargin(12, 4));
        Style.SetPressedPadding(FMargin(12, 4));
        return Style;
    }

    inline FCheckBoxStyle MakeCheckBoxStyle()
    {
        FCheckBoxStyle Style = FCoreStyle::Get().GetWidgetStyle<FCheckBoxStyle>("CheckBox");
        const FVector2D Size(18.f, 18.f);
        Style.SetUncheckedImage(MakeRoundBrush(TrackBg, 4.f, Size));
        Style.SetUncheckedHoveredImage(MakeRoundBrush(FLinearColor(0.30f, 0.34f, 0.42f, 1.f), 4.f, Size));
        Style.SetUncheckedPressedImage(MakeRoundBrush(TrackBg, 4.f, Size));
        Style.SetCheckedImage(MakeRoundBrush(Accent, 4.f, Size));
        Style.SetCheckedHoveredImage(MakeRoundBrush(AccentHover, 4.f, Size));
        Style.SetCheckedPressedImage(MakeRoundBrush(AccentPress, 4.f, Size));
        return Style;
    }

    inline FSliderStyle MakeSliderStyle()
    {
        // 基于引擎默认样式微调：细轨道 + 圆形强调色拇指
        FSliderStyle Style = FCoreStyle::Get().GetWidgetStyle<FSliderStyle>("Slider");
        Style.SetNormalBarImage(MakeRoundBrush(TrackBg, 3.f));
        Style.SetHoveredBarImage(MakeRoundBrush(TrackBg, 3.f));
        Style.SetNormalThumbImage(MakeRoundBrush(Accent, 8.f, FVector2D(14.f, 14.f)));
        Style.SetHoveredThumbImage(MakeRoundBrush(AccentHover, 8.f, FVector2D(14.f, 14.f)));
        Style.SetBarThickness(5.f);
        return Style;
    }

    inline UTextBlock* MakeLabel(UWidgetTree* Tree, const FString& Text, int32 FontSize,
        FLinearColor Color, bool bBold = false)
    {
        UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        Label->SetText(FText::FromString(Text));
        Label->SetColorAndOpacity(FSlateColor(Color));
        Label->SetFont(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", FontSize));
        return Label;
    }

    inline UButton* MakeButton(UWidgetTree* Tree, const FString& Text, bool bPrimary = false, bool bDanger = false)
    {
        UButton* Btn = Tree->ConstructWidget<UButton>(UButton::StaticClass());
        Btn->SetStyle(MakeButtonStyle(bPrimary, bDanger));
        Btn->SetCursor(EMouseCursor::Hand);
        UTextBlock* Label = MakeLabel(Tree, Text, 14, FLinearColor::White, true);
        // 文字块横向 Fill 撑满按钮后默认靠左，需显式居中
        Label->SetJustification(ETextJustify::Center);
        Btn->AddChild(Label);
        if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(Btn->GetContent()->Slot))
        {
            ContentSlot->SetPadding(FMargin(0.f));
            ContentSlot->SetHorizontalAlignment(HAlign_Fill);
            // 文字块垂直居中：Fill 会撑满高度导致文字贴顶
            ContentSlot->SetVerticalAlignment(VAlign_Center);
        }
        return Btn;
    }

    /** 分区标题行：强调色竖条 + 标题 */
    inline UButton* MakeCloseButton(UWidgetTree* Tree)
    {
        auto* Button = MakeButton(Tree, TEXT("×"));
        FButtonStyle Style;
        Style.SetNormal(FSlateRoundedBoxBrush(DangerBg, 16.f));
        Style.SetHovered(FSlateRoundedBoxBrush(DangerHoverBg, 16.f));
        Style.SetPressed(FSlateRoundedBoxBrush(DangerPressBg, 16.f));
        Style.SetNormalPadding(FMargin(0));
        Style.SetPressedPadding(FMargin(0, 1, 0, 0));
        Button->SetStyle(Style);
        Button->SetToolTipText(FText::FromString(TEXT("关闭")));
        CastChecked<UTextBlock>(Button->GetContent())->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 18));
        return Button;
    }

    inline UButton* AddClosableHeader(UWidgetTree* Tree, UVerticalBox* Parent, UWidget* Title, FMargin Padding)
    {
        auto* Row = Tree->ConstructWidget<UHorizontalBox>();
        Parent->AddChildToVerticalBox(Row)->SetPadding(Padding);
        auto* TitleSlot = Row->AddChildToHorizontalBox(Title);
        TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        TitleSlot->SetVerticalAlignment(VAlign_Center);
        TitleSlot->SetPadding(FMargin(0, 0, 8, 0));
        auto* Button = MakeCloseButton(Tree);
        auto* Size = Tree->ConstructWidget<USizeBox>();
        Size->SetWidthOverride(32);
        Size->SetHeightOverride(32);
        Size->SetContent(Button);
        Row->AddChildToHorizontalBox(Size)->SetVerticalAlignment(VAlign_Center);
        return Button;
    }

    inline void AddSectionHeader(UWidgetTree* Tree, UVerticalBox* Parent, const FString& Title)
    {
        UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>();

        USizeBox* BarBox = Tree->ConstructWidget<USizeBox>();
        BarBox->SetWidthOverride(4.f);
        BarBox->SetHeightOverride(18.f);
        UBorder* Bar = Tree->ConstructWidget<UBorder>();
        Bar->SetBrush(FSlateRoundedBoxBrush(Accent, 2.f));
        BarBox->SetContent(Bar);
        UHorizontalBoxSlot* BarSlot = Row->AddChildToHorizontalBox(BarBox);
        BarSlot->SetVerticalAlignment(VAlign_Center);
        BarSlot->SetPadding(FMargin(4, 0, 8, 0));

        UTextBlock* Label = MakeLabel(Tree, Title, 17, FLinearColor::White, true);
        UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(Label);
        LabelSlot->SetVerticalAlignment(VAlign_Center);

        Parent->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 10, 0, 6));
    }

    /** 下拉框样式：按钮态与面板按钮一致，菜单背景用面板底色圆角刷 */
    inline FComboBoxStyle MakeComboStyle()
    {
        FComboBoxStyle Style = FCoreStyle::Get().GetWidgetStyle<FComboBoxStyle>("ComboBox");
        Style.ComboButtonStyle.ButtonStyle = MakeButtonStyle(false);
        Style.ComboButtonStyle.MenuBorderBrush = MakeRoundBrush(PanelBg, 6.f, FLinearColor::White, 1.f);
        // 高度对齐参数行输入框：去掉按钮默认内边距，内容边距取输入框同级 (6,3)
        Style.ComboButtonStyle.ButtonStyle.NormalPadding = FMargin(0, 0);
        Style.ComboButtonStyle.ButtonStyle.PressedPadding = FMargin(0, 0);
        Style.ComboButtonStyle.ContentPadding = FMargin(6.f, 3.f);
        return Style;
    }

    /** 参数行输入框的字体（UComboBoxString 的字号不走样式，需单独设置 Font 属性），与输入框加粗字号一致 */
    inline FSlateFontInfo MakeRowFont()
    {
        return FCoreStyle::GetDefaultFontStyle("Bold", 14);
    }

    /** UComboBoxString::Font 是 protected UPROPERTY，反射写入；须在加入视口（Slate 构建）前调用 */
    inline void SetComboFont(UComboBoxString* Combo, const FSlateFontInfo& Font)
    {
        if (FStructProperty* Prop = Combo ? CastField<FStructProperty>(
            UComboBoxString::StaticClass()->FindPropertyByName("Font")) : nullptr)
        {
            *Prop->ContainerPtrToValuePtr<FSlateFontInfo>(Combo) = Font;
        }
    }
}
