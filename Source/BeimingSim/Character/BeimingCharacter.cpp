#include "BeimingCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerController.h"

ABeimingCharacter::ABeimingCharacter()
{
    PrimaryActorTick.bCanEverTick = true;

    // 胶囊体尺寸与模板人物对齐（高约 1.8m）
    GetCapsuleComponent()->SetCapsuleSize(35.f, 96.f);

    // 面向移动方向（第三人称惯例），转向由控制器鼠标驱动
    // （bUseControllerRotationYaw 引擎默认即 false，无需显式置位）
    GetCharacterMovement()->bOrientRotationToMovement = true;
    GetCharacterMovement()->RotationRate = FRotator(0.f, 500.f, 0.f);
    GetCharacterMovement()->JumpZVelocity = 420.f;
    GetCharacterMovement()->AirControl = 0.2f;

    // 第三人称跟随相机：摇臂 + 相机（Possess 后 ViewTarget 指向本 Pawn 即生效）
    CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
    CameraBoom->SetupAttachment(RootComponent);
    CameraBoom->TargetArmLength = 300.f;
    CameraBoom->SetRelativeLocation(FVector(0.f, 50.f, 60.f));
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
    float DeltaX = 0.f, DeltaY = 0.f;
    PC->GetInputMouseDelta(DeltaX, DeltaY);
    AddControllerYawInput(DeltaX * LookSensitivity);
    AddControllerPitchInput(-DeltaY * LookSensitivity);

    // 按键状态合成移动方向（相对控制器水平朝向），人物朝移动方向转身
    const FRotator YawRotation(0.f, PC->GetControlRotation().Yaw, 0.f);
    const FVector ForwardDir = YawRotation.RotateVector(FVector::ForwardVector);
    const FVector RightDir = YawRotation.RotateVector(FVector::RightVector);
    const float ForwardScale = (bMoveForward ? 1.f : 0.f) - (bMoveBack ? 1.f : 0.f);
    const float RightScale = (bMoveRight ? 1.f : 0.f) - (bMoveLeft ? 1.f : 0.f);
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
    // WASD 移动 + 空格跳跃。注意与无人机操控共用按键——输入只发给当前
    // Possess 的对象，切回无人机后这里全部失效，互不干扰
    PlayerInputComponent->BindKey(EKeys::W, IE_Pressed, this, &ABeimingCharacter::OnMoveForwardPressed);
    PlayerInputComponent->BindKey(EKeys::W, IE_Released, this, &ABeimingCharacter::OnMoveForwardReleased);
    PlayerInputComponent->BindKey(EKeys::S, IE_Pressed, this, &ABeimingCharacter::OnMoveBackPressed);
    PlayerInputComponent->BindKey(EKeys::S, IE_Released, this, &ABeimingCharacter::OnMoveBackReleased);
    PlayerInputComponent->BindKey(EKeys::A, IE_Pressed, this, &ABeimingCharacter::OnMoveLeftPressed);
    PlayerInputComponent->BindKey(EKeys::A, IE_Released, this, &ABeimingCharacter::OnMoveLeftReleased);
    PlayerInputComponent->BindKey(EKeys::D, IE_Pressed, this, &ABeimingCharacter::OnMoveRightPressed);
    PlayerInputComponent->BindKey(EKeys::D, IE_Released, this, &ABeimingCharacter::OnMoveRightReleased);
    PlayerInputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ACharacter::Jump);
    PlayerInputComponent->BindKey(EKeys::SpaceBar, IE_Released, this, &ACharacter::StopJumping);
}
