#include "SimPanelManager.h"
#include "SimToolbarWidget.h"
#include "UI/MainMenu/MainMenuWidget.h"
#include "Drone/UI/PayloadPanelController.h"
#include "Vehicles/Multirotor/FlyingPawn.h"
#include "Engine/Engine.h"
#include "Camera/PiP/CameraPiPManager.h"
#include "Components/InputComponent.h"
#include "Config/SimConfigManager.h"
#include "Core/ActorQuery.h"
#include "Core/BeimingSimPlayerController.h"
#include "Switch/ControlTargetSwitcher.h"

using BeimingQuery::FindFirstActor;

ABeimingSimPlayerController* USimPanelManager::Controller() const
{
    return CastChecked<ABeimingSimPlayerController>(GetOuter());
}

void USimPanelManager::ShowToolbar()
{
    auto* Bar = CreateWidget<USimToolbarWidget>(Controller());
    if (!Bar)
    {
        return;
    }
    Bar->Build();
    Bar->AddAction(TEXT("菜单"), TEXT("Esc"), TEXT("Menu"), HAlign_Left)->OnClicked.AddDynamic(this, &ThisClass::HandleEscape);
    Bar->AddAction(TEXT("镜头"), TEXT("V"), TEXT("Camera"))->OnClicked.AddDynamic(this, &ThisClass::ToggleCameras);
    Bar->AddAction(TEXT("挂载"), TEXT("B"), TEXT("Payload"))->OnClicked.AddDynamic(this, &ThisClass::TogglePayload);
    Bar->AddAction(TEXT("环境"), TEXT("O"), TEXT("Environment"))->OnClicked.AddDynamic(this, &ThisClass::ToggleEnvironment);
    Bar->AddAction(TEXT("切换"), TEXT("Tab"), TEXT("Switch"))->OnClicked.AddDynamic(this, &ThisClass::ToggleSwitcher);
    Bar->AddToPlayerScreen(80);
    Toolbar = Bar;
}

void USimPanelManager::SetToolbarVisible(bool bVisible)
{
    if (auto* Bar = Toolbar.Get())
    {
        Bar->SetShown(bVisible);
    }
}

void USimPanelManager::BindKeys(UInputComponent& Input)
{
    Controller()->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::OnPawnChanged);
    Input.BindKey(EKeys::B, IE_Pressed, this, &ThisClass::TogglePayload);
    Input.BindKey(EKeys::Escape, IE_Pressed, this, &ThisClass::HandleEscape);
    Input.BindKey(EKeys::Tab, IE_Pressed, this, &ThisClass::ToggleSwitcher);
    Input.BindKey(EKeys::V, IE_Pressed, this, &ThisClass::ToggleCameras);
    Input.BindKey(EKeys::O, IE_Pressed, this, &ThisClass::ToggleEnvironment);
}

bool USimPanelManager::HasOpenPanels() const
{
    UWorld* World = Controller()->GetWorld();
    const auto* Config = FindFirstActor<ASimConfigManager>(World);
    const auto* Switcher = FindFirstActor<AControlTargetSwitcher>(World);
    const auto* Cameras = FindFirstActor<ACameraPiPManager>(World);
    // 独立的监控小窗不占用菜单输入。
    return (PayloadPanel && PayloadPanel->IsPanelOpen()) || (Config && Config->IsAnyPanelOpen()) || (Switcher && Switcher->IsMenuOpen())
        || (Cameras && Cameras->IsCameraMenuOpen());
}

void USimPanelManager::NotifyPanelChanged(const UUserWidget& Widget, ESimPanel Panel, bool bOpen)
{
    if (auto* PC = Cast<ABeimingSimPlayerController>(Widget.GetOwningPlayer()))
    {
        PC->GetPanelManager()->OnPanelChanged(Panel, bOpen);
    }
}

void USimPanelManager::RefreshState()
{
    const auto State = SimPanelPolicy::Resolve(HasOpenPanels(), IsMainMenuActive(),
        MainMenuOverlay && MainMenuOverlay->IsOverlayClosing());
    SetToolbarVisible(State.bShowToolbar);
    Controller()->ApplyPanelInput(State.bPanelInput);
}

bool USimPanelManager::IsMainMenuActive() const
{
    return MainMenuOverlay && MainMenuOverlay->IsOverlayShownOrFading();
}

void USimPanelManager::ToggleMainMenuOverlay()
{
    if (!IsValid(MainMenuOverlay))
    {
        MainMenuOverlay = CreateWidget<UMainMenuWidget>(Controller());
        if (!MainMenuOverlay)
        {
            return;
        }
        MainMenuOverlay->BuildUI(/*bAsOverlay=*/true);
        MainMenuOverlay->SetVisibility(ESlateVisibility::Hidden);
        MainMenuOverlay->AddToViewport(200);
        // 渐隐开始时已恢复操控，结束时只需要恢复工具栏。
        MainMenuOverlay->OnOverlayHidden.BindWeakLambda(this, [this]()
        {
            SetToolbarVisible(!HasOpenPanels());
        });
    }

    if (!IsMainMenuActive())
    {
        MainMenuOverlay->ShowOverlay();
    }
    else
    {
        MainMenuOverlay->HideOverlay();
    }
    RefreshState();
}

void USimPanelManager::ClosePanels(ESimPanel Panels)
{
    using P = ESimPanel;
    UWorld* World = Controller()->GetWorld();
    if (EnumHasAnyFlags(Panels, P::Payload))
    {
        ClosePayload();
    }
    if (EnumHasAnyFlags(Panels, P::Settings | P::Environment))
    {
        if (auto* Config = FindFirstActor<ASimConfigManager>(World))
        {
            if (EnumHasAnyFlags(Panels, P::Environment))
            {
                Config->CloseEnvironmentPanel();
            }
            if (EnumHasAnyFlags(Panels, P::Settings))
            {
                Config->CloseSettingsPanel();
            }
        }
    }
    if (EnumHasAnyFlags(Panels, P::Cameras))
    {
        if (auto* Cameras = FindFirstActor<ACameraPiPManager>(World))
        {
            Cameras->CloseCameraMenu();
        }
    }
    if (EnumHasAnyFlags(Panels, P::Switcher))
    {
        if (auto* Switcher = FindFirstActor<AControlTargetSwitcher>(World); Switcher && Switcher->IsMenuOpen())
        {
            Switcher->CloseMenu();
        }
    }
}

void USimPanelManager::HandleEscape()
{
    if (!HasOpenPanels())
    {
        ToggleMainMenuOverlay();
        return;
    }
    TGuardValue<bool> Guard(bCoordinating, true);
    ClosePanels(SimPanelPolicy::SidePanels | ESimPanel::Settings);
    RefreshState();
}

void USimPanelManager::OnPanelChanged(ESimPanel Panel, bool bOpen)
{
    // 关闭切换菜单也会同步通知，继续收起其子面板，最外层才刷新输入。
    const bool bNested = bCoordinating;
    TGuardValue<bool> Guard(bCoordinating, true);
    ClosePanels(SimPanelPolicy::PanelsToClose(Panel, bOpen));
    if (!bNested)
    {
        RefreshState();
    }
}

void USimPanelManager::ToggleSwitcher()
{
    if (!IsMainMenuActive())
    {
        if (auto* Switcher = FindFirstActor<AControlTargetSwitcher>(Controller()->GetWorld()))
        {
            Switcher->ToggleMenu();
        }
    }
}

void USimPanelManager::ToggleCameras()
{
    if (!IsMainMenuActive())
    {
        if (auto* Cameras = FindFirstActor<ACameraPiPManager>(Controller()->GetWorld()))
        {
            Cameras->ToggleCameraMenu();
        }
    }
}

void USimPanelManager::ToggleEnvironment()
{
    if (!IsMainMenuActive())
    {
        if (auto* Config = FindFirstActor<ASimConfigManager>(Controller()->GetWorld()))
        {
            Config->TogglePanel();
        }
    }
}

void USimPanelManager::ClosePayload()
{
    if (PayloadPanel)
    {
        PayloadPanel->ClosePanel();
    }
}

void USimPanelManager::OnPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
    if (OldPawn != NewPawn && PayloadPanel && PayloadPanel->IsPanelOpen())
    {
        ClosePayload();
    }
}

void USimPanelManager::TogglePayload()
{
    auto* PC = Controller();
    if (IsMainMenuActive())
    {
        return;
    }
    if (PayloadPanel && PayloadPanel->IsPanelOpen())
    {
        ClosePayload();
        return;
    }
    auto* Drone = Cast<AFlyingPawn>(PC->GetPawn());
    if (!Drone)
    {
        if (GEngine)
        {
            GEngine->AddOnScreenDebugMessage(INDEX_NONE, 2.f, FColor::Yellow, TEXT("请先切换至无人机"));
        }
        return;
    }

    UWorld* World = PC->GetWorld();
    auto* Switcher = FindFirstActor<AControlTargetSwitcher>(World);
    if (!PayloadPanel)
    {
        PayloadPanel = NewObject<UPayloadPanelController>(PC);
    }
    const FString Name = Switcher ? Switcher->GetCurrentDroneName() : FString();
    PayloadPanel->OpenPanel(Name.IsEmpty() ? Drone->GetName() : Name);
}
