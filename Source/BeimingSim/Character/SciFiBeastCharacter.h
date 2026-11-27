#pragma once

#include "CoreMinimal.h"
#include "Character/BeimingCharacter.h"
#include "SciFiBeastCharacter.generated.h"

class UAnimSequence;
class UAnimationAsset;
class UBlendSpace;

/**
 * 商城资源 SciFi_Beast06 的第三人称角色（ABeimingCharacter 子类）。
 *
 * 资源包只有裸动画序列（没有 AnimBP），因此本类运行时构造一个 2D BlendSpace
 * （X=速度、Y=移动方向），把 Idle / Walk 前后左右 / Run 自动插值混合：
 * 站立起步、加减速、前后左右互切都不会硬切；混合空间自带输入平滑。
 * 跳跃仍用单节点直接播 JumpLoop / JumpEnd（没有 AnimBP 无法做蒙太奇混合）。
 *
 * 和默认人物一样由 DroneModelSwitcher 固定条目列出，Tab 人物页签即可切换并操控。
 */
UCLASS()
class BEIMINGSIM_API ASciFiBeastCharacter : public ABeimingCharacter
{
    GENERATED_BODY()

public:
    ASciFiBeastCharacter();

    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;

    /** 预热用：同步加载并钉住全部动画资产（切换器在缩略图阶段调用） */
    void PinAnimationAssets(TArray<TObjectPtr<UAnimSequence>>& OutAssets) const;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SciFiBeast|动画")
    TSoftObjectPtr<UAnimSequence> IdleAnim;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SciFiBeast|动画")
    TSoftObjectPtr<UAnimSequence> WalkForwardAnim;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SciFiBeast|动画")
    TSoftObjectPtr<UAnimSequence> WalkBackAnim;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SciFiBeast|动画")
    TSoftObjectPtr<UAnimSequence> WalkLeftAnim;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SciFiBeast|动画")
    TSoftObjectPtr<UAnimSequence> WalkRightAnim;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SciFiBeast|动画")
    TSoftObjectPtr<UAnimSequence> RunAnim;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SciFiBeast|动画")
    TSoftObjectPtr<UAnimSequence> JumpLoopAnim;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SciFiBeast|动画")
    TSoftObjectPtr<UAnimSequence> JumpEndAnim;

    /** 混合空间输入平滑时间（秒）：越大起步/转向过渡越柔，0 为无平滑 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SciFiBeast|动画", meta = (ClampMin = "0.0"))
    float AnimSmoothTime = 0.15f;

    /** 落地动画保留时长（秒，播完回到混合空间） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SciFiBeast|动画", meta = (ClampMin = "0.0"))
    float LandingAnimDuration = 0.25f;

private:
    /** 构造运行时 2D 混合空间（Idle / 四向 Walk / Run） */
    void BuildLocomotionBlendSpace();
    /** 每帧更新混合空间坐标（速度、方向）或跳跃动画 */
    void UpdateAnimation(float DeltaTime);
    void PlayAsset(UAnimationAsset* Asset, bool bLooping);

    UPROPERTY(Transient)
    TArray<TObjectPtr<UAnimSequence>> LoadedAnims;

    /** 运行时混合空间，强引用防 GC */
    UPROPERTY(Transient)
    TObjectPtr<UBlendSpace> LocomotionBlendSpace = nullptr;

    UPROPERTY(Transient)
    TObjectPtr<UAnimationAsset> CurrentAsset = nullptr;

    TObjectPtr<UAnimSequence> AnimIdle = nullptr;
    TObjectPtr<UAnimSequence> AnimWalkF = nullptr;
    TObjectPtr<UAnimSequence> AnimWalkB = nullptr;
    TObjectPtr<UAnimSequence> AnimWalkL = nullptr;
    TObjectPtr<UAnimSequence> AnimWalkR = nullptr;
    TObjectPtr<UAnimSequence> AnimRun = nullptr;
    TObjectPtr<UAnimSequence> AnimJumpLoop = nullptr;
    TObjectPtr<UAnimSequence> AnimJumpEnd = nullptr;

    bool bWasFalling = false;
    float LandingTimer = 0.f;
};
