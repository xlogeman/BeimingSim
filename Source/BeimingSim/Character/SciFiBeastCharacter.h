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
 * 移动动画用编辑器首次启动时生成的 2D 混合空间资产 BS_BeastLocomotion
 * （X=速度、Y=移动方向），Idle / Walk 四向+四斜向 / Run 由资产自动插值混合；
 * 本类运行时只加载播放并喂入速度/方向，不调用任何 editor-only API（可打包）。
 * 跳跃仍用单节点直接播 JumpLoop / JumpEnd（没有 AnimBP 无法做蒙太奇混合）。
 *
 * 和默认人物一样由 ControlTargetSwitcher 固定条目列出，Tab 人物页签即可切换并操控。
 */
UCLASS()
class BEIMINGSIM_API ASciFiBeastCharacter : public ABeimingCharacter
{
    GENERATED_BODY()

public:
    ASciFiBeastCharacter();

    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;

    /** 裸动画角色（无 AnimBP、无蒙太奇）：不支持左键近战攻击 */
    virtual bool SupportsMeleeAttack() const override { return false; }

    /** 预热钩子：钉住基类外观资产 + 本角色的动画序列与混合空间 */
    virtual void CollectPrewarmAssets(TArray<TObjectPtr<USkeletalMesh>>& OutMeshes,
        TArray<TObjectPtr<UClass>>& OutAnimClasses,
        TArray<TObjectPtr<UAnimSequence>>& OutAnims,
        TArray<TObjectPtr<UBlendSpace>>& OutBlendSpaces) const override;

    /** 预热用：同步加载并钉住全部动画资产（由 CollectPrewarmAssets 调用） */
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

    /** 移动混合空间资产（编辑器首次启动自动生成；可替换成自制 BlendSpace） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SciFiBeast|动画")
    TSoftObjectPtr<UBlendSpace> LocomotionAsset = TSoftObjectPtr<UBlendSpace>(FSoftObjectPath(
        TEXT("/Game/SciFi_Beast06/Animations/BS_BeastLocomotion.BS_BeastLocomotion")));

    /** 落地动画保留时长（秒，播完回到混合空间） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SciFiBeast|动画", meta = (ClampMin = "0.0"))
    float LandingAnimDuration = 0.25f;

private:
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

    TObjectPtr<UAnimSequence> AnimJumpLoop = nullptr;
    TObjectPtr<UAnimSequence> AnimJumpEnd = nullptr;

    bool bWasFalling = false;
    float LandingTimer = 0.f;
};
