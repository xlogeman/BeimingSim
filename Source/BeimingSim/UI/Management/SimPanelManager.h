#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "SimPanelManager.generated.h"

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
    void SetToolbarVisible(bool bVisible);
    void BindKeys(UInputComponent& Input);
    void OnSwitcherToggled(bool bOpen);
    bool HasOpenPanels() const;

private:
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
};
