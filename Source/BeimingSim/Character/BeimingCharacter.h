#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BeimingCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class USkeletalMesh;
class UAnimSequence;
class UBlendSpace;

/**
 * 自研第三人称行走人物（新角色模板基准）。
 * 输入用传统按键绑定（BindKey + 鼠标硬件轴），不依赖 Enhanced Input 资产与
 * 模板 PlayerController——由 Switcher 生成并 Possess 后即可操控。
 *
 * 操控模式为"朝向跟随镜头"（射击式 Strafe）：人物始终面向相机水平朝向，
 * 动画蓝图按"速度相对人物朝向的方向"选择 前/后/左/右 的 Walk/Jog 动画，
 * 支持 Shift 冲刺、空格跳跃。要求动画蓝图与模板 ABP_Unarmed 同一套逻辑
 * （速度 + 方向选动画）；若某角色要用"朝移动方向转身"的操控（如观众视角），
 * 需在子类里关闭 bUseControllerRotationYaw 并打开 bOrientRotationToMovement，
 * 且换用只含前进动画的动画蓝图。
 *
 * 外观默认用项目自带的模板人物资产（SKM_Quinn_Simple + ABP_Unarmed），
 * 资产路径/网格对齐参数均可在编辑器调整；资产加载失败时保留胶囊体兜底。
 *
 * 新增角色规范（参照本类做子类蓝图即可，零代码）：
 * 1. 建 BP 子类（父类 ABeimingCharacter），只改 资产路径 / 速度 / 相机距离；
 * 2. 网格骨骼须兼容 UE5 模板人形骨架（UE5_Mannequin），否则需同时替换
 *    MeshAsset + MeshAnimClass 并校准 MeshOffset/MeshYaw；
 * 3. 放入 ControlTargetSwitcher 的 CharacterScanPath 扫描目录即出现在菜单里。
 */
UCLASS()
class BEIMINGSIM_API ABeimingCharacter : public ACharacter
{
    GENERATED_BODY()

public:
    ABeimingCharacter();

    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

    /**
     * 是否支持左键近战攻击（默认 true，由 AttackMontageAssets 驱动）。
     * 无攻击能力的子类（如裸动画的 SciFiBeast）覆写为 false：
     * 不绑定左键、不预加载蒙太奇、也不打"无蒙太奇可播"警告
     */
    virtual bool SupportsMeleeAttack() const { return true; }

    /**
     * 预热钩子：把本角色的外观/动画资产同步加载后写入 Out 数组（由
     * FCharacterAssetPrewarmer 对 CDO 调用，数组经调用方 UPROPERTY 钉住防 GC）。
     * 子类覆写时先调 Super 再补自己的资产——新增角色无需改 Prewarmer
     */
    virtual void CollectPrewarmAssets(TArray<TObjectPtr<USkeletalMesh>>& OutMeshes,
        TArray<TObjectPtr<UClass>>& OutAnimClasses,
        TArray<TObjectPtr<UAnimSequence>>& OutAnims,
        TArray<TObjectPtr<UBlendSpace>>& OutBlendSpaces) const;

    // BEIMING patch: 被载具高速撞击时进入布娃娃（ragdoll），倒地一段时间后自动爬起
    virtual void NotifyHit(class UPrimitiveComponent* MyComp, class AActor* Other,
                           class UPrimitiveComponent* OtherComp, bool bSelfMoved,
                           FVector HitLocation, FVector HitNormal,
                           FVector NormalImpulse, const FHitResult& Hit) override;

    /** 网格资产（默认模板 Quinn 简化版；留空则不设置网格，保留胶囊体） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter")
    TSoftObjectPtr<USkeletalMesh> MeshAsset;

    /** 网格动画蓝图类（默认模板 ABP_Unarmed；留空则不设置动画） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter")
    TSoftClassPtr<UAnimInstance> MeshAnimClass;

    /** 网格相对位置（把骨骼根对齐到胶囊体内，模板 Quinn 惯例为 z=-97） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter")
    FVector MeshOffset = FVector(0.f, 0.f, -97.f);

    /** 网格相对偏航（骨骼朝向对齐，模板 Quinn 惯例为 -90） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter")
    float MeshYaw = -90.f;

    /** 行走速度（cm/s，对应动画蓝图 Walk 区间；按住 Shift 冲刺时切换到 RunSpeed） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter", meta = (ClampMin = "50.0"))
    float WalkSpeed = 250.f;

    /** 冲刺速度（cm/s，对应动画蓝图 Jog 区间；超出 Walk 动画上限即播放奔跑） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter", meta = (ClampMin = "50.0"))
    float RunSpeed = 700.f;

    /** 跳跃初速度（cm/s） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter", meta = (ClampMin = "100.0"))
    float JumpVelocity = 420.f;

    /** 空中操控能力（0-1，跳跃后仍可小幅移动转向） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float AirControl = 0.3f;

    /** 相机摇臂长度（cm，越长越远视） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter", meta = (ClampMin = "100.0"))
    float CameraDistance = 300.f;

    /** 相机相对胶囊体的位置偏移（cm；默认抬高+右肩，避免与人物重叠） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter")
    FVector CameraOffset = FVector(0.f, 50.f, 60.f);

    /** 视角灵敏度（度/像素，与 FreeFlyCameraPawn 同一量纲） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter")
    float LookSensitivity = 1.0f;

    /** 左键挥拳蒙太奇列表（默认模板战斗变体的三段徒手攻击；空则左键无效） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter")
    TArray<TSoftObjectPtr<UAnimMontage>> AttackMontageAssets;

    /** 触发布娃娃的撞击方速度阈值（cm/s；低于此值视为推挤，忽略） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter|HitRagdoll", meta = (ClampMin = "0.0"))
    float RagdollHitSpeed = 300.f;

    /** 布娃娃瞬间沿车速方向附加的速度变化量（cm/s，按速度变化施加，不受质量影响） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter|HitRagdoll", meta = (ClampMin = "0.0"))
    float RagdollImpulse = 600.f;

    /** 倒地后自动爬起的延迟秒数（<=0 表示保持倒地不恢复） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter|HitRagdoll", meta = (ClampMin = "0.0"))
    float RagdollRecoverDelay = 5.f;

    /** 当前是否处于布娃娃状态 */
    UPROPERTY(VisibleAnywhere, Category = "BeimingCharacter|HitRagdoll")
    bool bIsRagdolled = false;

private:
    void OnAttackPressed();

    void EnterRagdoll(const FVector& ImpulseDir);
    void RecoverFromRagdoll();

    /** 布娃娃前记录的动画蓝图类，爬起时恢复 */
    UPROPERTY(Transient)
    TSubclassOf<UAnimInstance> OriginalAnimClass;

    FTimerHandle RagdollRecoverTimer;

    /** BeginPlay 时加载好的攻击蒙太奇（与 AttackMontageAssets 一一对应，加载失败的跳过） */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UAnimMontage>> AttackMontages;

    void OnMoveForwardPressed()  { bMoveForward = true; }
    void OnMoveForwardReleased() { bMoveForward = false; }
    void OnMoveBackPressed()     { bMoveBack = true; }
    void OnMoveBackReleased()    { bMoveBack = false; }
    void OnMoveLeftPressed()     { bMoveLeft = true; }
    void OnMoveLeftReleased()    { bMoveLeft = false; }
    void OnMoveRightPressed()    { bMoveRight = true; }
    void OnMoveRightReleased()   { bMoveRight = false; }
    void OnSprintPressed()       { bSprint = true; }
    void OnSprintReleased()      { bSprint = false; }

    /** 按键状态驱动的移动（Tick 内合成方向） */
    bool bMoveForward = false;
    bool bMoveBack = false;
    bool bMoveLeft = false;
    bool bMoveRight = false;
    bool bSprint = false;

    UPROPERTY(VisibleAnywhere, Category = "BeimingCharacter")
    USpringArmComponent* CameraBoom = nullptr;

    UPROPERTY(VisibleAnywhere, Category = "BeimingCharacter")
    UCameraComponent* FollowCamera = nullptr;
};
