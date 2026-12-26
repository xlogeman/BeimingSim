#include "Switch/UI/ControlTargetSwitchWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Switch/UI/ControlSwitchStyle.h"
#include "UI/Common/SimPanelStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "ControlTargetTooltipWidget.h"
#include "Engine/Texture.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Blueprint/WidgetTree.h"

using namespace SimPanelStyle;
using namespace ControlSwitchStyle;

namespace
{
    struct FTargetTab
    {
        EControlCategory Category;
        const TCHAR* Title;
        const TCHAR* BoxName;
        const TCHAR* Description;
        bool bSettings = false;
        bool bBackpack = false;
        bool bPayload = false;
    };

    // 声明顺序与 EControlCategory 一致。页签、列表和行尾操作使用同一份配置。
    constexpr FTargetTab TargetTabs[] = {
        { EControlCategory::Drone, TEXT("无人机"), TEXT("DroneListBox"),
          TEXT("暂无介绍（可在 ControlTargetSwitcher 的 ModelInfos 中配置）"), true, false, true },
        { EControlCategory::Character, TEXT("人物"), TEXT("CharListBox"),
          TEXT("点击切换到该角色操控（第三人称）。无人机原地待命，地面站控制不受影响。"), false, true },
        { EControlCategory::Vehicle, TEXT("车辆"), TEXT("VehicleListBox"),
          TEXT("点击切换到车辆操控（W 加速，S 倒车，A/D 转向，空格刹车）。无人机原地待命，地面站控制不受影响。") },
        { EControlCategory::Map, TEXT("地图"), TEXT("MapListBox"), TEXT("点击切换到该地图。") }
    };
}

UControlTargetEntryWidget* FControlTargetList::GetRow(int32 Index) const
{
    return Box && Index >= 0 && Index < Box->GetChildrenCount()
        ? Cast<UControlTargetEntryWidget>(Box->GetChildAt(Index)) : nullptr;
}

void FControlTargetList::Highlight(int32 Index)
{
    Selected = GetRow(Index) ? Index : INDEX_NONE;
    for (int32 i = 0; Box && i < Box->GetChildrenCount(); ++i)
    {
        GetRow(i)->SetSelected(i == Selected);
    }
}

void UControlTargetSwitchWidget::BuildMenu()
{
    Lists.SetNum(UE_ARRAY_COUNT(TargetTabs));

    RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
    WidgetTree->RootWidget = RootCanvas;

    // 圆角深色半透明面板，带一圈细强调色描边
    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
    Panel->SetBrush(FSlateRoundedBoxBrush(PanelBg, PanelRadius, Accent, 1.f));
    Panel->SetPadding(FMargin(16.f, 14.f));
    Panel->SetHorizontalAlignment(HAlign_Fill);

    PanelSlot = RootCanvas->AddChildToCanvas(Panel);
    // 锚定屏幕右上角，以面板右上点为轴定位（滑出方向为屏幕右侧）
    PanelSlot->SetAnchors(FAnchors(1.f, 0.1f));
    PanelSlot->SetAlignment(FVector2D(1.f, 0.f));
    PanelSlot->SetAutoSize(true);
    PanelSlot->SetPosition(FVector2D(CurrentX, 80.f));
    PanelSlot->SetZOrder(50);
    PanelBorder = Panel;

    UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Box"));
    Panel->SetContent(Box);

    // 标题
    Box->AddChildToVerticalBox(MakeLabel(TEXT("选择操控对象"), 20, FLinearColor::White))
        ->SetPadding(FMargin(4, 0, 0, 6));

    // 强调色下划线
    UBorder* AccentBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("AccentBar"));
    AccentBar->SetBrush(FSlateRoundedBoxBrush(Accent, 2.f));
    USpacer* BarFill = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("BarFill"));
    BarFill->SetSize(FVector2D(64.f, 3.f));
    AccentBar->SetContent(BarFill);
    Box->AddChildToVerticalBox(AccentBar)->SetPadding(FMargin(4, 0, 0, 12));

    // 类别页签行：无人机 / 人物 / 车辆 / 地图。页签装进固定宽度的横向滚动区，
    // 两侧箭头点击滚动查看，类别再多也不会把菜单面板撑宽
    {
        UHorizontalBox* HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TabHeaderRow"));

        UButton* LeftBtn = MakeTabArrowButton(TEXT("TabArrowLeft"), TEXT("‹"));
        LeftBtn->OnClicked.AddDynamic(this, &UControlTargetSwitchWidget::HandleTabScrollLeft);
        TabArrowLeftBtn = LeftBtn;
        HeaderRow->AddChildToHorizontalBox(LeftBtn)->SetPadding(FMargin(0, 0, 7, 0));

        TabScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("TabScrollBox"));
        TabScrollBox->SetOrientation(EOrientation::Orient_Horizontal);
        // 滚动条必须 Collapsed（Hidden 仍占布局空间，会把页签行撑高导致箭头不对齐）
        TabScrollBox->SetScrollBarVisibility(ESlateVisibility::Collapsed);
        USizeBox* TabViewport = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TabViewport"));
        TabViewport->SetWidthOverride(TabViewportWidth);
        TabViewport->SetContent(TabScrollBox);
        UHorizontalBoxSlot* ViewportSlot = HeaderRow->AddChildToHorizontalBox(TabViewport);
        ViewportSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        ViewportSlot->SetVerticalAlignment(VAlign_Fill);

        UButton* RightBtn = MakeTabArrowButton(TEXT("TabArrowRight"), TEXT("›"));
        RightBtn->OnClicked.AddDynamic(this, &UControlTargetSwitchWidget::HandleTabScrollRight);
        TabArrowRightBtn = RightBtn;
        HeaderRow->AddChildToHorizontalBox(RightBtn)->SetPadding(FMargin(7, 0, 0, 0));

        UHorizontalBox* CatRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CategoryRow"));
        CategoryRows.Reset();
        for (int32 i = 0; i < Lists.Num(); ++i)
        {
            UControlTargetCategoryWidget* Tab = CreateWidget<UControlTargetCategoryWidget>(
                this, UControlTargetCategoryWidget::StaticClass());
            Tab->SetupCategory(i, TargetTabs[i].Title);
            Tab->OnCategoryClicked.AddDynamic(this, &UControlTargetSwitchWidget::HandleCategoryClicked);
            CatRow->AddChildToHorizontalBox(Tab)->SetPadding(FMargin(0, 0, 8, 0));
            CategoryRows.Add(Tab);
        }
        // 页签行装进滚动区（内容宽超出固定可视宽度时由箭头滚动）
        UScrollBoxSlot* CatSlot = Cast<UScrollBoxSlot>(TabScrollBox->AddChild(CatRow));
        CatSlot->SetPadding(FMargin(0));
        CatSlot->SetHorizontalAlignment(HAlign_Fill);
        CatSlot->SetVerticalAlignment(VAlign_Fill);

        Box->AddChildToVerticalBox(HeaderRow)->SetPadding(FMargin(4, 0, 0, 10));
    }

    for (int32 i = 0; i < Lists.Num(); ++i)
    {
        const auto& Tab = TargetTabs[i];
        check(static_cast<int32>(Tab.Category) == i);
        Lists[i].Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), FName(Tab.BoxName));
        Box->AddChildToVerticalBox(Lists[i].Box);
    }
    VehicleHintLabel = MakeLabel(TEXT("暂无可用车辆"), 14, FLinearColor::Gray);
    Box->AddChildToVerticalBox(VehicleHintLabel)->SetPadding(FMargin(4, 8, 0, 4));

    Tooltip = CreateWidget<UControlTargetTooltipWidget>(this);
    Tooltip->Build();
    TooltipSlot = RootCanvas->AddChildToCanvas(Tooltip);
    TooltipSlot->SetAutoSize(true);
    TooltipSlot->SetZOrder(100);
    // 弹窗右缘对齐 Position.X、垂直居中对齐 Position.Y（固定在菜单面板左侧）
    TooltipSlot->SetAnchors(FAnchors(0.f, 0.f));
    TooltipSlot->SetAlignment(FVector2D(1.f, 0.5f));
    TooltipSlot->SetPosition(FVector2D::ZeroVector);

    // 底部提示
    Box->AddChildToVerticalBox(MakeLabel(TEXT("Tab 展开 / 收起"), 12, FLinearColor::Gray))
        ->SetPadding(FMargin(4, 10, 0, 0));

    // 默认显示无人机类别
    SetCategory(EControlCategory::Drone);
}

void UControlTargetSwitchWidget::SetEntries(EControlCategory Category, TArray<FControlTargetEntryData> Entries)
{
    const int32 Page = static_cast<int32>(Category);
    if (!Lists.IsValidIndex(Page))
    {
        return;
    }
    auto& List = Lists[Page];
    const auto& Tab = TargetTabs[Page];
    // 刷新时先解绑旧行，避免延迟事件落到新列表同下标条目。
    for (int32 i = 0; i < List.Box->GetChildrenCount(); ++i)
    {
        auto* Old = List.GetRow(i);
        Old->OnEntryClicked.RemoveAll(this);
        Old->OnEntryHovered.RemoveAll(this);
        Old->OnEntryUnhovered.RemoveAll(this);
        Old->OnEntrySettings.RemoveAll(this);
        Old->OnEntryPayload.RemoveAll(this);
        Old->OnEntryBackpack.RemoveAll(this);
    }
    List.Box->ClearChildren();
    for (int32 i = 0; i < Entries.Num(); ++i)
    {
        auto* Row = CreateWidget<UControlTargetEntryWidget>(this);
        Row->SetupEntry(i, MoveTemp(Entries[i]), Tab.bSettings, Tab.bBackpack, Tab.bPayload);
        Row->OnEntryClicked.AddUObject(this, &ThisClass::HandleEntryClicked, Category);
        Row->OnEntryHovered.AddUObject(this, &ThisClass::HandleEntryHovered, Category);
        Row->OnEntryUnhovered.AddDynamic(this, &ThisClass::HandleEntryUnhovered);
        if (Tab.bSettings)
        {
            Row->OnEntrySettings.AddDynamic(this, &ThisClass::HandleEntrySettings);
        }
        if (Tab.bBackpack)
        {
            Row->OnEntryBackpack.AddDynamic(this, &ThisClass::HandleCharacterBackpack);
        }
        if (Tab.bPayload)
        {
            Row->OnEntryPayload.AddDynamic(this, &ThisClass::HandleEntryPayload);
        }
        auto* RowSlot = List.Box->AddChildToVerticalBox(Row);
        RowSlot->SetPadding(FMargin(0, 4));
        RowSlot->SetHorizontalAlignment(HAlign_Fill);
    }
    List.Highlight(List.Selected);
    SetCategory(SelectedCategory);
}

void UControlTargetSwitchWidget::HighlightEntry(EControlCategory Category, int32 Index)
{
    const int32 Page = static_cast<int32>(Category);
    if (Lists.IsValidIndex(Page))
    {
        Lists[Page].Highlight(Index);
    }
}

UTexture* UControlTargetSwitchWidget::GetThumbnail(EControlCategory Category, int32 Index) const
{
    const int32 Page = static_cast<int32>(Category);
    const auto* Row = Lists.IsValidIndex(Page) ? Lists[Page].GetRow(Index) : nullptr;
    return Row ? Row->GetData().Thumbnail.Get() : nullptr;
}

void UControlTargetSwitchWidget::SetCategory(EControlCategory Category)
{
    const int32 Page = static_cast<int32>(Category);
    if (!Lists.IsValidIndex(Page))
    {
        return;
    }
    SelectedCategory = Category;
    for (int32 i = 0; i < Lists.Num(); ++i)
    {
        CategoryRows[i]->SetSelected(i == Page);
        Lists[i].Box->SetVisibility(i == Page ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    }
    VehicleHintLabel->SetVisibility(Category == EControlCategory::Vehicle && !Lists[Page].Box->GetChildrenCount()
        ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    HideTooltip();
}

bool UControlTargetSwitchWidget::CanInteract(EControlCategory Category, int32 Index) const
{
    const int32 Page = static_cast<int32>(Category);
    return bOpen && SelectedCategory == Category && Lists.IsValidIndex(Page) && Lists[Page].GetRow(Index);
}

void UControlTargetSwitchWidget::HandleEntryHovered(int32 Index, EControlCategory Category)
{
    if (!CanInteract(Category, Index))
    {
        return;
    }
    const int32 Page = static_cast<int32>(Category);
    const auto& List = Lists[Page];
    auto* Row = List.GetRow(Index);
    const bool bCurrentMap = Category == EControlCategory::Map && List.Selected == Index;
    Tooltip->Present(Row->GetData(), bCurrentMap ? TEXT("当前所在地图，不可切换。") : TargetTabs[Page].Description,
        Category == EControlCategory::Drone);

    const FGeometry& RootGeom = GetCachedGeometry();
    if (TooltipSlot && PanelBorder && Row)
    {
        UButton* EntryButton = Row->GetEntryButton();
        if (EntryButton)
        {
            const FGeometry& PanelGeom = PanelBorder->GetCachedGeometry();
            const FGeometry& EntryGeom = EntryButton->GetCachedGeometry();
            const FVector2D PanelPos = RootGeom.AbsoluteToLocal(PanelGeom.GetAbsolutePosition());
            const FVector2D EntryPos = RootGeom.AbsoluteToLocal(EntryGeom.GetAbsolutePosition());
            const float EntryCenterY = EntryPos.Y + EntryGeom.GetLocalSize().Y * 0.5f;
            TooltipSlot->SetPosition(FVector2D(PanelPos.X - 6.f, EntryCenterY));
        }
    }
}
void UControlTargetSwitchWidget::HideTooltip()
{
    if (Tooltip)
    {
        Tooltip->SetVisibility(ESlateVisibility::Collapsed);
    }
}

void UControlTargetSwitchWidget::ToggleMenu()
{
    bOpen = !bOpen;
    HideTooltip();
    // 收起只移动面板，焦点会留在屏幕外的按钮上，空格可能再次触发点击。
    if (!bOpen && (HasKeyboardFocus() || HasFocusedDescendants()))
    {
        UWidgetBlueprintLibrary::SetFocusToGameViewport();
    }
    // 右侧面板：展开时贴右缘留 16px 边距，收起时滑出屏幕右侧
    TargetX = bOpen ? -16.f : PanelWidth + 60.f;
    // 广播开合状态（收起时外部联动关闭 settings.json 配置面板）
    OnMenuToggled.Broadcast(bOpen);
}

void UControlTargetSwitchWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    // 页签滚动动画：当前偏移向目标偏移平滑插值（速度 12，约 0.2s 收敛）
    if (TabScrollBox)
    {
        const float Current = TabScrollBox->GetScrollOffset();
        const float Max = TabScrollBox->GetScrollOffsetOfEnd();
        if (!FMath::IsNearlyEqual(Current, TabScrollTarget, 0.5f))
        {
            const float Next = FMath::FInterpTo(Current, TabScrollTarget, InDeltaTime, 12.f);
            TabScrollBox->SetScrollOffset(FMath::Clamp(Next, 0.f, Max));
        }
        // 边界置灰：最左禁用左箭头，最右禁用右箭头（手动拖拽也能同步状态）
        if (TabArrowLeftBtn)
        {
            TabArrowLeftBtn->SetIsEnabled(Current > 0.5f);
        }
        if (TabArrowRightBtn)
        {
            TabArrowRightBtn->SetIsEnabled(Max > 0.5f && Current < Max - 0.5f);
        }
    }

    if (PanelSlot && !FMath::IsNearlyEqual(CurrentX, TargetX, 0.5f))
    {
        CurrentX = FMath::FInterpTo(CurrentX, TargetX, InDeltaTime, 10.f);
        PanelSlot->SetPosition(FVector2D(CurrentX, 80.f));
    }

    // 弹窗为固定位置；仅在内容尺寸就绪后做一次视口边界收拢，防止过高时上下越界
    if (Tooltip && TooltipSlot &&
        Tooltip->GetVisibility() != ESlateVisibility::Collapsed)
    {
        const FVector2D ViewportSize = MyGeometry.GetLocalSize();
        const FVector2D TipSize = Tooltip->GetDesiredSize();
        if (TipSize.Y > 0.f && TipSize.X > 0.f)
        {
            const FVector2D Pos = TooltipSlot->GetPosition();
            const float Half = TipSize.Y * 0.5f;
            const float ClampedY = FMath::Clamp(Pos.Y, Half + 8.f,
                FMath::Max(Half + 8.f, ViewportSize.Y - Half - 8.f));
            if (!FMath::IsNearlyEqual(ClampedY, Pos.Y))
            {
                TooltipSlot->SetPosition(FVector2D(Pos.X, ClampedY));
            }
        }
    }
}

void UControlTargetSwitchWidget::HandleEntryClicked(int32 Index, EControlCategory Category)
{
    if (!CanInteract(Category, Index))
    {
        return;
    }
    auto& List = Lists[static_cast<int32>(Category)];
    // 当前地图不重复加载。当前无人机仍允许接管，高亮由切换器确认。
    if (Category == EControlCategory::Map && Index == List.Selected)
    {
        return;
    }
    if (Category != EControlCategory::Drone)
    {
        List.Highlight(Index);
    }
    switch (Category)
    {
    case EControlCategory::Drone:     OnModelPicked.Broadcast(Index); break;
    case EControlCategory::Character: OnCharacterPicked.Broadcast(Index); break;
    case EControlCategory::Vehicle:   OnVehiclePicked.Broadcast(Index); break;
    case EControlCategory::Map:       OnMapPicked.Broadcast(Index); break;
    default: return;
    }
    ToggleMenu();
}

void UControlTargetSwitchWidget::HandleEntryUnhovered()
{
    HideTooltip();
}

void UControlTargetSwitchWidget::HandleEntrySettings(int32 Index)
{
    if (CanInteract(EControlCategory::Drone, Index))
    {
        OnSettingsRequested.Broadcast(Index);
    }
}

void UControlTargetSwitchWidget::HandleEntryPayload(int32 Index)
{
    // 挂载按钮：广播后菜单保持展开（与"设置"按钮一致的交互），面板由 Switcher 唤出
    if (CanInteract(EControlCategory::Drone, Index))
    {
        OnPayloadRequested.Broadcast(Index);
    }
}

void UControlTargetSwitchWidget::HandleCharacterBackpack(int32 Index)
{
    // 背包按钮：广播后菜单保持展开（与"设置"按钮一致的交互），面板由 Switcher 唤出
    if (CanInteract(EControlCategory::Character, Index))
    {
        OnCharacterInventoryRequested.Broadcast(Index);
    }
}

void UControlTargetSwitchWidget::HandleCategoryClicked(int32 Index)
{
    // 页签行广播的下标即 EControlCategory 值（契约见 Core/Types/ControlTypes.h）
    SetCategory(static_cast<EControlCategory>(Index));
}

UTextBlock* UControlTargetSwitchWidget::MakeLabel(const FString& Text, int32 FontSize, FLinearColor Color) const
{
    // 本面板所有文字均为粗体（保持既有视觉），走共享样式工厂
    return SimPanelStyle::MakeLabel(WidgetTree, Text, FontSize, Color, /*bBold*/ true);
}

UButton* UControlTargetSwitchWidget::MakeTabArrowButton(const FString& Name, const FString& Glyph) const
{
    UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), *Name);
    // 圆角描边按钮，与菜单面板同一视觉语言
    FButtonStyle Style = Btn->GetStyle();
    Style.SetNormal(FSlateRoundedBoxBrush(PanelBg, 4.f, Accent, 1.f));
    Style.SetHovered(FSlateRoundedBoxBrush(Accent, 4.f, Accent, 1.f));
    Style.SetPressed(FSlateRoundedBoxBrush(Accent, 4.f, Accent, 1.f));
    // Disabled 灰态：滚动到边界时对应箭头置灰不可点
    Style.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(0.12f, 0.12f, 0.12f, 0.7f), 4.f,
        FLinearColor(0.3f, 0.3f, 0.3f, 1.f), 1.f));
    Style.SetNormalPadding(FMargin(4.f, 5.f));
    Style.SetPressedPadding(FMargin(4.f, 5.f));
    Btn->SetStyle(Style);
    Btn->AddChild(MakeLabel(Glyph, 16, FLinearColor::White));
    return Btn;
}

void UControlTargetSwitchWidget::NudgeTabScroll(float Dir)
{
    if (!TabScrollBox)
    {
        return;
    }
    // 只设定目标偏移，实际滚动由 NativeTick 插值平滑趋近（点击翻页丝滑过渡）
    const float Max = TabScrollBox->GetScrollOffsetOfEnd();
    TabScrollTarget = FMath::Clamp(TabScrollTarget + Dir * TabViewportWidth, 0.f, Max);
}

void UControlTargetSwitchWidget::HandleTabScrollLeft()
{
    NudgeTabScroll(-1.f);
}

void UControlTargetSwitchWidget::HandleTabScrollRight()
{
    NudgeTabScroll(1.f);
}
