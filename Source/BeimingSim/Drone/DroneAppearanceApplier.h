#pragma once

#include "CoreMinimal.h"

class AFlyingPawn;
class UClass;
class UWorld;

/** 把机型蓝图里装配好的机身/旋翼网格原样套到当前飞行 Pawn 上；飞控/物理/API 不受影响。 */
class FDroneAppearanceApplier
{
public:
    static void Apply(AFlyingPawn* Pawn, UClass* SourceClass, UWorld* World);
};
