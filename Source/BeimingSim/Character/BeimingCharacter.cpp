#include "BeimingCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerController.h"
#include "Core/BeimingSimPlayerController.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"

ABeimingCharacter::ABeimingCharacter()
{
    PrimaryActorTick.bCanEverTick = true;

    // 胶囊体尺寸与模板人物对齐（高约 1.8m）
    GetCapsuleComponent()->SetCapsuleSize(35.f, 96.f);

    // BEIMING patch: 开启胶囊体刚体碰撞通知——被车等物理刚体撞击时才会回调 NotifyHit
    GetCapsuleComponent()->SetNotifyRigidBodyCollision(true);

    // 朝向跟随镜头（Strafe 模式，与模板 ABP_Unarmed 的方向性动画配套）：
    // 人物朝向即控制器水平朝向，移动方向相对朝向决定播放 前/后/左/右 动画。
    // 不可打开 bOrientRotationToMovement，否则永远是前进动画、静止转身变成转圈
    bUseControllerRotationYaw = true;
    GetCharacterMovement()->bOrientRotationToMovement = false;
    GetCharacterMovement()->RotationRate = FRotator(0.f, 500.f, 0.f);
    GetCharacterMovement()->JumpZVelocity = JumpVelocity;
    GetCharacterMovement()->AirControl = AirControl;

    // 第三人称跟随相机：摇臂 + 相机（Possess 后 ViewTarget 指向本 Pawn 即生效）
    CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
    CameraBoom->SetupAttachment(RootComponent);
    CameraBoom->TargetArmLength = CameraDistance;
    CameraBoom->SetRelativeLocation(CameraOffset);
    CameraBoom->bUsePawnControlRotation = true;
    CameraBoom->bDoCollisionTest = true;

    FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
    FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
    FollowCamera->bUsePawnControlRotation = false;

    // 默认外观：项目自带模板人物资产（不存在时 BeginPlay 自动跳过，胶囊体兜底）
    MeshAsset = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(
        TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple")));
    MeshAnimClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C")));

    // 默认出拳蒙太奇：模板战斗变体自带的三段徒手攻击（左键随机播一段，编辑器内预制的 Montage 资产）
    const TCHAR* AttackPaths[] = {
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01_Montage.MM_Attack_01_Montage"),
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02_Montage.MM_Attack_02_Montage"),
        TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_03_Montage.MM_Attack_03_Montage"),
    };
    for (const TCHAR* Path : AttackPaths)
    {
        AttackMontageAssets.Add(TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(Path)));
    }
}

void ABeimingCharacter::BeginPlay()
{
    Super::BeginPlay();

    GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;

    // 外观装配：资产可选，加载失败不致命（保留胶囊体）
    if (USkeletalMeshComponent* SkelMesh = GetMesh())
    {
        SkelMesh->SetRelativeLocation(MeshOffset);
        SkelMesh->SetRelativeRotation(FRotator(0.f, MeshYaw, 0.f));
        if (USkeletalMesh* LoadedMesh = MeshAsset.LoadSynchronous())
        {
            SkelMesh->SetSkeletalMesh(Cast<USkeletalMesh>(LoadedMesh));
        }
        else if (!MeshAsset.IsNull())
        {
            UE_LOG(LogTemp, Warning, TEXT("BeimingCharacter: 网格资产加载失败：%s（保留胶囊体）"),
                *MeshAsset.ToSoftObjectPath().ToString());
        }
        if (UClass* LoadedAnim = MeshAnimClass.LoadSynchronous())
        {
            SkelMesh->SetAnimInstanceClass(LoadedAnim);
        }
        else if (!MeshAnimClass.IsNull())
        {
            UE_LOG(LogTemp, Warning, TEXT("BeimingCharacter: 动画蓝图加载失败：%s"),
                *MeshAnimClass.ToSoftObjectPath().ToString());
        }
    }

    // 预加载攻击蒙太奇（网格装配后随时可播；资产缺失只跳过该条）。
    // 无攻击能力的子类（SupportsMeleeAttack=false，如 SciFiBeast）不再白载资产
    AttackMontages.Reset();
    if (SupportsMeleeAttack())
    {
        for (const TSoftObjectPtr<UAnimMontage>& MontagePtr : AttackMontageAssets)
        {
            if (UAnimMontage* Montage = MontagePtr.LoadSynchronous())
            {
                AttackMontages.Add(Montage);
            }
            else
            {
                UE_LOG(LogTemp, Warning, TEXT("[AtkTrace] BeginPlay: 攻击蒙太奇加载失败：%s"),
                    *MontagePtr.ToSoftObjectPath().ToString());
            }
        }
    }
}

void ABeimingCharacter::CollectPrewarmAssets(TArray<TObjectPtr<USkeletalMesh>>& OutMeshes,
    TArray<TObjectPtr<UClass>>& OutAnimClasses,
    TArray<TObjectPtr<UAnimSequence>>& /*OutAnims*/,
    TArray<TObjectPtr<UBlendSpace>>& /*OutBlendSpaces*/) const
{
    // 基类外观走 TSoftObjectPtr/TSoftClassPtr 惰性加载，这里读 CDO 默认值一并加载钉住
    if (USkeletalMesh* LoadedMesh = MeshAsset.LoadSynchronous())
    {
        OutMeshes.Add(LoadedMesh);
    }
    if (UClass* AnimClass = MeshAnimClass.LoadSynchronous())
    {
        OutAnimClasses.Add(AnimClass);
    }
}

void ABeimingCharacter::OnAttackPressed()
{
    // 无攻击能力的子类直接忽略（不绑定输入，正常不会到达）
    if (!SupportsMeleeAttack())
    {
        return;
    }
    // Alt 按住期间（临时显示光标操作 UI）不响应游戏内攻击
    const ABeimingSimPlayerController* BeimingPC = Cast<ABeimingSimPlayerController>(GetController());
    if (BeimingPC && BeimingPC->IsAltHeld())
    {
        return;
    }

    // 随机播一段出拳；无蒙太奇（动画缺失/无动画蓝图）则静默忽略。
    // 播放期间移动/转向照常（走打结合），再次点击会重头播当前段
    if (AttackMontages.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("[AtkTrace] 左键收到但无蒙太奇可播（动画资产缺失或 BeginPlay 早于网格装配）"));
        return;
    }
    const float PlayedLen = PlayAnimMontage(AttackMontages[FMath::RandRange(0, AttackMontages.Num() - 1)]);
    (void)PlayedLen;
}

void ABeimingCharacter::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC)
    {
        return;
    }

    // 视角：直接读引擎累积的鼠标位移（与 FreeFlyCameraPawn 同一路径，
    // Enhanced Input 启用时也稳定可用；俯仰限位由 PlayerController 默认处理）
    // Alt 按住期间（临时显示光标操作 UI）不转视角，避免动鼠标带得镜头乱转
    float DeltaX = 0.f, DeltaY = 0.f;
    PC->GetInputMouseDelta(DeltaX, DeltaY);
    const ABeimingSimPlayerController* BeimingPC = Cast<ABeimingSimPlayerController>(PC);
    if (!BeimingPC || !BeimingPC->IsAltHeld())
    {
        AddControllerYawInput(DeltaX * LookSensitivity);
        AddControllerPitchInput(-DeltaY * LookSensitivity);
    }

    // 按键状态合成移动方向（相对控制器水平朝向），人物朝向跟随镜头，
    // 移动方向相对朝向由动画蓝图选 前/后/左/右 动画
    const FRotator YawRotation(0.f, PC->GetControlRotation().Yaw, 0.f);
    const FVector ForwardDir = YawRotation.RotateVector(FVector::ForwardVector);
    const FVector RightDir = YawRotation.RotateVector(FVector::RightVector);
    const float ForwardScale = (bMoveForward ? 1.f : 0.f) - (bMoveBack ? 1.f : 0.f);
    const float RightScale = (bMoveRight ? 1.f : 0.f) - (bMoveLeft ? 1.f : 0.f);

    // 速度：Shift 冲刺切到 RunSpeed（落到动画蓝图 Jog 区间），松开回到 WalkSpeed
    GetCharacterMovement()->MaxWalkSpeed = bSprint ? RunSpeed : WalkSpeed;

    if (ForwardScale != 0.f)
    {
        AddMovementInput(ForwardDir, ForwardScale);
    }
    if (RightScale != 0.f)
    {
        AddMovementInput(RightDir, RightScale);
    }
}

void ABeimingCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);

    // 传统按键绑定（Enhanced Input 启用时依然兼容，同 FreeFlyCameraPawn）：
    // WASD 移动 + Shift 冲刺 + 空格跳跃。注意与无人机操控共用按键——输入只发给
    // 当前 Possess 的对象，切回无人机后这里全部失效，互不干扰
    PlayerInputComponent->BindKey(EKeys::W, IE_Pressed, this, &ABeimingCharacter::OnMoveForwardPressed);
    PlayerInputComponent->BindKey(EKeys::W, IE_Released, this, &ABeimingCharacter::OnMoveForwardReleased);
    PlayerInputComponent->BindKey(EKeys::S, IE_Pressed, this, &ABeimingCharacter::OnMoveBackPressed);
    PlayerInputComponent->BindKey(EKeys::S, IE_Released, this, &ABeimingCharacter::OnMoveBackReleased);
    PlayerInputComponent->BindKey(EKeys::A, IE_Pressed, this, &ABeimingCharacter::OnMoveLeftPressed);
    PlayerInputComponent->BindKey(EKeys::A, IE_Released, this, &ABeimingCharacter::OnMoveLeftReleased);
    PlayerInputComponent->BindKey(EKeys::D, IE_Pressed, this, &ABeimingCharacter::OnMoveRightPressed);
    PlayerInputComponent->BindKey(EKeys::D, IE_Released, this, &ABeimingCharacter::OnMoveRightReleased);
    PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Pressed, this, &ABeimingCharacter::OnSprintPressed);
    PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Released, this, &ABeimingCharacter::OnSprintReleased);
    PlayerInputComponent->BindKey(EKeys::RightShift, IE_Pressed, this, &ABeimingCharacter::OnSprintPressed);
    PlayerInputComponent->BindKey(EKeys::RightShift, IE_Released, this, &ABeimingCharacter::OnSprintReleased);
    PlayerInputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ACharacter::Jump);
    PlayerInputComponent->BindKey(EKeys::SpaceBar, IE_Released, this, &ACharacter::StopJumping);
    // 左键挥拳仅在支持近战的子类绑定（SciFiBeast 等无蒙太奇角色不绑）
    if (SupportsMeleeAttack())
    {
        PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ABeimingCharacter::OnAttackPressed);
        UE_LOG(LogTemp, Log, TEXT("[AtkTrace] SetupPlayerInputComponent: 左键挥拳绑定完成（Possess 时调用，Pawn=%s）"), *GetName());
    }
}

// ===== BEIMING patch: 载具撞击布娃娃 =====
// 角色胶囊是运动学碰撞体且永远阻挡（CharacterMovement 不参与物理模拟），
// 车撞上来等于撞一堵墙。这里在高速撞击时整体切换为物理刚体（ragdoll），
// 让车的动量能把人撞飞；倒地 RagdollRecoverDelay 秒后自动恢复站立。

void ABeimingCharacter::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
                                  bool bSelfMoved, FVector HitLocation, FVector HitNormal,
                                  FVector NormalImpulse, const FHitResult& Hit)
{
    Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);

    if (bIsRagdolled || !Other || !OtherComp)
    {
        return;
    }

    // 用撞击方速度判断撞击强度（角色自身静止，NormalImpulse 对运动学接触不可靠）
    const FVector OtherVel = Other->GetVelocity();
    if (OtherVel.Size() < RagdollHitSpeed)
    {
        return;
    }

    EnterRagdoll(OtherVel.GetSafeNormal());
}

void ABeimingCharacter::EnterRagdoll(const FVector& ImpulseDir)
{
    if (bIsRagdolled)
    {
        return;
    }
    bIsRagdolled = true;

    // 掐断移动逻辑，避免运动学胶囊与布娃娃网格互相拉扯
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->DisableMovement();

    // 胶囊体退场，碰撞交给物理网格（车身可穿过倒地身体，不会被再次顶停）
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    if (USkeletalMeshComponent* SkelMesh = GetMesh())
    {
        OriginalAnimClass = SkelMesh->GetAnimClass();
        SkelMesh->SetCollisionProfileName(TEXT("Ragdoll"));
        SkelMesh->SetSimulatePhysics(true);
        SkelMesh->WakeAllRigidBodies();
        // 沿车速方向补一脚冲量（按速度变化施加，撞击越狠飞得越远）
        if (!ImpulseDir.IsNearlyZero())
        {
            SkelMesh->AddImpulse(ImpulseDir * RagdollImpulse, NAME_None, true);
        }
    }

    if (RagdollRecoverDelay > 0.f)
    {
        GetWorldTimerManager().SetTimer(RagdollRecoverTimer, this,
            &ABeimingCharacter::RecoverFromRagdoll, RagdollRecoverDelay, false);
    }
}

void ABeimingCharacter::RecoverFromRagdoll()
{
    if (!bIsRagdolled)
    {
        return;
    }
    bIsRagdolled = false;

    if (USkeletalMeshComponent* SkelMesh = GetMesh())
    {
        SkelMesh->SetSimulatePhysics(false);
        SkelMesh->SetCollisionProfileName(TEXT("CharacterMesh"));
        // 从倒地姿态拉回胶囊体内的标准位姿（BeginPlay 用的是同一组偏移/偏航参数）
        SkelMesh->AttachToComponent(GetCapsuleComponent(),
            FAttachmentTransformRules::KeepWorldTransform);
        SkelMesh->SetRelativeLocation(MeshOffset);
        SkelMesh->SetRelativeRotation(FRotator(0.f, MeshYaw, 0.f));
        if (OriginalAnimClass)
        {
            SkelMesh->SetAnimInstanceClass(OriginalAnimClass);
        }
    }

    GetCapsuleComponent()->SetCollisionProfileName(TEXT("Pawn"));
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
}

void ABeimingCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    GetWorldTimerManager().ClearTimer(RagdollRecoverTimer);
    Super::EndPlay(EndPlayReason);
}
