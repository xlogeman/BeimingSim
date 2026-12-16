#include "SciFiBeastCharacter.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationAsset.h"
#include "Animation/BlendSpace.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
    const TCHAR* BeastMeshPath = TEXT("/Game/SciFi_Beast06/Mesh/SK_SciFi_Beast06_Skin1.SK_SciFi_Beast06_Skin1");
    const TCHAR* AnimPathPrefix = TEXT("/Game/SciFi_Beast06/Animations/");

    FSoftObjectPath BeastAnimPath(const TCHAR* AnimName)
    {
        return FSoftObjectPath(FString::Printf(TEXT("%s%s.%s"), AnimPathPrefix, AnimName, AnimName));
    }
}

ASciFiBeastCharacter::ASciFiBeastCharacter()
{
    // 野兽体型比默认人形大：胶囊放大、相机拉远；网格对齐值可在蓝图/实例里微调
    GetCapsuleComponent()->SetCapsuleSize(45.f, 90.f);
    MeshOffset = FVector(0.f, 0.f, -90.f);
    // 包内模型正面朝局部 +Y（与 Quinn 骨架惯例一致），转 -90 度对齐角色 +X 前方，
    // 否则第三人称镜头看到的是它的右侧
    MeshYaw = -90.f;
    CameraDistance = 420.f;
    CameraOffset = FVector(0.f, 60.f, 80.f);

    MeshAsset = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(BeastMeshPath));
    // 资源包没有 AnimBP：留空走本类的裸动画状态机（不要加载模板 ABP_Unarmed）
    MeshAnimClass = nullptr;

    IdleAnim = TSoftObjectPtr<UAnimSequence>(BeastAnimPath(TEXT("Anim_SciFi_Beast06_Idle1")));
    WalkForwardAnim = TSoftObjectPtr<UAnimSequence>(BeastAnimPath(TEXT("Anim_SciFi_Beast06_WalkF")));
    WalkBackAnim = TSoftObjectPtr<UAnimSequence>(BeastAnimPath(TEXT("Anim_SciFi_Beast06_WalkB")));
    WalkLeftAnim = TSoftObjectPtr<UAnimSequence>(BeastAnimPath(TEXT("Anim_SciFi_Beast06_WalkL")));
    WalkRightAnim = TSoftObjectPtr<UAnimSequence>(BeastAnimPath(TEXT("Anim_SciFi_Beast06_WalkR")));
    RunAnim = TSoftObjectPtr<UAnimSequence>(BeastAnimPath(TEXT("Anim_SciFi_Beast06_Run")));
    JumpLoopAnim = TSoftObjectPtr<UAnimSequence>(BeastAnimPath(TEXT("Anim_SciFi_Beast06_JumpLoop")));
    JumpEndAnim = TSoftObjectPtr<UAnimSequence>(BeastAnimPath(TEXT("Anim_SciFi_Beast06_JumpEnd")));
}

void ASciFiBeastCharacter::PinAnimationAssets(TArray<TObjectPtr<UAnimSequence>>& OutAssets) const
{
    const TSoftObjectPtr<UAnimSequence>* SoftAnims[] = {
        &IdleAnim, &WalkForwardAnim, &WalkBackAnim, &WalkLeftAnim, &WalkRightAnim,
        &RunAnim, &JumpLoopAnim, &JumpEndAnim
    };
    for (const TSoftObjectPtr<UAnimSequence>* Soft : SoftAnims)
    {
        if (UAnimSequence* Asset = Soft->LoadSynchronous())
        {
            OutAssets.AddUnique(Asset);
        }
    }
}

void ASciFiBeastCharacter::CollectPrewarmAssets(TArray<TObjectPtr<USkeletalMesh>>& OutMeshes,
    TArray<TObjectPtr<UClass>>& OutAnimClasses,
    TArray<TObjectPtr<UAnimSequence>>& OutAnims,
    TArray<TObjectPtr<UBlendSpace>>& OutBlendSpaces) const
{
    // 基类外观资产（MeshAsset 为 nullptr、MeshAnimClass 已被置空，加载自然跳过）
    Super::CollectPrewarmAssets(OutMeshes, OutAnimClasses, OutAnims, OutBlendSpaces);
    // 裸动画角色的动画序列由 C++ 状态机播放，同样需要钉住，否则缩略图阶段的
    // 临时实例销毁后首切会卡顿
    PinAnimationAssets(OutAnims);
    if (UBlendSpace* BlendSpace = LocomotionAsset.LoadSynchronous())
    {
        OutBlendSpaces.Add(BlendSpace);
    }
}

void ASciFiBeastCharacter::BeginPlay()
{
    Super::BeginPlay();

    PinAnimationAssets(LoadedAnims);
    AnimJumpLoop = JumpLoopAnim.LoadSynchronous();
    AnimJumpEnd = JumpEndAnim.LoadSynchronous();

    // 混合空间资产由编辑器首次启动时生成（BS_BeastLocomotion），运行时只加载播放，
    // 不调用 AddSample/ResampleData 等 WITH_EDITOR API，打包目标可正常编译
    LocomotionBlendSpace = LocomotionAsset.LoadSynchronous();
    if (!LocomotionBlendSpace)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("SciFiBeastCharacter: 混合空间资产加载失败：%s（请重启编辑器重新生成）"),
            *LocomotionAsset.ToSoftObjectPath().ToString());
    }
    PlayAsset(LocomotionBlendSpace, true);
}

void ASciFiBeastCharacter::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UpdateAnimation(DeltaTime);
}

void ASciFiBeastCharacter::PlayAsset(UAnimationAsset* Asset, bool bLooping)
{
    if (!Asset || CurrentAsset == Asset)
    {
        return;
    }
    CurrentAsset = Asset;
    if (USkeletalMeshComponent* SkelMesh = GetMesh())
    {
        SkelMesh->PlayAnimation(Asset, bLooping);
    }
}

void ASciFiBeastCharacter::UpdateAnimation(float DeltaTime)
{
    const bool bFalling = GetCharacterMovement()->IsFalling();

    // 落地瞬间插播一次落地动作，期间不更新混合空间
    if (bWasFalling && !bFalling && AnimJumpEnd)
    {
        LandingTimer = LandingAnimDuration;
        PlayAsset(AnimJumpEnd, false);
    }
    bWasFalling = bFalling;

    if (LandingTimer > 0.f)
    {
        LandingTimer -= DeltaTime;
        return;
    }
    if (bFalling)
    {
        PlayAsset(AnimJumpLoop, true);
        return;
    }
    if (!LocomotionBlendSpace)
    {
        return;
    }

    PlayAsset(LocomotionBlendSpace, true);

    UAnimSingleNodeInstance* SingleNode = Cast<UAnimSingleNodeInstance>(GetMesh()->GetAnimInstance());
    if (!SingleNode)
    {
        return;
    }

    const FVector Velocity = GetVelocity();
    const float Speed = FMath::Clamp(FVector(Velocity.X, Velocity.Y, 0.f).Size(), 0.f, RunSpeed);
    float Direction = 0.f;
    if (Speed > 1.f)
    {
        // 移动方向相对人物朝向（人物朝镜头）转成 -180~180 度，作为混合空间 Y 轴
        const FVector LocalVel = GetActorRotation().UnrotateVector(Velocity);
        Direction = FMath::RadiansToDegrees(FMath::Atan2(LocalVel.Y, LocalVel.X));
    }
    SingleNode->SetBlendSpacePosition(FVector(Speed, Direction, 0.f));
}
