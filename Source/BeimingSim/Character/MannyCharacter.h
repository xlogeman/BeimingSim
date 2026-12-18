#pragma once

#include "CoreMinimal.h"
#include "Character/BeimingCharacter.h"
#include "MannyCharacter.generated.h"

/**
 * UE5 第三人称模板 Manny 外观的 C++ 人物（ABeimingCharacter 子类）。
 *
 * 与 Quinn 共用 UE5 骨架和 ABP_Unarmed 动画，仅替换骨骼网格体外观，
 * 因此只覆写 MeshAsset，无需额外偏移校准或动画资产。
 * 由 ControlTargetSwitcher 固定条目列出，Tab 人物页签即可切换并操控。
 */
UCLASS()
class BEIMINGSIM_API AMannyCharacter : public ABeimingCharacter
{
    GENERATED_BODY()

public:
    AMannyCharacter();
};
