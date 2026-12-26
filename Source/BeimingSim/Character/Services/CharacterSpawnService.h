#pragma once

#include "CoreMinimal.h"

class AFlyingPawn;
class APawn;
class UWorld;
template <class T> class TSoftClassPtr;

/**
 * 人物 Pawn 生成服务：确保某人物条目存在常驻 Pawn（只生成一次，跨类别切换保留），
 * 出生点取无人机正下方地面偏前方（切回时目视可确认无人机位置），找不到无人机
 * 则回落 PlayerStart；多个人物沿侧向依次排开。
 * 结果数组 SpawnedCharacters 由调用方（Actor）以 UPROPERTY 持有防 GC。
 */
class FCharacterSpawnService
{
public:
    /** 生成或复用下标对应的人物 Pawn；类加载失败或下标无效时返回 nullptr */
    static APawn* EnsureCharacterPawn(UWorld* World, int32 Index,
        const TArray<TSoftClassPtr<APawn>>& CharacterClasses,
        const TArray<FString>& CharacterNames,
        TArray<TObjectPtr<APawn>>& SpawnedCharacters,
        const AFlyingPawn* DronePawn);
};
