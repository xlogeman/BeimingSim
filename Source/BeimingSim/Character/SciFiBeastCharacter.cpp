#include "SciFiBeastCharacter.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationAsset.h"
#include "Animation/BlendSpace.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "UObject/UnrealType.h"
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

    // UBlendSpace 的轴参数在 protected 区，且引擎是 MinimalAPI 不能跨模块派生，
    // 这里用反射直接改运行时实例的轴配置（不生成/依赖任何资产）
    void SetBlendAxis(UBlendSpace* BlendSpace, int32 Index, const TCHAR* Name,
        float Min, float Max, int32 GridNum, bool bWrapInput)
    {
        FArrayProperty* ArrayProp = FindFProperty<FArrayProperty>(
            UBlendSpace::StaticClass(), TEXT("BlendParameters"));
        if (!ArrayProp)
        {
            return;
        }
        FScriptArrayHelper Helper(ArrayProp, ArrayProp->ContainerPtrToValuePtr<void>(BlendSpace));
        if (!Helper.IsValidIndex(Index))
        {
            return;
        }
        FBlendParameter& Param = *reinterpret_cast<FBlendParameter*>(Helper.GetRawPtr(Index));
        Param.DisplayName = Name;
        Param.Min = Min;
        Param.Max = Max;
        Param.GridNum = GridNum;
        Param.bWrapInput = bWrapInput;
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

void ASciFiBeastCharacter::BeginPlay()
{
    Super::BeginPlay();

    PinAnimationAssets(LoadedAnims);
    AnimIdle = IdleAnim.LoadSynchronous();
    AnimWalkF = WalkForwardAnim.LoadSynchronous();
    AnimWalkB = WalkBackAnim.LoadSynchronous();
    AnimWalkL = WalkLeftAnim.LoadSynchronous();
    AnimWalkR = WalkRightAnim.LoadSynchronous();
    AnimRun = RunAnim.LoadSynchronous();
    AnimJumpLoop = JumpLoopAnim.LoadSynchronous();
    AnimJumpEnd = JumpEndAnim.LoadSynchronous();

    if (LoadedAnims.Num() == 0)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("SciFiBeastCharacter: 动画资产全部加载失败，请检查 /Game/SciFi_Beast06/Animations"));
    }
    BuildLocomotionBlendSpace();
    PlayAsset(LocomotionBlendSpace, true);
}

void ASciFiBeastCharacter::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UpdateAnimation(DeltaTime);
}

void ASciFiBeastCharacter::BuildLocomotionBlendSpace()
{
    if (!AnimIdle || !AnimWalkF || !AnimWalkB || !AnimWalkL || !AnimWalkR || !AnimRun)
    {
        UE_LOG(LogTemp, Warning, TEXT("SciFiBeastCharacter: 移动动画缺失，跳过混合空间构造"));
        return;
    }

    LocomotionBlendSpace = NewObject<UBlendSpace>(this, TEXT("BeastLocomotionBS"));
    LocomotionBlendSpace->SetSkeleton(const_cast<USkeleton*>(AnimIdle->GetSkeleton()));

    const float S = FMath::Max(WalkSpeed, 1.f);
    const float R = FMath::Max(RunSpeed, S + 1.f);
    SetBlendAxis(LocomotionBlendSpace, 0, TEXT("Speed"), 0.f, R, 8, false);
    SetBlendAxis(LocomotionBlendSpace, 1, TEXT("Direction"), -180.f, 180.f, 8, true);

    // 输入平滑：起步/停车/转向连续过渡；damping 0.7 柔和且不过冲
    for (int32 Axis = 0; Axis < 2; ++Axis)
    {
        LocomotionBlendSpace->InterpolationParam[Axis].InterpolationTime = AnimSmoothTime;
        LocomotionBlendSpace->InterpolationParam[Axis].DampingRatio = 0.7f;
    }
    LocomotionBlendSpace->AddSample(AnimIdle, FVector(0.f, 0.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimWalkF, FVector(S, 0.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimWalkB, FVector(S, 180.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimWalkB, FVector(S, -180.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimWalkL, FVector(S, -90.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimWalkR, FVector(S, 90.f, 0.f));

    // 四个斜向（左前/右前/左后/右后）：资源包没有斜向动画，
    // 在 45°/135° 两侧各放一个相邻方向的采样点，让斜向精确落在两种步态的过渡区，
    // 转向斜向时是连续的混合而不是直接跳到某个正交方向
    LocomotionBlendSpace->AddSample(AnimWalkF, FVector(S, 44.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimWalkR, FVector(S, 46.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimWalkF, FVector(S, -44.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimWalkL, FVector(S, -46.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimWalkB, FVector(S, 136.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimWalkR, FVector(S, 134.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimWalkB, FVector(S, -136.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimWalkL, FVector(S, -134.f, 0.f));

    // 包里只有一份向前 Run，四个方向都放同一序列：高速时步频一致，不会再突变回 Walk
    LocomotionBlendSpace->AddSample(AnimRun, FVector(R, 0.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimRun, FVector(R, 90.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimRun, FVector(R, -90.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimRun, FVector(R, 180.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimRun, FVector(R, -180.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimRun, FVector(R, 45.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimRun, FVector(R, -45.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimRun, FVector(R, 135.f, 0.f));
    LocomotionBlendSpace->AddSample(AnimRun, FVector(R, -135.f, 0.f));
    LocomotionBlendSpace->ValidateSampleData();
    // 关键：ValidateSampleData 只校验采样点；运行时新建的 BlendSpace 没有资源加载流程，
    // 必须显式生成三角剖分（BlendSpaceData），否则采样返回空 → 只有参考姿势的"平移"
    LocomotionBlendSpace->ResampleData();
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
