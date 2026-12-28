#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "AirSimCameraDirector.h"
#include "BeimingSimPlayerController.generated.h"

/**
 * 显示鼠标光标的 PlayerController。
 * 打包运行时游戏窗口内默认隐藏系统光标（bShowMouseCursor=False），
 * 此处强制显示，使鼠标在窗口内可见且不被捕获锁定。
 *
 * 额外提供自由视角切换：按 F9 在 载具操控 / 自由飞行观察相机 之间切换
 * （自由飞行相机为 AFreeFlyCameraPawn，编辑器视口风格操作）。
 */
UCLASS()
class BEIMINGSIM_API ABeimingSimPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    ABeimingSimPlayerController();

    virtual void BeginPlay() override;
    virtual void SetupInputComponent() override;

    /** 在载具操控与自由飞行观察相机之间切换 */
    UFUNCTION(BlueprintCallable, Category = "BeimingSim|FreeFly")
    void ToggleFreeFlyCamera();

    /** 追拍视角方位切换：0=后方 1=前方 2=左侧 3=右侧（方向键 ↑前 ↓后 ←左 →右，自由视角期间不响应） */
    void SwitchChaseDirection(int Direction);
    void SwitchChaseDirectionRear()  { SwitchChaseDirection(0); }
    void SwitchChaseDirectionFront() { SwitchChaseDirection(1); }
    void SwitchChaseDirectionLeft()  { SwitchChaseDirection(2); }
    void SwitchChaseDirectionRight() { SwitchChaseDirection(3); }

    /** 记录当前 AirSim CameraDirector 的视图模式（切换操控对象前调用，便于切回时恢复） */
    void CaptureDirectorViewMode();

    /** 恢复 CaptureDirectorViewMode 记录的视图模式；无记录时退回当前 Pawn 默认相机 */
    void RestoreDirectorViewMode();

    /** 载具空闲输入态：GameAndUI、光标可见、无鼠标捕获（无人机操控默认态） */
    void ApplyVehicleIdleInputMode();

    /** 人物操控输入态：GameOnly、隐藏光标、持续捕获鼠标（第三人称视角转动） */
    void ApplyCharacterControlInputMode();

    /** 人物态菜单输入态：GameAndUI、光标可见、无捕获（Tab 菜单需要点击） */
    void ApplyCharacterMenuInputMode();

    /** 自由视角空闲态输入模式：光标可见、仅右键按下可触发捕获（供 FreeFlyCameraPawn 在松开右键时调用） */
    void ApplyFreeFlyIdleInputMode();

    /** 按住 Alt 时临时显示光标（用于在隐藏光标的操控态点击/拖动 UI，如画中画窗口），松开恢复 */
    void HandleAltPressed();
    void HandleAltReleased();

    /** Alt 当前是否按住（期间视为"用户在操作 UI"，Pawn 应抑制视角/攻击等游戏内鼠标响应） */
    bool IsAltHeld() const { return bAltHeld; }

    void OnSwitcherToggled(bool bOpen);
    void RefreshPanelInput(bool bClosingOverlay = false);
    bool HasInteractivePanel() const { return bPanelInputActive; }
    void ToggleMainMenuOverlay();
    bool IsMainMenuActive() const;

protected:
    UPROPERTY(Transient)
    TObjectPtr<class AFreeFlyCameraPawn> FreeFlyPawn;

    UPROPERTY(Transient)
    TObjectPtr<APawn> SavedVehiclePawn;

    bool bFreeFlyActive = false;

    /** 进入自由视角前 CameraDirector 所处的视图模式（如 SpringArmChase 追拍），退出时恢复 */
    ECameraDirectorMode SavedDirectorMode = ECameraDirectorMode::CAMERA_DIRECTOR_MODE_FPV;
    bool bSavedDirectorModeValid = false;

    /** Alt 覆盖标记：仅在"按 Alt 前光标不可见"时置位；松开 Alt 且标记仍有效时恢复隐藏。
     *  期间任何输入模式切换（Apply* 包装函数）都会清除标记，由新模式接管光标可见性。 */
    bool bAltForcedShow = false;

    /** Alt 物理按住状态（与覆盖标记独立：GameAndUI 态按下 Alt 也算按住） */
    bool bAltHeld = false;

private:
    // 鼠标事件和人物 Tick 直接读取，避免每帧遍历场景。
    bool bPanelInputActive = false;

    UPROPERTY(Transient)
    TObjectPtr<class USimPanelManager> PanelManager;


    /** 主菜单覆盖层（复用 UMainMenuWidget，首次按 ESC 时惰性创建） */
    UPROPERTY(Transient)
    TObjectPtr<class UMainMenuWidget> MainMenuOverlay;
};
