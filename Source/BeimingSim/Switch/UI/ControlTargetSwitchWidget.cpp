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
#include "Components/Image.h"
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
    // 类别页签显示名（下标即类别号：0=无人机 1=人物 2=车辆 3=地图）
    const TArray<FString> CategoryNames = { TEXT("无人机"), TEXT("人物"), TEXT("车辆"), TEXT("地图") };
}

void UControlTargetSwitchWidget::BuildMenu(const TArray<FString>& InModelNames, const TArray<FString>& InCharacterNames)
{
    ModelNames = InModelNames;
    CharacterNames = InCharacterNames;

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
        for (int32 i = 0; i < CategoryNames.Num(); ++i)
        {
            UControlTargetCategoryWidget* Tab = CreateWidget<UControlTargetCategoryWidget>(
                this, UControlTargetCategoryWidget::StaticClass());
            Tab->SetupCategory(i, CategoryNames[i]);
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

    // 无人机条目：数据驱动创建，不再限制数量
    DroneListBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DroneListBox"));
    Box->AddChildToVerticalBox(DroneListBox);

    EntryRows.Reset();
    EntryTextures.Reset();
    EntryInfos.Reset();
    EntryInfos.SetNum(ModelNames.Num());
    for (int32 i = 0; i < ModelNames.Num(); ++i)
    {
        UControlTargetEntryWidget* Row = CreateWidget<UControlTargetEntryWidget>(
            this, UControlTargetEntryWidget::StaticClass());
        Row->SetupEntry(i, ModelNames[i], /*bShowSettings*/ true, /*bShowBackpack*/ false,
            /*bShowPayload*/ true);
        Row->OnEntryClicked.AddDynamic(this, &UControlTargetSwitchWidget::HandleEntryClicked);
        Row->OnEntryHovered.AddDynamic(this, &UControlTargetSwitchWidget::HandleEntryHovered);
        Row->OnEntryUnhovered.AddDynamic(this, &UControlTargetSwitchWidget::HandleEntryUnhovered);
        Row->OnEntrySettings.AddDynamic(this, &UControlTargetSwitchWidget::HandleEntrySettings);
        Row->OnEntryPayload.AddDynamic(this, &UControlTargetSwitchWidget::HandleEntryPayload);
        UVerticalBoxSlot* RowSlot = DroneListBox->AddChildToVerticalBox(Row);
        RowSlot->SetPadding(FMargin(0, 4));
        RowSlot->SetHorizontalAlignment(HAlign_Fill);
        EntryRows.Add(Row);
        EntryTextures.Add(nullptr);
    }

    // 人物条目：同样数据驱动，取消原 4 个上限
    CharListBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("CharListBox"));
    Box->AddChildToVerticalBox(CharListBox);

    CharRows.Reset();
    CharTextures.Reset();
    for (int32 i = 0; i < CharacterNames.Num(); ++i)
    {
        UControlTargetEntryWidget* Row = CreateWidget<UControlTargetEntryWidget>(
            this, UControlTargetEntryWidget::StaticClass());
        Row->SetupEntry(i, CharacterNames[i], /*bShowSettings*/ false, /*bShowBackpack*/ true);
        Row->OnEntryClicked.AddDynamic(this, &UControlTargetSwitchWidget::HandleCharacterClicked);
        Row->OnEntryBackpack.AddDynamic(this, &UControlTargetSwitchWidget::HandleCharacterBackpack);
        Row->OnEntryHovered.AddDynamic(this, &UControlTargetSwitchWidget::HandleCharHovered);
        Row->OnEntryUnhovered.AddDynamic(this, &UControlTargetSwitchWidget::HandleCharUnhovered);
        UVerticalBoxSlot* RowSlot = CharListBox->AddChildToVerticalBox(Row);
        RowSlot->SetPadding(FMargin(0, 4));
        RowSlot->SetHorizontalAlignment(HAlign_Fill);
        CharRows.Add(Row);
        CharTextures.Add(nullptr);
    }

    // 车辆条目容器 + 占位提示（SetVehicleEntries 有条目时占位提示隐藏）
    VehicleListBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VehicleListBox"));
    Box->AddChildToVerticalBox(VehicleListBox);
    VehicleHintLabel = MakeLabel(TEXT("车辆（未配置，settings.json Vehicles 中添加 physxcar 载具后显示）"), 14, FLinearColor::Gray);
    Box->AddChildToVerticalBox(VehicleHintLabel)->SetPadding(FMargin(4, 8, 0, 4));

    // 地图条目容器（条目由 SetMapEntries 数据驱动创建，与机型/人物同一交互）
    MapListBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MapListBox"));
    Box->AddChildToVerticalBox(MapListBox);

    // 悬停预览弹窗（默认隐藏，放在画布顶层）
    MakeTooltipPanel();

    // 底部提示
    Box->AddChildToVerticalBox(MakeLabel(TEXT("Tab 展开 / 收起"), 12, FLinearColor::Gray))
        ->SetPadding(FMargin(4, 10, 0, 0));

    // 默认显示无人机类别
    SetCategory(EControlCategory::Drone);
}

void UControlTargetSwitchWidget::SetVehicleEntries(const TArray<FString>& InVehicleNames)
{
    VehicleNames = InVehicleNames;
    if (!VehicleListBox)
    {
        return;
    }
    VehicleRows.Reset();
    VehicleTextures.Reset();
    for (int32 i = 0; i < VehicleNames.Num(); ++i)
    {
        UControlTargetEntryWidget* Row = CreateWidget<UControlTargetEntryWidget>(
            this, UControlTargetEntryWidget::StaticClass());
        Row->SetupEntry(i, VehicleNames[i], /*bShowSettings*/ false, /*bShowBackpack*/ false);
        Row->OnEntryClicked.AddDynamic(this, &UControlTargetSwitchWidget::HandleVehicleClicked);
        Row->OnEntryHovered.AddDynamic(this, &UControlTargetSwitchWidget::HandleVehicleHovered);
        Row->OnEntryUnhovered.AddDynamic(this, &UControlTargetSwitchWidget::HandleVehicleUnhovered);
        UVerticalBoxSlot* RowSlot = VehicleListBox->AddChildToVerticalBox(Row);
        RowSlot->SetPadding(FMargin(0, 4));
        RowSlot->SetHorizontalAlignment(HAlign_Fill);
        VehicleRows.Add(Row);
        VehicleTextures.Add(nullptr);
    }
}

void UControlTargetSwitchWidget::SetMapEntries(const TArray<FString>& InMapNames)
{
    MapNames = InMapNames;
    if (!MapListBox)
    {
        return;
    }
    MapRows.Reset();
    for (int32 i = 0; i < MapNames.Num(); ++i)
    {
        UControlTargetEntryWidget* Row = CreateWidget<UControlTargetEntryWidget>(
            this, UControlTargetEntryWidget::StaticClass());
        Row->SetupEntry(i, MapNames[i], /*bShowSettings*/ false, /*bShowBackpack*/ false);
        Row->OnEntryClicked.AddDynamic(this, &UControlTargetSwitchWidget::HandleMapClicked);
        Row->OnEntryHovered.AddDynamic(this, &UControlTargetSwitchWidget::HandleMapHovered);
        Row->OnEntryUnhovered.AddDynamic(this, &UControlTargetSwitchWidget::HandleMapUnhovered);
        UVerticalBoxSlot* RowSlot = MapListBox->AddChildToVerticalBox(Row);
        RowSlot->SetPadding(FMargin(0, 4));
        RowSlot->SetHorizontalAlignment(HAlign_Fill);
        MapRows.Add(Row);
    }
    // 条目就绪后刷新一次高亮（当前所在地图）
    HighlightMap(SelectedMapIndex);
}

void UControlTargetSwitchWidget::SetCategory(EControlCategory Category)
{
    // 枚举值即页签下标（契约见 Core/Types/ControlTypes.h）
    const int32 Index = static_cast<int32>(Category);
    SelectedCategory = Index;
    for (int32 i = 0; i < CategoryRows.Num(); ++i)
    {
        CategoryRows[i]->SetSelected(i == Index);
    }
    if (DroneListBox)
    {
        DroneListBox->SetVisibility(Category == EControlCategory::Drone ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    }
    if (CharListBox)
    {
        CharListBox->SetVisibility(Category == EControlCategory::Character ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    }
    if (VehicleListBox)
    {
        // 有车辆条目时显示条目列表，否则显示占位提示
        const bool bHasVehicles = VehicleRows.Num() > 0;
        VehicleListBox->SetVisibility(Category == EControlCategory::Vehicle && bHasVehicles
            ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    }
    if (VehicleHintLabel)
    {
        VehicleHintLabel->SetVisibility(Category == EControlCategory::Vehicle && VehicleRows.Num() == 0
            ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }
    if (MapListBox)
    {
        MapListBox->SetVisibility(Category == EControlCategory::Map ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    }
    HideTooltip();
}

void UControlTargetSwitchWidget::RequestPickCharacter(int32 Index)
{
    if (!bOpen || !CharacterNames.IsValidIndex(Index))
    {
        return;
    }
    SelectedCharIndex = Index;
    HighlightCharacter(Index);
    OnCharacterPicked.Broadcast(Index);
    ToggleMenu();
}

void UControlTargetSwitchWidget::SetEntryThumbnail(int32 Index, UTexture* Thumbnail)
{
    if (!EntryRows.IsValidIndex(Index) || !Thumbnail)
    {
        return;
    }
    EntryRows[Index]->SetThumbnail(Thumbnail);
    if (EntryTextures.IsValidIndex(Index))
    {
        EntryTextures[Index] = Thumbnail;
    }
}

void UControlTargetSwitchWidget::SetCharacterThumbnail(int32 Index, UTexture* Thumbnail)
{
    if (!CharRows.IsValidIndex(Index))
    {
        return;
    }
    // 缺图（nullptr）时不清空：条目保持占位底色
    if (Thumbnail && CharRows[Index])
    {
        CharRows[Index]->SetThumbnail(Thumbnail);
    }
    CharTextures[Index] = Thumbnail;
}

void UControlTargetSwitchWidget::SetEntryInfo(int32 Index, const FDroneModelInfo& Info)
{
    if (EntryInfos.IsValidIndex(Index))
    {
        EntryInfos[Index] = Info;
    }
}

void UControlTargetSwitchWidget::MakeTooltipPanel()
{
    TooltipBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TooltipBorder"));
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

    TooltipSlot = RootCanvas->AddChildToCanvas(TooltipBorder);
    TooltipSlot->SetAutoSize(true);
    TooltipSlot->SetZOrder(100);
    // 弹窗右缘对齐 Position.X、垂直居中对齐 Position.Y（固定在菜单面板左侧）
    TooltipSlot->SetAnchors(FAnchors(0.f, 0.f));
    TooltipSlot->SetAlignment(FVector2D(1.f, 0.5f));
    TooltipSlot->SetPosition(FVector2D::ZeroVector);
    HideTooltip();
}

void UControlTargetSwitchWidget::ShowTooltip(int32 Index)
{
    if (!TooltipBorder || !ModelNames.IsValidIndex(Index) || !EntryInfos.IsValidIndex(Index))
    {
        return;
    }
    // 机型条目有缩略图，恢复大图区（地图弹窗会隐藏它，展示前先还原）
    if (TooltipImageBox)
    {
        TooltipImageBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    }

    // 大图：复用条目缩略图
    if (TooltipImage)
    {
        FSlateBrush ImgBrush;
        ImgBrush.DrawAs = ESlateBrushDrawType::Image;
        ImgBrush.ImageSize = TooltipImageSize;
        if (EntryTextures.IsValidIndex(Index) && EntryTextures[Index])
        {
            ImgBrush.SetResourceObject(EntryTextures[Index]);
        }
        TooltipImage->SetBrush(ImgBrush);
    }
    if (TooltipNameLabel)
    {
        TooltipNameLabel->SetText(FText::FromString(ModelNames[Index]));
    }
    if (TooltipDescLabel)
    {
        const FText& Desc = EntryInfos[Index].Description;
        TooltipDescLabel->SetText(Desc.IsEmpty()
            ? FText::FromString(TEXT("暂无介绍（可在 ControlTargetSwitcher 的 ModelInfos 中配置）"))
            : Desc);
    }
    if (TooltipParamBox)
    {
        TooltipParamBox->ClearChildren();
        for (const FDroneModelParam& Param : EntryInfos[Index].Params)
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

    TooltipBorder->SetVisibility(ESlateVisibility::HitTestInvisible);

    // 弹窗右缘紧贴菜单面板左缘（留 6px 缝隙），与悬停条目垂直居中对齐。
    // 注意：canvas 槽位坐标是本地逻辑坐标，必须用 AbsoluteToLocal 换算，
    // 直接用绝对坐标相减在 DPI 缩放非 100% 的显示器上位置会偏移
    const FGeometry& RootGeom = GetCachedGeometry();
    if (TooltipSlot && PanelBorder && EntryRows.IsValidIndex(Index) && EntryRows[Index])
    {
        UButton* EntryButton = EntryRows[Index]->GetEntryButton();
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
    if (TooltipBorder)
    {
        TooltipBorder->SetVisibility(ESlateVisibility::Collapsed);
    }
}

void UControlTargetSwitchWidget::ShowMapTooltip(int32 Index)
{
    if (!TooltipBorder || !MapNames.IsValidIndex(Index))
    {
        return;
    }
    ShowItemTooltip(MapRows.IsValidIndex(Index) ? MapRows[Index] : nullptr,
        MapTextures.IsValidIndex(Index) ? MapTextures[Index].Get() : nullptr,
        MapNames[Index],
        Index == SelectedMapIndex
            ? TEXT("当前所在地图，不可切换。")
            : TEXT("点击切换到该地图。切图前会先关停 AirSim API 服务，"
                "地面站需在切图完成后重新连接。"));
}

void UControlTargetSwitchWidget::ShowCharTooltip(int32 Index)
{
    if (!TooltipBorder || !CharacterNames.IsValidIndex(Index))
    {
        return;
    }
    ShowItemTooltip(CharRows.IsValidIndex(Index) ? CharRows[Index] : nullptr,
        CharTextures.IsValidIndex(Index) ? CharTextures[Index].Get() : nullptr,
        CharacterNames[Index],
        TEXT("点击切换到该角色操控（第三人称）。无人机原地待命，地面站控制不受影响。"));
}

void UControlTargetSwitchWidget::ShowVehicleTooltip(int32 Index)
{
    if (!TooltipBorder || !VehicleNames.IsValidIndex(Index))
    {
        return;
    }
    ShowItemTooltip(VehicleRows.IsValidIndex(Index) ? VehicleRows[Index] : nullptr,
        VehicleTextures.IsValidIndex(Index) ? VehicleTextures[Index].Get() : nullptr,
        VehicleNames[Index],
        TEXT("点击切换到车辆操控（W 加速，S 倒车，A/D 转向，空格刹车）。无人机原地待命，地面站控制不受影响。"));
}

void UControlTargetSwitchWidget::ShowItemTooltip(UControlTargetEntryWidget* Row, UTexture* Image,
    const FString& Title, const FString& Desc)
{
    if (!TooltipBorder)
    {
        return;
    }

    // 有预览截图时展示大图区，缺图则隐藏大图只留名称与说明
    if (TooltipImageBox)
    {
        TooltipImageBox->SetVisibility(Image
            ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    }
    if (Image && TooltipImage)
    {
        FSlateBrush ImgBrush;
        ImgBrush.DrawAs = ESlateBrushDrawType::Image;
        ImgBrush.ImageSize = TooltipImageSize;
        ImgBrush.SetResourceObject(Image);
        TooltipImage->SetBrush(ImgBrush);
    }
    if (TooltipNameLabel)
    {
        TooltipNameLabel->SetText(FText::FromString(Title));
    }
    if (TooltipDescLabel)
    {
        TooltipDescLabel->SetText(FText::FromString(Desc));
    }
    // 人物/车辆/地图弹窗没有参数区，统一隐藏（机型弹窗不走本函数）
    if (TooltipParamBox)
    {
        TooltipParamBox->ClearChildren();
        TooltipParamBox->SetVisibility(ESlateVisibility::Collapsed);
    }

    TooltipBorder->SetVisibility(ESlateVisibility::HitTestInvisible);

    // 定位逻辑与机型弹窗一致：右缘贴菜单面板左缘，与悬停条目垂直居中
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

void UControlTargetSwitchWidget::HighlightSelected(int32 Index)
{
    SelectedIndex = Index;
    for (int32 i = 0; i < EntryRows.Num(); ++i)
    {
        EntryRows[i]->SetSelected(i == SelectedIndex);
    }
}

void UControlTargetSwitchWidget::HighlightCharacter(int32 Index)
{
    SelectedCharIndex = Index;
    for (int32 i = 0; i < CharRows.Num(); ++i)
    {
        CharRows[i]->SetSelected(i == SelectedCharIndex && SelectedCategory == static_cast<int32>(EControlCategory::Character));
    }
}

void UControlTargetSwitchWidget::HighlightVehicle(int32 Index)
{
    SelectedVehicleIndex = Index;
    for (int32 i = 0; i < VehicleRows.Num(); ++i)
    {
        VehicleRows[i]->SetSelected(i == SelectedVehicleIndex && SelectedCategory == static_cast<int32>(EControlCategory::Vehicle));
    }
}

void UControlTargetSwitchWidget::HighlightMap(int32 Index)
{
    SelectedMapIndex = Index;
    for (int32 i = 0; i < MapRows.Num(); ++i)
    {
        // 不按页签过滤：创建菜单时处于其他页签，若此时不写入选中态，
        // 切到地图页签后当前地图永远不会高亮（页签收起时状态本就不可见）
        MapRows[i]->SetSelected(i == SelectedMapIndex);
    }
}

void UControlTargetSwitchWidget::SetVehicleThumbnail(int32 Index, UTexture* Thumbnail)
{
    if (!VehicleRows.IsValidIndex(Index))
    {
        return;
    }
    // 缺图（nullptr）时不清空：条目保持占位底色
    if (Thumbnail && VehicleRows[Index])
    {
        VehicleRows[Index]->SetThumbnail(Thumbnail);
    }
    VehicleTextures[Index] = Thumbnail;
}

void UControlTargetSwitchWidget::SetMapThumbnail(int32 Index, UTexture* Thumbnail)
{
    if (!MapRows.IsValidIndex(Index))
    {
        return;
    }
    // 缺图（nullptr）时不清空：条目保持占位底色
    if (Thumbnail && MapRows[Index])
    {
        MapRows[Index]->SetThumbnail(Thumbnail);
    }
    while (MapTextures.Num() < MapRows.Num())
    {
        MapTextures.Add(nullptr);
    }
    if (MapTextures.IsValidIndex(Index))
    {
        MapTextures[Index] = Thumbnail;
    }
}

void UControlTargetSwitchWidget::ToggleMenu()
{
    bOpen = !bOpen;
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
    if (TooltipBorder && TooltipSlot &&
        TooltipBorder->GetVisibility() != ESlateVisibility::Collapsed)
    {
        const FVector2D ViewportSize = MyGeometry.GetLocalSize();
        const FVector2D TipSize = TooltipBorder->GetDesiredSize();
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

void UControlTargetSwitchWidget::HandleEntryClicked(int32 Index)
{
    RequestPick(Index);
}

void UControlTargetSwitchWidget::HandleEntryHovered(int32 Index)
{
    ShowTooltip(Index);
}

void UControlTargetSwitchWidget::HandleEntryUnhovered()
{
    HideTooltip();
}

void UControlTargetSwitchWidget::HandleEntrySettings(int32 Index)
{
    RequestSettings(Index);
}

void UControlTargetSwitchWidget::HandleEntryPayload(int32 Index)
{
    // 挂载按钮：广播后菜单保持展开（与"设置"按钮一致的交互），面板由 Switcher 唤出
    if (ModelNames.IsValidIndex(Index))
    {
        OnPayloadRequested.Broadcast(Index);
    }
}

void UControlTargetSwitchWidget::HandleCharacterClicked(int32 Index)
{
    RequestPickCharacter(Index);
}

void UControlTargetSwitchWidget::HandleCharacterBackpack(int32 Index)
{
    // 背包按钮：广播后菜单保持展开（与"设置"按钮一致的交互），面板由 Switcher 唤出
    if (CharacterNames.IsValidIndex(Index))
    {
        OnCharacterInventoryRequested.Broadcast(Index);
    }
}

void UControlTargetSwitchWidget::HandleVehicleClicked(int32 Index)
{
    if (!bOpen || !VehicleNames.IsValidIndex(Index))
    {
        return;
    }
    SelectedVehicleIndex = Index;
    HighlightVehicle(Index);
    OnVehiclePicked.Broadcast(Index);
    ToggleMenu();
}

void UControlTargetSwitchWidget::HandleMapClicked(int32 Index)
{
    if (!bOpen || !MapNames.IsValidIndex(Index))
    {
        return;
    }
    // 已在当前地图：不广播，避免无谓的 API 服务关停与延迟切图
    if (Index == SelectedMapIndex)
    {
        return;
    }
    SelectedMapIndex = Index;
    HighlightMap(Index);
    OnMapPicked.Broadcast(Index);
    ToggleMenu();
}

void UControlTargetSwitchWidget::HandleMapHovered(int32 Index)
{
    ShowMapTooltip(Index);
}

void UControlTargetSwitchWidget::HandleMapUnhovered()
{
    HideTooltip();
}

void UControlTargetSwitchWidget::HandleCharHovered(int32 Index)
{
    ShowCharTooltip(Index);
}

void UControlTargetSwitchWidget::HandleCharUnhovered()
{
    HideTooltip();
}

void UControlTargetSwitchWidget::HandleVehicleHovered(int32 Index)
{
    ShowVehicleTooltip(Index);
}

void UControlTargetSwitchWidget::HandleVehicleUnhovered()
{
    HideTooltip();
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

void UControlTargetSwitchWidget::RequestSettings(int32 Index)
{
    OnSettingsRequested.Broadcast(Index);
}

void UControlTargetSwitchWidget::RequestPick(int32 Index)
{
    // 无效下标直接忽略。注意：点击"当前选中的机型"也要广播——处于人物等
    // 类别时这是切回无人机操控的入口；同机型重复换装由 Switcher 侧守卫忽略
    if (!bOpen || !ModelNames.IsValidIndex(Index))
    {
        return;
    }
    OnModelPicked.Broadcast(Index);
    ToggleMenu();
}
