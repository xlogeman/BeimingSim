#include "Camera/PiP/UI/CameraPiPListWidget.h"
#include "Camera/PiP/UI/CameraPiPEntryWidget.h"
#include "Camera/PiP/PiPCameraTypes.h"

#include "UI/Common/SimPanelStyle.h"
#include "UI/Management/SimPanelManager.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Styling/CoreStyle.h"

using namespace SimPanelStyle;

namespace
{
    constexpr float PanelWidth = 300.f;
    constexpr float PanelHeight = 520.f;
}

void UCameraPiPListWidget::BuildList(const TArray<FPiPCameraEntry>& Entries)
{
    if (!ListScroll)
    {
        return;
    }

    ListScroll->ClearChildren();

    // 固定类别顺序：无人机 -> 人物 -> 其他（只有非空类别才出分区标题）
    const TArray<FString> CategoryOrder = { TEXT("无人机"), TEXT("人物"), TEXT("其他") };
    for (const FString& Category : CategoryOrder)
    {
        TArray<int32> Indices;
        for (int32 i = 0; i < Entries.Num(); ++i)
        {
            if (Entries[i].Category == Category)
            {
                Indices.Add(i);
            }
        }
        if (!Indices.IsEmpty())
        {
            AddCategorySection(Category, Indices, Entries);
        }
    }
}

void UCameraPiPListWidget::AddCategorySection(const FString& Title,
    const TArray<int32>& Indices, const TArray<FPiPCameraEntry>& Entries)
{
    if (!ListScroll)
    {
        return;
    }

    // 分区标题：强调色小字
    UTextBlock* TitleLabel = MakeLabel(WidgetTree, Title, 15, Accent, true);
    ListScroll->AddChild(TitleLabel);
    if (UScrollBoxSlot* TitleSlot = Cast<UScrollBoxSlot>(TitleLabel->Slot))
    {
        TitleSlot->SetPadding(FMargin(4, 10, 0, 4));
    }

    for (int32 Index : Indices)
    {
        UCameraPiPEntryWidget* EntryRow = WidgetTree->ConstructWidget<UCameraPiPEntryWidget>(
            UCameraPiPEntryWidget::StaticClass());
        EntryRow->SetupEntry(Index, Entries[Index].DisplayName);
        EntryRow->OnEntryClicked.AddDynamic(this, &UCameraPiPListWidget::HandleEntryClicked);
        ListScroll->AddChild(EntryRow);
        if (UScrollBoxSlot* RowSlot = Cast<UScrollBoxSlot>(EntryRow->Slot))
        {
            RowSlot->SetPadding(FMargin(2, 2, 2, 2));
        }
    }
}

void UCameraPiPListWidget::HandleEntryClicked(int32 Index)
{
    OnCameraPicked.Broadcast(Index);
}

void UCameraPiPListWidget::ToggleMenu()
{
    bOpen = !bOpen;
    SetVisibility(bOpen ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::HitTestInvisible);
    // 与 Tab 菜单同节奏：展开贴右缘留 16px 边距，收起滑出屏幕右侧（纯位移，不切可见性）
    TargetX = bOpen ? -16.f : PanelWidth + 60.f;
    USimPanelManager::NotifyPanelChanged(*this, ESimPanel::Cameras, bOpen);
}

// WidgetTree 必须在 AddToViewport（Slate 定型）之前构建，且构造函数阶段
// WidgetTree 尚不可用——与 ControlTargetSwitchWidget::BuildMenu 同一模式
void UCameraPiPListWidget::BuildPanel()
{
    if (RootCanvas)
    {
        return;
    }

    RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
    WidgetTree->RootWidget = RootCanvas;

    // 右侧面板：锚定右上
    UBorder* PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
    // 与 Tab 菜单同一视觉语言：深色底 + 强调色细描边
    PanelBorder->SetBrush(MakeRoundBrush(PanelBg, PanelRadius, Accent, 1.f));
    PanelBorder->SetPadding(FMargin(14.f));

    UVerticalBox* Layout = WidgetTree->ConstructWidget<UVerticalBox>();

    UTextBlock* TitleLabel = MakeLabel(WidgetTree, TEXT("镜头监视"), 18, FLinearColor::White, true);
    AddClosableHeader(WidgetTree, Layout, TitleLabel, FMargin(2, 0, 0, 8))
        ->OnClicked.AddDynamic(this, &ThisClass::HandleCloseClicked);

    ListScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
    UVerticalBoxSlot* ScrollSlot = Layout->AddChildToVerticalBox(ListScroll);
    ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

    PanelBorder->SetContent(Layout);

    PanelSlot = RootCanvas->AddChildToCanvas(PanelBorder);
    // 与 Tab 操控菜单同位置：锚定右上角、以面板右上点为轴，滑出方向为屏幕右侧
    PanelSlot->SetAnchors(FAnchors(1.f, 0.1f));
    PanelSlot->SetAlignment(FVector2D(1.f, 0.f));
    PanelSlot->SetPosition(FVector2D(CurrentX, 80.f));
    PanelSlot->SetSize(FVector2D(PanelWidth, PanelHeight));
    PanelSlot->SetZOrder(90);

    // 初始收起：面板常驻可见（同 Tab 菜单机制），靠滑出屏幕右侧隐藏；
    // 不能用 Collapsed——收起即隐藏会丢失滑出动画
    CurrentX = PanelWidth + 60.f;
    TargetX = CurrentX;
    PanelSlot->SetPosition(FVector2D(CurrentX, 80.f));
}

void UCameraPiPListWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    if (PanelSlot && !FMath::IsNearlyEqual(CurrentX, TargetX, 0.5f))
    {
        CurrentX = FMath::FInterpTo(CurrentX, TargetX, InDeltaTime, 10.f);
        PanelSlot->SetPosition(FVector2D(CurrentX, 80.f));
    }
}

void UCameraPiPListWidget::HandleCloseClicked()
{
    if (!bOpen)
    {
        return;
    }
    ToggleMenu();
}
