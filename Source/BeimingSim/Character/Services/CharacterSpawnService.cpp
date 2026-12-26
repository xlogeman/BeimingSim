#include "Character/Services/CharacterSpawnService.h"

// AFlyingPawn 仅用作出生点参考（取位置/朝向/忽略碰撞），需完整类型参与 AddIgnoredActor 转换
#include "Vehicles/Multirotor/FlyingPawn.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"

// 注：本文件不定义匿名命名空间辅助函数，避免 Unity Build 中与其它 cpp 同名冲突。

APawn* FCharacterSpawnService::EnsureCharacterPawn(UWorld* World, int32 Index,
    const TArray<TSoftClassPtr<APawn>>& CharacterClasses,
    const TArray<FString>& CharacterNames,
    TArray<TObjectPtr<APawn>>& SpawnedCharacters,
    const AFlyingPawn* DronePawn)
{
    if (!CharacterClasses.IsValidIndex(Index))
    {
        return nullptr;
    }
    if (IsValid(SpawnedCharacters[Index]))
    {
        return SpawnedCharacters[Index];
    }
    UClass* CharClass = CharacterClasses[Index].LoadSynchronous();
    if (!CharClass)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 人物 %s 类加载失败"),
            *CharacterNames[Index]);
        return nullptr;
    }

    // 出生点：无人机正下方地面偏前方（切回时目视可确认无人机位置）；
    // 找不到无人机则用 PlayerStart。人物 Pawn 只生成一次，跨类别切换保留
    FVector BaseLoc = FVector::ZeroVector;
    FRotator BaseRot = FRotator::ZeroRotator;
    FCollisionQueryParams TraceParams(TEXT("DroneSwitcherCharacterSpawn"), false);
    if (DronePawn)
    {
        BaseLoc = DronePawn->GetActorLocation();
        BaseRot = DronePawn->GetActorRotation();
        TraceParams.AddIgnoredActor(DronePawn);
    }
    else
    {
        for (TActorIterator<APlayerStart> It(World); It; ++It)
        {
            BaseLoc = It->GetActorLocation();
            BaseRot = It->GetActorRotation();
            break;
        }
    }
    FHitResult Hit;
    if (World->LineTraceSingleByChannel(Hit, BaseLoc + FVector(0, 0, 3000),
        BaseLoc - FVector(0, 0, 30000), ECC_Visibility, TraceParams))
    {
        BaseLoc = Hit.ImpactPoint + FVector(0, 0, 110.f);
    }
    // 无人机前方偏移 2.5m，避免压在桨叶下方；多个人物沿侧向依次排开
    BaseLoc += BaseRot.RotateVector(FVector(250.f, 0.f, 0.f));
    BaseLoc += FVector(0.f, Index * 220.f, 0.f);

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    APawn* Spawned = World->SpawnActor<APawn>(CharClass, FTransform(BaseRot, BaseLoc), Params);
    SpawnedCharacters[Index] = Spawned;
    return Spawned;
}
