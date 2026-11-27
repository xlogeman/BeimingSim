#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BeimingCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;

/**
 * 自研第三人称行走人物。
 * 输入用传统按键绑定（BindKey + 鼠标硬件轴），不依赖 Enhanced Input 资产与
 * 模板 PlayerController——由 Switcher 生成并 Possess 后即可 WASD 移动、
 * 鼠标转视角、空格跳跃，脱离模板环境也能正常操控。
 *
 * 外观默认用项目自带的模板人物资产（SKM_Quinn_Simple + ABP_Unarmed），
 * 资产路径/网格对齐参数均可在编辑器调整；资产加载失败时保留胶囊体兜底。
 * 新增不同角色：做本类的子类蓝图（改网格/动画/速度）放到
 * DroneModelSwitcher 的 CharacterScanPath 扫描目录即可出现在菜单里。
 */
UCLASS()
class BEIMINGSIM_API ABeimingCharacter : public ACharacter
{
    GENERATED_BODY()

public:
    ABeimingCharacter();

    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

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

    /** 行走速度（cm/s） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter", meta = (ClampMin = "50.0"))
    float WalkSpeed = 400.f;

    /** 视角灵敏度（度/像素，与 FreeFlyCameraPawn 同一量纲） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeimingCharacter")
    float LookSensitivity = 1.0f;

private:
    void OnMoveForwardPressed()  { bMoveForward = true; }
    void OnMoveForwardReleased() { bMoveForward = false; }
    void OnMoveBackPressed()     { bMoveBack = true; }
    void OnMoveBackReleased()    { bMoveBack = false; }
    void OnMoveLeftPressed()     { bMoveLeft = true; }
    void OnMoveLeftReleased()    { bMoveLeft = false; }
    void OnMoveRightPressed()    { bMoveRight = true; }
    void OnMoveRightReleased()   { bMoveRight = false; }

    /** 按键状态驱动的移动（Tick 内合成方向） */
    bool bMoveForward = false;
    bool bMoveBack = false;
    bool bMoveLeft = false;
    bool bMoveRight = false;

    UPROPERTY(VisibleAnywhere, Category = "BeimingCharacter")
    USpringArmComponent* CameraBoom = nullptr;

    UPROPERTY(VisibleAnywhere, Category = "BeimingCharacter")
    UCameraComponent* FollowCamera = nullptr;
};
