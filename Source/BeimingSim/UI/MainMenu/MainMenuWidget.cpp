#include "MainMenuWidget.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WidgetSwitcherSlot.h"
#include "Blueprint/WidgetTree.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UI/Common/SimPanelStyle.h"

void UMainMenuWidget::BuildUI()
{
    // 根：全屏画布，深色底（封面素材可后续替换 Backdrop 的画刷）
    // 注意：纯 C++ 建树必须在 AddToViewport 之前（与 SimRebuildOverlay::BuildOverlay 同理），
    // NativeConstruct 时 Slate 已按空树构建完成，再加控件不会上屏。
    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
    WidgetTree->RootWidget = Root;

    UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>();
    Backdrop->SetBrushColor(FLinearColor(0.02f, 0.03f, 0.05f, 1.f));
    UCanvasPanelSlot* BackdropSlot = Root->AddChildToCanvas(Backdrop);
    BackdropSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));

    // 页面切换器：0=主菜单 1=说明面板
    Switcher = WidgetTree->ConstructWidget<UWidgetSwitcher>();
    UCanvasPanelSlot* SwitcherSlot = Root->AddChildToCanvas(Switcher);
    SwitcherSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));

    Switcher->AddChild(BuildMainPanel());
    Switcher->AddChild(BuildInfoPanel());
}

void UMainMenuWidget::NativeConstruct()
{
    Super::NativeConstruct();

    // 建树在 BuildUI（AddToViewport 之前）；这里只负责绑定回调与初始页面
    if (EnterSimButton)
    {
        EnterSimButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnEnterSimClicked);
        SettingsButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnSettingsClicked);
        DevInfoButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnDevInfoClicked);
        QuitButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnQuitClicked);
        BackButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnBackClicked);
        ShowMain();
    }
}

UBorder* UMainMenuWidget::BuildMainPanel()
{
    using namespace SimPanelStyle;

    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
    Panel->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.f));

    UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>();
    Panel->SetContent(Box);

    // 标题
    UTextBlock* Title = MakeLabel(WidgetTree, TEXT("北冥仿真"), 46, FLinearColor::White, true);
    Title->SetJustification(ETextJustify::Center);
    Box->AddChildToVerticalBox(Title)->SetPadding(FMargin(0, 60, 0, 4));

    UTextBlock* SubTitle = MakeLabel(WidgetTree, TEXT("BeimingSim · 基于 UE 5.8 与 Cosys-AirSim"),
        14, NoteColor);
    SubTitle->SetJustification(ETextJustify::Center);
    Box->AddChildToVerticalBox(SubTitle)->SetPadding(FMargin(0, 0, 0, 40));

    AddMenuButton(Box, EnterSimButton, TEXT("进入仿真"), true);
    AddMenuButton(Box, SettingsButton, TEXT("设置"), false);
    AddMenuButton(Box, DevInfoButton, TEXT("开发者信息"), false);
    AddMenuButton(Box, QuitButton, TEXT("退出仿真"), false);

    return Panel;
}

UBorder* UMainMenuWidget::BuildInfoPanel()
{
    using namespace SimPanelStyle;

    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
    Panel->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.f));

    UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>();
    Panel->SetContent(Box);

    // 占位：上下留白将内容推向垂直居中区域
    USizeBox* TopPad = WidgetTree->ConstructWidget<USizeBox>();
    TopPad->SetHeightOverride(220.f);
    Box->AddChildToVerticalBox(TopPad);

    // 半透明卡片容器
    UBorder* Card = WidgetTree->ConstructWidget<UBorder>();
    Card->SetBrush(MakeRoundBrush(PanelBg, PanelRadius));
    Card->SetPadding(FMargin(28, 20, 28, 20));
    UVerticalBox* CardBox = WidgetTree->ConstructWidget<UVerticalBox>();
    Card->SetContent(CardBox);

    InfoTitle = MakeLabel(WidgetTree, TEXT(""), 20, FLinearColor::White, true);
    CardBox->AddChildToVerticalBox(InfoTitle)->SetPadding(FMargin(0, 0, 0, 12));

    InfoBody = MakeLabel(WidgetTree, TEXT(""), 14, ParamLabelColor);
    InfoBody->SetAutoWrapText(true);
    CardBox->AddChildToVerticalBox(InfoBody)->SetPadding(FMargin(0, 0, 0, 16));

    BackButton = MakeButton(WidgetTree, TEXT("返回"), false);
    USizeBox* BackWrap = WidgetTree->ConstructWidget<USizeBox>();
    BackWrap->SetWidthOverride(120.f);
    BackWrap->SetHeightOverride(36.f);
    BackWrap->SetContent(BackButton);
    UVerticalBoxSlot* BackSlot = CardBox->AddChildToVerticalBox(BackWrap);
    BackSlot->SetHorizontalAlignment(HAlign_Right);

    USizeBox* CardWrap = WidgetTree->ConstructWidget<USizeBox>();
    CardWrap->SetWidthOverride(560.f);
    CardWrap->SetContent(Card);
    UVerticalBoxSlot* CardSlot = Box->AddChildToVerticalBox(CardWrap);
    CardSlot->SetHorizontalAlignment(HAlign_Center);

    return Panel;
}

void UMainMenuWidget::AddMenuButton(UVerticalBox* Box, UButton*& OutButton,
    const FString& Text, bool bPrimary)
{
    using namespace SimPanelStyle;

    UButton* Btn = MakeButton(WidgetTree, Text, bPrimary);
    USizeBox* Wrap = WidgetTree->ConstructWidget<USizeBox>();
    Wrap->SetWidthOverride(260.f);
    Wrap->SetHeightOverride(44.f);
    Wrap->SetContent(Btn);
    UVerticalBoxSlot* BtnSlot = Box->AddChildToVerticalBox(Wrap);
    BtnSlot->SetPadding(FMargin(0, 6));
    BtnSlot->SetHorizontalAlignment(HAlign_Center);
    OutButton = Btn;
}

void UMainMenuWidget::ShowMain()
{
    Switcher->SetActiveWidgetIndex(0);
}

void UMainMenuWidget::ShowInfo(const FString& Title, const FString& Body)
{
    InfoTitle->SetText(FText::FromString(Title));
    InfoBody->SetText(FText::FromString(Body));
    Switcher->SetActiveWidgetIndex(1);
}

void UMainMenuWidget::OnEnterSimClicked()
{
    // 切换到仿真地图：该地图走 BeimingSimGameMode → SimHUD → 正常启动仿真
    UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/Main")));
}

void UMainMenuWidget::OnSettingsClicked()
{
    ShowInfo(TEXT("设置"),
        TEXT("仿真设备与参数管理（暂未接入）。\n\n"
             "现有 SimSettingsWidget 依赖运行中的仿真环境（SimConfigManager），"
             "后续需将其解耦后接入主菜单。"));
}

void UMainMenuWidget::OnDevInfoClicked()
{
    ShowInfo(TEXT("开发者信息"),
        TEXT("北冥仿真 BeimingSim\n\n"
             "基于 Unreal Engine 5.8 与 Cosys-AirSim v3.5.0 构建。\n\n"
             "感谢 Cosys-Lab 开源的 Cosys-AirSim 项目。"));
}

void UMainMenuWidget::OnQuitClicked()
{
    UWorld* World = GetWorld();
    if (APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr)
    {
        // 打包版直接关闭程序；编辑器 PIE 下仅退出预览
        UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
    }
}

void UMainMenuWidget::OnBackClicked()
{
    ShowMain();
}
