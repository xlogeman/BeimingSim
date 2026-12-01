#include "BeimingCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerController.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"

ABeimingCharacter::ABeimingCharacter()
{
    PrimaryActorTick.bCanEverTick = true;

    // 胶囊体尺寸与模板人物对齐（高约 1.8m）
    GetCapsuleComponent()->SetCapsuleSize(35.f, 96.f);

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

    // 预加载攻击蒙太奇（网格装配后随时可播；资产缺失只跳过该条）
    AttackMontages.Reset();
    for (const TSoftObjectPtr<UAnimMontage>& MontagePtr : AttackMontageAssets)
    {
        if (UAnimMontage* Montage = MontagePtr.LoadSynchronous())
        {
            UE_LOG(LogTemp, Log, TEXT("[AtkTrace] BeginPlay: 攻击蒙太奇 %s 长度 %.2f 秒"),
                *Montage->GetName(), Montage->GetPlayLength());
            AttackMontages.Add(Montage);
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("[AtkTrace] BeginPlay: 攻击蒙太奇加载失败：%s"),
                *MontagePtr.ToSoftObjectPath().ToString());
        }
    }
    UE_LOG(LogTemp, Log, TEXT("[AtkTrace] BeginPlay: 攻击蒙太奇加载完成，共 %d 段（AttackMontageAssets %d 条）"),
        AttackMontages.Num(), AttackMontageAssets.Num());
}

void ABeimingCharacter::OnAttackPressed()
{
    UE_LOG(LogTemp, Log, TEXT("[AtkTrace] 左键按下事件已到达角色 OnAttackPressed（蒙太奇数=%d，动画实例=%s）"),
        AttackMontages.Num(),
        GetMesh() && GetMesh()->GetAnimInstance() ? *GetMesh()->GetAnimInstance()->GetClass()->GetName() : TEXT("无"));

    // 随机播一段出拳；无蒙太奇（动画缺失/无动画蓝图）则静默忽略。
    // 播放期间移动/转向照常（走打结合），再次点击会重头播当前段
    if (AttackMontages.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("[AtkTrace] 左键收到但无蒙太奇可播（动画资产缺失或 BeginPlay 早于网格装配）"));
        return;
    }
    const float PlayedLen = PlayAnimMontage(AttackMontages[FMath::RandRange(0, AttackMontages.Num() - 1)]);
    UE_LOG(LogTemp, Log, TEXT("[AtkTrace] PlayAnimMontage 返回时长 %.2f 秒（<=0 表示动画蓝图无对应 Slot 或播放失败）"), PlayedLen);
}

void ABeimingCharacter::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    // 诊断：攻击蒙太奇播放期间，每 0.2 秒打印一次各蒙太奇的位置/播放状态
    if (UAnimInstance* AnimInst = GetMesh()->GetAnimInstance())
    {
        bool bAnyActive = false;
        for (UAnimMontage* Mont : AttackMontages)
        {
            if (!AnimInst->Montage_IsPlaying(Mont))
            {
                continue;
            }
            bAnyActive = true;
            MontDebugAccum += DeltaTime;
            if (MontDebugAccum >= 0.2f)
            {
                MontDebugAccum = 0.f;
                const FAnimMontageInstance* MontInst = AnimInst->GetActiveMontageInstance();
                UE_LOG(LogTemp, Log, TEXT("[AtkTrace] 蒙太奇播放中: %s 位置 %.2f SlotActive(%s)=%d 实例权重 %.2f"),
                    *Mont->GetName(), AnimInst->Montage_GetPosition(Mont),
                    *AttackSlotName.ToString(),
                    AnimInst->IsSlotActive(AttackSlotName) ? 1 : 0,
                    MontInst ? MontInst->GetWeight() : -1.f);
            }
        }
        if (!bAnyActive)
        {
            MontDebugAccum = 0.1f; // 保证攻击结束瞬间能重新开始计时
        }
    }

    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC)
    {
        return;
    }

    // 视角：直接读引擎累积的鼠标位移（与 FreeFlyCameraPawn 同一路径，
    // Enhanced Input 启用时也稳定可用；俯仰限位由 PlayerController 默认处理）
    float DeltaX = 0.f, DeltaY = 0.f;
    PC->GetInputMouseDelta(DeltaX, DeltaY);
    AddControllerYawInput(DeltaX * LookSensitivity);
    AddControllerPitchInput(-DeltaY * LookSensitivity);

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
    PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ABeimingCharacter::OnAttackPressed);
    UE_LOG(LogTemp, Log, TEXT("[AtkTrace] SetupPlayerInputComponent: 左键挥拳绑定完成（Possess 时调用，Pawn=%s）"), *GetName());
}
