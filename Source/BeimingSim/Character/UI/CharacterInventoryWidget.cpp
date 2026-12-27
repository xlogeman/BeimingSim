#include "Character/UI/CharacterInventoryWidget.h"

#include "Character/UI/InventorySlotWidget.h"

#include "UI/Common/SimPanelStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/GridSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

using namespace SimPanelStyle;

namespace
{
    const FLinearColor PreviewBg(0.02f, 0.03f, 0.06f, 1.f);
    const FLinearColor SlotOutline(0.28f, 0.34f, 0.46f, 0.55f);
    // 两个分区子面板的底色/描边：装备区偏蓝、背包区偏暖，加间隔后分区清晰
    const FLinearColor EquipSectionBg(0.07f, 0.09f, 0.15f, 0.55f);
    const FLinearColor BagSectionBg(0.10f, 0.08f, 0.07f, 0.55f);
    const FLinearColor SectionOutline(0.30f, 0.36f, 0.48f, 0.45f);
    constexpr float SectionRadius = 10.f;

    // 左列装备部位（自上而下），右列对应安排，中间夹角色预览
    const TArray<ECharacterEquipSlot> LeftColumnSlots = {
        ECharacterEquipSlot::Head,
        ECharacterEquipSlot::Body,
        ECharacterEquipSlot::Hands,
        ECharacterEquipSlot::Weapon
    };
    const TArray<ECharacterEquipSlot> RightColumnSlots = {
        ECharacterEquipSlot::Legs,
        ECharacterEquipSlot::Feet,
        ECharacterEquipSlot::Accessory1,
        ECharacterEquipSlot::Accessory2
    };

    FString GetSlotDisplayName(ECharacterEquipSlot SlotType)
    {
        const UEnum* EnumDef = StaticEnum<ECharacterEquipSlot>();
        return EnumDef ? EnumDef->GetDisplayNameTextByIndex(static_cast<int32>(SlotType)).ToString()
                       : FString();
    }
}

void UCharacterInventoryWidget::BuildPanel()
{
    RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
    WidgetTree->RootWidget = RootCanvas;

    // 半透明遮罩：点击任意处关闭
    DimBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Dim"));
    DimBorder->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, 0.45f), 0.f));
    UButton* DimBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("DimBtn"));
    FButtonStyle DimStyle = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
    DimStyle.Normal = FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, 0.f), 0.f);
    DimStyle.Hovered = FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, 0.f), 0.f);
    DimStyle.Pressed = FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, 0.f), 0.f);
    DimBtn->SetStyle(DimStyle);
    DimBtn->SetToolTipText(FText::FromString(TEXT("点击空白处关闭")));
    DimBtn->OnClicked.AddDynamic(this, &UCharacterInventoryWidget::HandleCloseClicked);
    DimBorder->SetContent(DimBtn);

    UCanvasPanelSlot* DimSlot = RootCanvas->AddChildToCanvas(DimBorder);
    DimSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
    DimSlot->SetOffsets(FMargin(0.f));
    DimSlot->SetZOrder(0);

    // 居中主面板
    PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
    PanelBorder->SetBrush(FSlateRoundedBoxBrush(PanelBg, PanelRadius, Accent, 1.f));
    PanelBorder->SetPadding(FMargin(20.f, 16.f));

    UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Box"));
    PanelBorder->SetContent(Box);

    // 标题行：标题 + 关闭按钮
    {
        UHorizontalBox* TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TitleRow"));

        TitleLabel = MakeLabel(WidgetTree, TEXT("角色装备"), 20, FLinearColor::White, true);
        UHorizontalBoxSlot* TitleSlot = TitleRow->AddChildToHorizontalBox(TitleLabel);
        TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        TitleSlot->SetVerticalAlignment(VAlign_Center);

        UButton* CloseBtn = MakeButton(WidgetTree, TEXT("关闭"), /*bPrimary*/ false);
        CloseBtn->OnClicked.AddDynamic(this, &UCharacterInventoryWidget::HandleCloseClicked);
        TitleRow->AddChildToHorizontalBox(CloseBtn)->SetVerticalAlignment(VAlign_Center);

        Box->AddChildToVerticalBox(TitleRow)->SetPadding(FMargin(0, 0, 0, 10));
    }

    // 强调色下划线
    {
        UBorder* AccentBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("AccentBar"));
        AccentBar->SetBrush(FSlateRoundedBoxBrush(Accent, 2.f));
        USpacer* BarFill = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("BarFill"));
        BarFill->SetSize(FVector2D(96.f, 3.f));
        AccentBar->SetContent(BarFill);
        Box->AddChildToVerticalBox(AccentBar)->SetPadding(FMargin(0, 0, 0, 14));
    }

    // 主体行：[装备区子面板：左装备列+预览+右装备列] [背包区子面板]
    // 两个子面板各自带底色与描边，中间留大间隔，分区一目了然
    UHorizontalBox* MainRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MainRow"));

    // 通用小函数式构建一列装备格
    auto MakeEquipColumn = [this](const TArray<ECharacterEquipSlot>& Slots) -> UVerticalBox*
    {
        UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
        for (ECharacterEquipSlot SlotType : Slots)
        {
            UInventorySlotWidget* SlotCell = CreateWidget<UInventorySlotWidget>(this, UInventorySlotWidget::StaticClass());
            SlotCell->SetupSlot(UInventorySlotWidget::ESlotKind::Equip, static_cast<int32>(SlotType),
                GetSlotDisplayName(SlotType));
            SlotCell->OnSlotClicked.AddDynamic(this, &UCharacterInventoryWidget::HandleSlotClicked);
            UVerticalBoxSlot* ColSlot = Col->AddChildToVerticalBox(SlotCell);
            ColSlot->SetPadding(FMargin(0, 5));
            ColSlot->SetHorizontalAlignment(HAlign_Center);
            const int32 EnumIndex = static_cast<int32>(SlotType);
            if (!EquipSlots.IsValidIndex(EnumIndex))
            {
                EquipSlots.SetNum(EnumIndex + 1);
            }
            EquipSlots[EnumIndex] = SlotCell;
        }
        return Col;
    };

    // 装备区子面板：左右两列装备格夹角色预览
    {
        UBorder* EquipSection = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("EquipSection"));
        EquipSection->SetBrush(FSlateRoundedBoxBrush(EquipSectionBg, SectionRadius, SectionOutline, 1.f));
        EquipSection->SetPadding(FMargin(14.f, 10.f, 14.f, 14.f));

        UVerticalBox* SectionBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("EquipSectionBox"));
        EquipSection->SetContent(SectionBox);

        SectionBox->AddChildToVerticalBox(MakeLabel(WidgetTree, TEXT("装备"), 15, ParamLabelColor, true))
            ->SetPadding(FMargin(0, 0, 0, 8));

        UHorizontalBox* EquipRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("EquipRow"));
        EquipRow->AddChildToHorizontalBox(MakeEquipColumn(LeftColumnSlots))->SetVerticalAlignment(VAlign_Center);

        // 角色预览：固定尺寸，深底 + 名字小字
        UVerticalBox* PreviewCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PreviewCol"));

        UBorder* PreviewFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PreviewFrame"));
        PreviewFrame->SetBrush(FSlateRoundedBoxBrush(PreviewBg, 8.f, SlotOutline, 1.f));
        PreviewFrame->SetPadding(FMargin(6.f));
        PreviewFrame->SetHorizontalAlignment(HAlign_Center);
        PreviewFrame->SetVerticalAlignment(VAlign_Center);

        PreviewImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("PreviewImage"));
        FSlateBrush ImgBrush;
        ImgBrush.DrawAs = ESlateBrushDrawType::Image;
        ImgBrush.ImageSize = FVector2D(220.f, 280.f);
        PreviewImage->SetBrush(ImgBrush);
        PreviewFrame->SetContent(PreviewImage);

        PreviewBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PreviewBox"));
        // 默认按 220x280 预览区（OpenPanel 会按纹理宽高比重设）
        PreviewBox->SetWidthOverride(232.f);
        PreviewBox->SetHeightOverride(292.f);
        PreviewBox->SetContent(PreviewFrame);
        UVerticalBoxSlot* FrameSlot = PreviewCol->AddChildToVerticalBox(PreviewBox);
        FrameSlot->SetHorizontalAlignment(HAlign_Center);
        FrameSlot->SetPadding(FMargin(14, 0));

        PreviewNameLabel = MakeLabel(WidgetTree, TEXT(""), 14, ParamLabelColor, true);
        PreviewNameLabel->SetJustification(ETextJustify::Center);
        UVerticalBoxSlot* NameSlot = PreviewCol->AddChildToVerticalBox(PreviewNameLabel);
        NameSlot->SetPadding(FMargin(4, 8, 0, 0));
        NameSlot->SetHorizontalAlignment(HAlign_Fill);

        EquipRow->AddChildToHorizontalBox(PreviewCol)->SetVerticalAlignment(VAlign_Center);
        EquipRow->AddChildToHorizontalBox(MakeEquipColumn(RightColumnSlots))->SetVerticalAlignment(VAlign_Center);

        SectionBox->AddChildToVerticalBox(EquipRow);
        MainRow->AddChildToHorizontalBox(EquipSection)->SetVerticalAlignment(VAlign_Fill);
    }

    // 背包区子面板：标题 + 格子阵列
    {
        UBorder* BagSection = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BagSection"));
        BagSection->SetBrush(FSlateRoundedBoxBrush(BagSectionBg, SectionRadius, SectionOutline, 1.f));
        BagSection->SetPadding(FMargin(14.f, 10.f, 14.f, 14.f));

        UVerticalBox* BagCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("BagCol"));
        BagSection->SetContent(BagCol);

        BagCol->AddChildToVerticalBox(MakeLabel(WidgetTree, TEXT("背包"), 15, ParamLabelColor, true))
            ->SetPadding(FMargin(0, 0, 0, 6));

        BagGrid = WidgetTree->ConstructWidget<UUniformGridPanel>(UUniformGridPanel::StaticClass(), TEXT("BagGrid"));
        BagGrid->SetSlotPadding(FMargin(5.f));
        BagSlots.Reset();
        for (int32 i = 0; i < BagSlotCount; ++i)
        {
            UInventorySlotWidget* SlotCell = CreateWidget<UInventorySlotWidget>(this, UInventorySlotWidget::StaticClass());
            SlotCell->SetupSlot(UInventorySlotWidget::ESlotKind::Bag, i, FString::Printf(TEXT("背包格 %d"), i + 1));
            SlotCell->OnSlotClicked.AddDynamic(this, &UCharacterInventoryWidget::HandleSlotClicked);
            UUniformGridSlot* GridSlot = BagGrid->AddChildToUniformGrid(SlotCell, i / BagColumns, i % BagColumns);
            GridSlot->SetHorizontalAlignment(HAlign_Fill);
            GridSlot->SetVerticalAlignment(VAlign_Fill);
            BagSlots.Add(SlotCell);
        }
        BagCol->AddChildToVerticalBox(BagGrid);

        // 大间隔（外边距）+ 各自带底色描边，两个分区边界清晰
        UHorizontalBoxSlot* BagSlot = MainRow->AddChildToHorizontalBox(BagSection);
        BagSlot->SetPadding(FMargin(18, 0, 0, 0));
        BagSlot->SetVerticalAlignment(VAlign_Fill);
    }

    Box->AddChildToVerticalBox(MainRow);

    UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(PanelBorder);
    // 锚屏幕中心、以面板中心点定位（AutoSize 面板天然居中）
    PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f));
    PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
    PanelSlot->SetAutoSize(true);
    PanelSlot->SetZOrder(10);
}

void UCharacterInventoryWidget::OpenPanel(const FString& InCharacterName, UTexture* Preview)
{
    if (!PanelBorder && !RootCanvas)
    {
        BuildPanel();
    }
    CharacterName = InCharacterName;
    if (TitleLabel)
    {
        TitleLabel->SetText(FText::FromString(TEXT("角色装备 - ") + InCharacterName));
    }
    if (PreviewNameLabel)
    {
        PreviewNameLabel->SetText(FText::FromString(InCharacterName));
    }
    if (PreviewImage)
    {
        // UImage(DrawAs=Image) 会把纹理非等比拉伸到分配区域，因此这里按纹理
        // 真实宽高比等比适配 220x280 的预览区，SizeBox 高度随图片实际高度收缩
        constexpr float PreviewAreaW = 220.f;
        constexpr float PreviewAreaH = 280.f;
        constexpr float FramePadding = 6.f;

        float ImgW = PreviewAreaW;
        float ImgH = PreviewAreaH;
        if (Preview)
        {
            const float TexW = static_cast<float>(Preview->GetSurfaceWidth());
            const float TexH = static_cast<float>(Preview->GetSurfaceHeight());
            if (TexW > 0.f && TexH > 0.f)
            {
                const float Scale = FMath::Min(PreviewAreaW / TexW, PreviewAreaH / TexH);
                ImgW = TexW * Scale;
                ImgH = TexH * Scale;
            }
        }

        FSlateBrush ImgBrush;
        ImgBrush.DrawAs = ESlateBrushDrawType::Image;
        ImgBrush.ImageSize = FVector2D(ImgW, ImgH);
        if (Preview)
        {
            ImgBrush.SetResourceObject(Preview);
        }
        else
        {
            // 无预览图时灰色占位
            ImgBrush.TintColor = FSlateColor(FLinearColor(0.16f, 0.19f, 0.26f, 1.f));
        }
        PreviewImage->SetBrush(ImgBrush);
        if (PreviewBox)
        {
            PreviewBox->SetWidthOverride(ImgW + FramePadding * 2.f);
            PreviewBox->SetHeightOverride(ImgH + FramePadding * 2.f);
        }
    }
    if (!IsInViewport())
    {
        AddToViewport(200);
    }
    SetVisibility(ESlateVisibility::Visible);
    bOpen = true;
}

void UCharacterInventoryWidget::ClosePanel()
{
    bOpen = false;
    if (IsInViewport())
    {
        RemoveFromViewport();
    }
}

bool UCharacterInventoryWidget::IsPanelOpen() const
{
    return bOpen;
}

void UCharacterInventoryWidget::SetEquipItem(ECharacterEquipSlot SlotType, const FInventoryItemInfo& Item)
{
    if (UInventorySlotWidget* Cell = FindEquipSlot(SlotType))
    {
        Cell->SetItem(Item.Icon.LoadSynchronous(), Item.Count, Item.Name);
    }
}

void UCharacterInventoryWidget::ClearEquipItem(ECharacterEquipSlot SlotType)
{
    if (UInventorySlotWidget* Cell = FindEquipSlot(SlotType))
    {
        Cell->ClearItem();
    }
}

void UCharacterInventoryWidget::SetBagItem(int32 BagIndex, const FInventoryItemInfo& Item)
{
    if (UInventorySlotWidget* Cell = FindBagSlot(BagIndex))
    {
        Cell->SetItem(Item.Icon.LoadSynchronous(), Item.Count, Item.Name);
    }
}

void UCharacterInventoryWidget::ClearBagItem(int32 BagIndex)
{
    if (UInventorySlotWidget* Cell = FindBagSlot(BagIndex))
    {
        Cell->ClearItem();
    }
}

UInventorySlotWidget* UCharacterInventoryWidget::FindEquipSlot(ECharacterEquipSlot SlotType) const
{
    const int32 EnumIndex = static_cast<int32>(SlotType);
    return EquipSlots.IsValidIndex(EnumIndex) ? EquipSlots[EnumIndex].Get() : nullptr;
}

UInventorySlotWidget* UCharacterInventoryWidget::FindBagSlot(int32 BagIndex) const
{
    return BagSlots.IsValidIndex(BagIndex) ? BagSlots[BagIndex].Get() : nullptr;
}

void UCharacterInventoryWidget::HandleSlotClicked(int32 SlotKind, int32 SlotKey)
{
    if (SlotKind == static_cast<int32>(UInventorySlotWidget::ESlotKind::Equip))
    {
        if (SlotKey >= 0 && SlotKey <= static_cast<int32>(ECharacterEquipSlot::Accessory2))
        {
            OnEquipSlotClicked.Broadcast(static_cast<ECharacterEquipSlot>(SlotKey));
        }
    }
    else
    {
        OnBagSlotClicked.Broadcast(SlotKey);
    }
}

void UCharacterInventoryWidget::HandleCloseClicked()
{
    OnCloseRequested.Broadcast();
    ClosePanel();
}
