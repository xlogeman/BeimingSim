#include "SimPanelManager.h"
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

void USimPanelManager::BindKeys(UInputComponent& Input)
{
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
    return (Config && Config->IsAnyPanelOpen()) || (Switcher && Switcher->IsMenuOpen())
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
            Config->TogglePanel();
            PC->RefreshPanelInput();
        }
    }
}
