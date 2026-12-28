#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "SimPanelPolicy.h"
#include "SimPanelManager.generated.h"

class UUserWidget;
class APawn;

class UInputComponent;
class UPayloadPanelController;
class ABeimingSimPlayerController;

// 随本地仿真控制器创建。使用面板自身的可见状态，避免保存第二份开关状态。
UCLASS()
class USimPanelManager : public UObject
{
    GENERATED_BODY()

public:
    void ShowToolbar();
    void BindKeys(UInputComponent& Input);
    static void NotifyPanelChanged(const UUserWidget& Widget, ESimPanel Panel, bool bOpen);
    static void NotifySettingsSaved(const UUserWidget& Widget);
    void RefreshState();
    void ToggleMainMenuOverlay();
    bool IsMainMenuActive() const;

private:
    void OnPanelChanged(ESimPanel Panel, bool bOpen);
    void ClosePanels(ESimPanel Panels);
    bool HasOpenPanels() const;
    void SetToolbarVisible(bool bVisible);
    bool bCoordinating = false;

    UPROPERTY(Transient)
    TObjectPtr<class UMainMenuWidget> MainMenuOverlay;

    TWeakObjectPtr<class USimToolbarWidget> Toolbar;

    ABeimingSimPlayerController* Controller() const;
    UFUNCTION()
    void HandleEscape();
    UFUNCTION()
    void ToggleSwitcher();
    UFUNCTION()
    void ToggleCameras();
    UFUNCTION()
    void ToggleEnvironment();
    UFUNCTION()
    void TogglePayload();
    void ClosePayload();

    UFUNCTION()
    void OnPawnChanged(APawn* OldPawn, APawn* NewPawn);

    UPROPERTY(Transient)
    TObjectPtr<UPayloadPanelController> PayloadPanel;

    UPROPERTY(Transient)
    TObjectPtr<class USimEnvironmentWidget> EnvironmentPanel;
};
