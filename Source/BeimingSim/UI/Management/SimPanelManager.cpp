#include "SimPanelManager.h"
#include "SimToolbarWidget.h"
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
        Bar->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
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

void USimPanelManager::HandleEscape()
{
    auto* PC = Controller();
    if (!HasOpenPanels())
    {
        PC->ToggleMainMenuOverlay();
        return;
    }

    ClosePayload();
    UWorld* World = PC->GetWorld();
    if (auto* Config = FindFirstActor<ASimConfigManager>(World))
    {
        Config->CloseAllPanels();
    }
    if (auto* Cameras = FindFirstActor<ACameraPiPManager>(World))
    {
        Cameras->CloseCameraMenu();
    }
    if (auto* Switcher = FindFirstActor<AControlTargetSwitcher>(World); Switcher && Switcher->IsMenuOpen())
    {
        Switcher->CloseMenu(); // OnSwitcherToggled 统一恢复输入
        return;
    }
    PC->RefreshPanelInput();
}

void USimPanelManager::ToggleSwitcher()
{
    auto* PC = Controller();
    if (!PC->IsMainMenuActive())
    {
        if (auto* Switcher = FindFirstActor<AControlTargetSwitcher>(PC->GetWorld()))
        {
            Switcher->ToggleMenu();
        }
    }
}

void USimPanelManager::OnSwitcherToggled(bool bOpen)
{
    auto* PC = Controller();
    if (bOpen)
    {
        ClosePayload();
        if (auto* Cameras = FindFirstActor<ACameraPiPManager>(PC->GetWorld()))
        {
            Cameras->CloseCameraMenu();
        }
    }
    else if (auto* Config = FindFirstActor<ASimConfigManager>(PC->GetWorld()))
    {
        Config->CloseSettingsPanel();
    }
    PC->RefreshPanelInput();
}

void USimPanelManager::ToggleCameras()
{
    auto* PC = Controller();
    if (PC->IsMainMenuActive())
    {
        return;
    }
    ClosePayload();
    UWorld* World = PC->GetWorld();
    if (auto* Cameras = FindFirstActor<ACameraPiPManager>(World))
    {
        Cameras->ToggleCameraMenu();
        if (Cameras->IsCameraMenuOpen())
        {
            if (auto* Switcher = FindFirstActor<AControlTargetSwitcher>(World); Switcher && Switcher->IsMenuOpen())
            {
                Switcher->CloseMenu();
                return;
            }
        }
        PC->RefreshPanelInput();
    }
}

void USimPanelManager::ToggleEnvironment()
{
    auto* PC = Controller();
    if (!PC->IsMainMenuActive())
    {
        if (auto* Config = FindFirstActor<ASimConfigManager>(PC->GetWorld()))
        {
            ClosePayload();
            Config->TogglePanel();
            PC->RefreshPanelInput();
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
        Controller()->RefreshPanelInput();
    }
}

void USimPanelManager::TogglePayload()
{
    auto* PC = Controller();
    if (PC->IsMainMenuActive())
    {
        return;
    }
    if (PayloadPanel && PayloadPanel->IsPanelOpen())
    {
        ClosePayload();
        PC->RefreshPanelInput();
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
    if (Switcher && Switcher->IsMenuOpen())
    {
        Switcher->CloseMenu();
    }
    if (auto* Cameras = FindFirstActor<ACameraPiPManager>(World))
    {
        Cameras->CloseCameraMenu();
    }
    if (auto* Config = FindFirstActor<ASimConfigManager>(World))
    {
        Config->CloseAllPanels();
    }
    if (!PayloadPanel)
    {
        PayloadPanel = NewObject<UPayloadPanelController>(PC);
    }
    const FString Name = Switcher ? Switcher->GetCurrentDroneName() : FString();
    PayloadPanel->OpenPanel(Name.IsEmpty() ? Drone->GetName() : Name);
    PC->RefreshPanelInput();
}
