#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Camera/PiP/PiPCameraTypes.h"
#include "CameraPiPManager.generated.h"

class AControlTargetSwitcher;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UCameraPiPListWidget;
class UCameraPiPWindowWidget;

/**
 * 画中画镜头监视器：按 V 呼出右侧镜头列表（无人机 APIPCamera / 人物 /
 * 其他 Pawn 的相机），点击条目即弹出独立的画中画小窗实时显示该镜头画面，
 * 可多开。由 GameMode 在 BeginPlay 自动生成，无需在关卡里摆放。
 *
 * 每个窗口对应一个 SceneCaptureComponent2D（挂接到镜头组件上，identity 相对
 * 变换继承位姿，随机身/云台/人物自动跟随）渲染到独立 RT；为控制开销，
 * 不用 bCaptureEveryFrame，而由统一定时器手动驱动 CaptureScene，频率由
 * CVar beiming.PiPRefreshRate 控制（默认 30Hz，运行时可调）。
 * 菜单每次展开重新扫描，机型热换装后的相机增减、新增人物/车辆自动纳入；
 * 镜头所属 Actor 被销毁时对应窗口自动关闭。
 */
UCLASS()
class BEIMINGSIM_API ACameraPiPManager : public AActor
{
    GENERATED_BODY()

public:
    ACameraPiPManager();

    virtual void BeginPlay() override;

    /** 画中画 RT 分辨率（画面比例 16:9） */
    static constexpr int32 RTWidth = 640;
    static constexpr int32 RTHeight = 360;

    /** 镜头列表是否展开（Tab 菜单侧互斥联动与输入模式恢复判断用） */
    bool IsCameraMenuOpen() const;

    /** 收起镜头列表（Tab 菜单展开时的互斥联动入口；已收起时无操作） */
    void CloseCameraMenu();

private:
    /** 展开/收起镜头列表；收起时仅隐藏列表（已打开的画中画窗口不受影响） */
    void ToggleCameraMenu();

    UFUNCTION()
    void HandleCameraPicked(int32 Index);

    /** 为条目创建 RT + 捕捉组件 + 窗口控件（同一镜头重复点击直接忽略） */
    void OpenWindow(const FPiPCameraEntry& Entry);

    UFUNCTION()
    void HandleWindowClosed(UCameraPiPWindowWidget* Window);

    /** 销毁窗口：移除捕捉组件、解除 RT 引用、关控件 */
    void CloseWindow(int32 WindowIndex);

    /** 统一刷新：有效窗口逐个 CaptureScene；镜头失效的窗口自动关闭 */
    void RefreshWindows();

    /** V 键绑定（PlayerController 未就绪时定时重试，同 Tab 菜单策略） */
    void BindKeys();

    /** 惰性查找 ControlTargetSwitcher（同帧由 GameMode 生成，必然存在） */
    AControlTargetSwitcher* FindSwitcher();

    /** 镜头菜单开合联动：人物操控态切换输入模式（光标显示/捕获），委托 Switcher 编排 */
    void NotifyMenuToggled(bool bOpen);

    /** Tab 操控菜单（互斥联动用，惰性查找后缓存） */
    UPROPERTY()
    TObjectPtr<AControlTargetSwitcher> SwitcherRef = nullptr;

    UPROPERTY()
    TObjectPtr<UCameraPiPListWidget> ListWidget = nullptr;

    /** 当前扫描结果（与列表条目下标一一对应，每次展开菜单重建） */
    TArray<FPiPCameraEntry> CurrentEntries;

    struct FOpenWindow
    {
        TWeakObjectPtr<UCameraPiPWindowWidget> Widget;
        TObjectPtr<USceneCaptureComponent2D> Capture;
        TObjectPtr<UTextureRenderTarget2D> RT;
        TWeakObjectPtr<USceneComponent> FollowComponent;
    };
    /** 已打开的画中画窗口（多开时按打开顺序级联排布与刷新） */
    TArray<FOpenWindow> OpenWindows;

    FTimerHandle BindKeyRetryTimer;
    FTimerHandle RefreshTimer;
};
