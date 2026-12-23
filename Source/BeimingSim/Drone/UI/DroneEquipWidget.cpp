#include "Drone/UI/DroneEquipWidget.h"

#include "UI/Common/SimPanelStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

using namespace SimPanelStyle;

namespace
{
    // 挂架卡片配色：装备区同款蓝底
    const FLinearColor SlotCardBg(0.07f, 0.09f, 0.15f, 0.55f);
    const FLinearColor SlotSectionOutline(0.30f, 0.36f, 0.48f, 0.45f);
    constexpr float CardRadius = 10.f;
    constexpr int32 kSlotCount = 2; // 左/右挂架（与 PayloadSlots.h 槽位顺序一致）
}

// ---- 动作按钮转发控件 ----

void UDroneEquipActionWidget::SetupAction(int32 InParamA, int32 InParamB, const FString& Label,
    const FString& Tip, bool bPrimary, bool bDanger)
{
    ParamA = InParamA;
    ParamB = InParamB;

    UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ActionBtn"));
    WidgetTree->RootWidget = Btn;
    Btn->SetStyle(MakeButtonStyle(bPrimary, bDanger));
    Btn->SetCursor(EMouseCursor::Hand);
    Btn->SetToolTipText(FText::FromString(Tip));

    UTextBlock* BtnLabel = MakeLabel(WidgetTree, Label, 14, FLinearColor::White, true);
    BtnLabel->SetJustification(ETextJustify::Center);
    Btn->AddChild(BtnLabel);
    if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(Btn->GetContent()->Slot))
    {
        ContentSlot->SetPadding(FMargin(0.f));
        ContentSlot->SetHorizontalAlignment(HAlign_Fill);
        ContentSlot->SetVerticalAlignment(VAlign_Center);
    }
    Btn->OnClicked.AddDynamic(this, &UDroneEquipActionWidget::HandleClicked);
}

void UDroneEquipActionWidget::HandleClicked()
{
    OnAction.Broadcast(ParamA, ParamB);
}

// ---- 挂载面板 ----

void UDroneEquipWidget::BuildPanel()
{
    RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
    WidgetTree->RootWidget = RootCanvas;

    // 半透明遮罩：点击任意处关闭（样式对齐角色背包面板）
    UBorder* DimBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Dim"));
    DimBorder->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, 0.45f), 0.f));
    UButton* DimBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("DimBtn"));
    FButtonStyle DimStyle = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
    DimStyle.Normal = FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, 0.f), 0.f);
    DimStyle.Hovered = FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, 0.f), 0.f);
    DimStyle.Pressed = FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, 0.f), 0.f);
    DimBtn->SetStyle(DimStyle);
    DimBtn->SetToolTipText(FText::FromString(TEXT("点击空白处关闭")));
    DimBtn->OnClicked.AddDynamic(this, &UDroneEquipWidget::HandleDimClicked);
    DimBorder->SetContent(DimBtn);
    UCanvasPanelSlot* DimSlot = RootCanvas->AddChildToCanvas(DimBorder);
    DimSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
    DimSlot->SetZOrder(0);

    // 居中主面板
    PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
    PanelBorder->SetBrush(FSlateRoundedBoxBrush(PanelBg, PanelRadius, Accent, 1.f));
    PanelBorder->SetPadding(FMargin(20.f, 16.f));

    UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Box"));
    PanelBorder->SetContent(Box);

    // 标题行：标题 + 关闭按钮
    UHorizontalBox* TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TitleRow"));
    TitleLabel = MakeLabel(WidgetTree, TEXT("外设挂载"), 20, FLinearColor::White, true);
    UHorizontalBoxSlot* TitleSlot = TitleRow->AddChildToHorizontalBox(TitleLabel);
    TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    TitleSlot->SetVerticalAlignment(VAlign_Center);
    UButton* CloseBtn = MakeButton(WidgetTree, TEXT("关闭"), /*bPrimary*/ false);
    CloseBtn->OnClicked.AddDynamic(this, &UDroneEquipWidget::HandleCloseClicked);
    TitleRow->AddChildToHorizontalBox(CloseBtn)->SetVerticalAlignment(VAlign_Center);
    Box->AddChildToVerticalBox(TitleRow)->SetPadding(FMargin(0, 0, 0, 10));

    // 强调色下划线
    {
        UBorder* AccentBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("AccentBar"));
        AccentBar->SetBrush(FSlateRoundedBoxBrush(Accent, 2.f));
        USpacer* BarFill = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("BarFill"));
        BarFill->SetSize(FVector2D(96.f, 3.f));
        AccentBar->SetContent(BarFill);
        Box->AddChildToVerticalBox(AccentBar)->SetPadding(FMargin(0, 0, 0, 14));
    }

    // 左右挂架卡片行
    {
        UHorizontalBox* SlotRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SlotRow"));
        for (int32 i = 0; i < kSlotCount; ++i)
        {
            UBorder* Card = MakeSlotCard(i == 0 ? TEXT("左挂架") : TEXT("右挂架"), i);
            UHorizontalBoxSlot* CardSlot = SlotRow->AddChildToHorizontalBox(Card);
            CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            CardSlot->SetPadding(i == 0 ? FMargin(0, 0, 10, 0) : FMargin(10, 0, 0, 0));
            CardSlot->SetVerticalAlignment(VAlign_Fill);
        }
        Box->AddChildToVerticalBox(SlotRow)->SetPadding(FMargin(0, 0, 0, 14));
    }

    // 可装外设清单
    Box->AddChildToVerticalBox(MakeLabel(WidgetTree, TEXT("可装外设"), 15, ParamLabelColor, true))
        ->SetPadding(FMargin(0, 0, 0, 8));
    CatalogBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("CatalogBox"));
    Box->AddChildToVerticalBox(CatalogBox);

    UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(PanelBorder);
    // 锚屏幕中心、以面板中心点定位（AutoSize 面板天然居中）
    PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f));
    PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
    PanelSlot->SetAutoSize(true);
    PanelSlot->SetZOrder(10);
}

UBorder* UDroneEquipWidget::MakeSlotCard(const FString& Title, int32 SlotIndex)
{
    const FString CardName = FString::Printf(TEXT("SlotCard%d"), SlotIndex);
    UBorder* Card = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), *CardName);
    Card->SetBrush(FSlateRoundedBoxBrush(SlotCardBg, CardRadius, SlotSectionOutline, 1.f));
    Card->SetPadding(FMargin(12.f, 10.f));

    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    Card->SetContent(Col);

    Col->AddChildToVerticalBox(MakeLabel(WidgetTree, Title, 15, FLinearColor::White, true))
        ->SetPadding(FMargin(0, 0, 0, 6));

    UTextBlock* StatusLabel = MakeLabel(WidgetTree, TEXT("读取中…"), 13, ParamLabelColor, true);
    Col->AddChildToVerticalBox(StatusLabel)->SetPadding(FMargin(0, 0, 0, 10));
    SlotStatusLabels.SetNum(SlotIndex + 1);
    SlotStatusLabels[SlotIndex] = StatusLabel;

    UHorizontalBox* BtnRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    {
        // "卸下"：外设从场景中消失，槽位清空（红色危险操作；ParamB 传 -1 占位）
        auto DropAction = CreateWidget<UDroneEquipActionWidget>(this, UDroneEquipActionWidget::StaticClass());
        DropAction->SetupAction(SlotIndex, INDEX_NONE, TEXT("卸下"),
            TEXT("卸下外设（外设从场景中消失，不生成落体；抛投仅由外部协议触发）"), /*bPrimary*/ false, /*bDanger*/ true);
        DropAction->OnAction.AddDynamic(this, &UDroneEquipWidget::HandleDropAction);
        UHorizontalBoxSlot* DropSlot = BtnRow->AddChildToHorizontalBox(DropAction);
        DropSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        DropSlot->SetPadding(FMargin(0, 0, 8, 0));
        SlotDropActions.SetNum(SlotIndex + 1);
        SlotDropActions[SlotIndex] = DropAction;
    }
    {
        // "恢复默认"：装入缓存过的默认外设（重新生成语义，不回收卸下的实体）
        auto RestoreAction = CreateWidget<UDroneEquipActionWidget>(this, UDroneEquipActionWidget::StaticClass());
        RestoreAction->SetupAction(SlotIndex, INDEX_NONE, TEXT("恢复默认"),
            TEXT("装入蓝图默认外设（全新生成一件）"), /*bPrimary*/ false);
        RestoreAction->OnAction.AddDynamic(this, &UDroneEquipWidget::HandleRestoreAction);
        UHorizontalBoxSlot* RestoreSlot = BtnRow->AddChildToHorizontalBox(RestoreAction);
        RestoreSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        SlotRestoreActions.SetNum(SlotIndex + 1);
        SlotRestoreActions[SlotIndex] = RestoreAction;
    }
    Col->AddChildToVerticalBox(BtnRow);

    return Card;
}

void UDroneEquipWidget::OpenPanel(const FString& InModelName)
{
    if (!PanelBorder && !RootCanvas)
    {
        BuildPanel();
    }
    ModelName = InModelName;
    if (TitleLabel)
    {
        TitleLabel->SetText(FText::FromString(TEXT("外设挂载 - ") + InModelName));
    }
    if (!IsInViewport())
    {
        AddToViewport(200);
    }
    SetVisibility(ESlateVisibility::Visible);
    bOpen = true;
}

void UDroneEquipWidget::RefreshStatus(const TArray<FString>& InStatusTexts, const TArray<bool>& InMountedFlags,
    const TArray<bool>& InRestoreFlags)
{
    for (int32 i = 0; i < kSlotCount; ++i)
    {
        const FString Text = InStatusTexts.IsValidIndex(i) ? InStatusTexts[i] : TEXT("槽位不存在");
        const bool bMounted = InMountedFlags.IsValidIndex(i) && InMountedFlags[i];
        // "恢复默认"可用性由服务侧给出（有当前网格体或卸下前登记过默认缓存）；
        // 从未挂载过的槽位恢复无意义
        const bool bCanRestore = InRestoreFlags.IsValidIndex(i) && InRestoreFlags[i];

        if (SlotStatusLabels.IsValidIndex(i) && SlotStatusLabels[i])
        {
            SlotStatusLabels[i]->SetText(FText::FromString(Text));
        }
        if (SlotDropActions.IsValidIndex(i) && SlotDropActions[i])
        {
            // 转发控件的根节点就是 UButton；已挂载才可"卸下"
            if (UButton* RootBtn = Cast<UButton>(SlotDropActions[i]->GetRootWidget()))
            {
                RootBtn->SetIsEnabled(bMounted);
            }
        }
        if (SlotRestoreActions.IsValidIndex(i) && SlotRestoreActions[i])
        {
            if (UButton* RootBtn = Cast<UButton>(SlotRestoreActions[i]->GetRootWidget()))
            {
                RootBtn->SetIsEnabled(bCanRestore);
            }
        }
    }
}

void UDroneEquipWidget::RefreshCatalog(const TArray<FString>& InItemNames, const TArray<FString>& InItemMassTexts)
{
    if (!CatalogBox)
    {
        return;
    }
    CatalogBox->ClearChildren();
    for (int32 i = 0; i < InItemNames.Num(); ++i)
    {
        UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
        UTextBlock* NameLabel = MakeLabel(WidgetTree, InItemNames[i], 14, FLinearColor::White, true);
        UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(NameLabel);
        NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        NameSlot->SetVerticalAlignment(VAlign_Center);

        UTextBlock* MassLabel = MakeLabel(WidgetTree,
            InItemMassTexts.IsValidIndex(i) ? InItemMassTexts[i] : TEXT(""), 13, ParamLabelColor, true);
        UHorizontalBoxSlot* MassSlot = Row->AddChildToHorizontalBox(MassLabel);
        MassSlot->SetPadding(FMargin(0, 0, 12, 0));
        MassSlot->SetVerticalAlignment(VAlign_Center);

        auto LeftAction = CreateWidget<UDroneEquipActionWidget>(this, UDroneEquipActionWidget::StaticClass());
        LeftAction->SetupAction(i, 0, TEXT("装入左"), TEXT("装入左挂架（重新生成一件）"), /*bPrimary*/ false);
        LeftAction->OnAction.AddDynamic(this, &UDroneEquipWidget::HandleMountAction);
        UHorizontalBoxSlot* LeftSlot = Row->AddChildToHorizontalBox(LeftAction);
        LeftSlot->SetPadding(FMargin(0, 0, 6, 0));
        LeftSlot->SetVerticalAlignment(VAlign_Center);

        auto RightAction = CreateWidget<UDroneEquipActionWidget>(this, UDroneEquipActionWidget::StaticClass());
        RightAction->SetupAction(i, 1, TEXT("装入右"), TEXT("装入右挂架（重新生成一件）"), /*bPrimary*/ false);
        RightAction->OnAction.AddDynamic(this, &UDroneEquipWidget::HandleMountAction);
        UHorizontalBoxSlot* RightSlot = Row->AddChildToHorizontalBox(RightAction);
        RightSlot->SetVerticalAlignment(VAlign_Center);

        CatalogBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 3));
    }
}

void UDroneEquipWidget::ClosePanel()
{
    bOpen = false;
    if (IsInViewport())
    {
        RemoveFromViewport();
    }
}

void UDroneEquipWidget::HandleCloseClicked()
{
    OnCloseRequested.Broadcast();
    ClosePanel();
}

void UDroneEquipWidget::HandleDimClicked()
{
    HandleCloseClicked();
}

void UDroneEquipWidget::HandleDropAction(int32 ParamA, int32 ParamB)
{
    OnDropRequested.Broadcast(ParamA);
}

void UDroneEquipWidget::HandleRestoreAction(int32 ParamA, int32 ParamB)
{
    OnRestoreRequested.Broadcast(ParamA);
}

void UDroneEquipWidget::HandleMountAction(int32 ParamA, int32 ParamB)
{
    OnMountRequested.Broadcast(ParamA, ParamB);
}
