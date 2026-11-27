#pragma once

#include "CoreMinimal.h"

class APawn;
class UClass;
class USkeletalMesh;
class UAnimSequence;
class UBlendSpace;

/**
 * 人物资产预热：同步加载全部人物类并输出硬引用数组，防 GC 后首次切换整链重载
 * （卡顿可达数秒，足以令地面站 RPC 全体超时）。输出数组由 Actor 以 UPROPERTY 持有钉住。
 */
class FCharacterAssetPrewarmer
{
public:
    static void Prewarm(const TArray<TSoftClassPtr<APawn>>& CharacterClasses,
        TArray<TObjectPtr<UClass>>& OutClasses,
        TArray<TObjectPtr<USkeletalMesh>>& OutMeshes,
        TArray<TObjectPtr<UClass>>& OutAnimClasses,
        TArray<TObjectPtr<UAnimSequence>>& OutAnims,
        TArray<TObjectPtr<UBlendSpace>>& OutBlendSpaces);
};
