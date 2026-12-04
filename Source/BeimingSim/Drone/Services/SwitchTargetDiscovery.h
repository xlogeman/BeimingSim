#pragma once

#include "CoreMinimal.h"

class AFlyingPawn;
class APawn;

/**
 * 机型/人物条目的 AssetRegistry 扫描：严格保持打包兼容（存 *_C 生成类、
 * WITH_EDITOR 才强制扫描目录、不依赖类派生数据）。
 * 只产出软引用与显示名，结果数组由调用方（Actor）以 UPROPERTY 持有。
 */
class FSwitchTargetDiscovery
{
public:
    static void DiscoverModels(const FString& ScanPath,
        const FString& DefaultPawnBlueprintPath, const FString& DefaultModelName,
        TArray<TSoftClassPtr<AFlyingPawn>>& OutClasses, TArray<FString>& OutNames);

    static void DiscoverCharacters(const FString& ScanPath,
        const FString& DefaultClassPath, const FString& DefaultDisplayName,
        const TArray<FString>& ExtraClassPaths, const TArray<FString>& ExtraDisplayNames,
        TArray<TSoftClassPtr<APawn>>& OutClasses, TArray<FString>& OutNames);

    /**
     * 从无人机 Pawn 的类推断机型下标（仅初始同步用）：先精确匹配类，再退回
     * IsChildOf 取最派生的一项。外观切换不换 Pawn 类，运行期不能靠它区分机型。
     * Pawn 为空或无法匹配时返回 -1
     */
    static int32 InferModelIndex(const AFlyingPawn* Pawn,
        const TArray<TSoftClassPtr<AFlyingPawn>>& DiscoveredClasses);
};
