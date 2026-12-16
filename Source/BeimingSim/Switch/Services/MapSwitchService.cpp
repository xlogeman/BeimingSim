#include "Switch/Services/MapSwitchService.h"

#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"

bool UMapSwitchService::RequestSwitch(int32 Index)
{
    if (!MapPackageNames.IsValidIndex(Index))
    {
        return false;
    }
    // 上一次切换还在异步进行中：只提示，不叠加新请求（卸载→加载两阶段间状态不完整）
    if (bMapSwitchInProgress)
    {
        ShowScreenMessage(this, 110, 2.f, FColor::Yellow, TEXT("正在切换地图，请稍候……"));
        return false;
    }
    // 已在该地图：仅重新高亮，不重复切换
    if (Index == GetCurrentMapIndex())
    {
        if (HighlightMap)
        {
            HighlightMap(Index);
        }
        return false;
    }

    UWorld* World = WorldPtr.Get();
    const FString& Target = MapPackageNames[Index];
    if (!World || !UGameplayStatics::GetStreamingLevel(World, FName(*Target)))
    {
        UE_LOG(LogTemp, Error,
            TEXT("ControlSwitcher: 子关卡 %s 未挂到主关卡的流送列表，无法切换（在主关卡\"关卡\"窗口添加并保存）"),
            *Target);
        ShowScreenMessage(this, 110, 5.f, FColor::Red,
            TEXT("该地图未挂到主关卡流送列表，详见日志"));
        return false;
    }

    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 切换地图 %s"), *Target);
    ShowScreenMessage(this, 110, 30.f, FColor::Yellow, TEXT("正在加载地图，请稍候……"));
    bMapSwitchInProgress = true;
    PendingMapIndex = Index;

    // 先异步卸载当前子关卡（若有），完成回调里再加载目标子关卡；
    // 卸载与加载分开走，避免两者瞬时并存造成的大内存峰值。
    // 流送子关卡切换：主关卡（SimMode/飞机/人物/车辆/API 服务）全程不动，
    // 只卸载当前子关卡、加载目标子关卡，因此无需 stopApiServer——世界不销毁，
    // AirSim 延迟截图回调（OnEndDraw/渲染命令）依然指向有效对象，没有崩溃风险
    const FString LoadedName = FindLoadedMapPackageName();
    if (!LoadedName.IsEmpty())
    {
        FLatentActionInfo UnloadAction(0, FMath::Rand(), TEXT("OnMapSublevelUnloaded"), this);
        UGameplayStatics::UnloadStreamLevel(World, FName(*LoadedName), UnloadAction, false);
    }
    else
    {
        LoadPendingMap();
    }
    return true;
}

int32 UMapSwitchService::GetCurrentMapIndex() const
{
    // 优先用切换成功后的跟踪值（卸载旧子关卡期间 FindLoadedMapPackageName 会返回空，
    // 不能只依赖扫描）；初始未切换时回退扫描已加载子关卡（主关卡默认挂载的地图）
    const int32 Tracked = MapPackageNames.IndexOfByKey(CurrentMapPackageName);
    if (Tracked != INDEX_NONE)
    {
        return Tracked;
    }
    const FString LoadedName = FindLoadedMapPackageName();
    return LoadedName.IsEmpty() ? INDEX_NONE : MapPackageNames.IndexOfByKey(LoadedName);
}

FString UMapSwitchService::FindLoadedMapPackageName() const
{
    UWorld* World = WorldPtr.Get();
    if (!World)
    {
        return FString();
    }
    for (const FString& PackageName : MapPackageNames)
    {
        if (const ULevelStreaming* Level = UGameplayStatics::GetStreamingLevel(World, FName(*PackageName)))
        {
            if (Level->IsLevelLoaded())
            {
                return PackageName;
            }
        }
    }
    return FString();
}

void UMapSwitchService::LoadPendingMap()
{
    UWorld* World = WorldPtr.Get();
    if (!World || !MapPackageNames.IsValidIndex(PendingMapIndex))
    {
        bMapSwitchInProgress = false;
        PendingMapIndex = INDEX_NONE;
        return;
    }
    const FString& Target = MapPackageNames[PendingMapIndex];
    if (!UGameplayStatics::GetStreamingLevel(World, FName(*Target)))
    {
        UE_LOG(LogTemp, Error, TEXT("ControlSwitcher: 加载失败，子关卡 %s 不在主关卡流送列表"), *Target);
        ShowScreenMessage(this, 110, 5.f, FColor::Red, TEXT("地图加载失败，详见日志"));
        bMapSwitchInProgress = false;
        PendingMapIndex = INDEX_NONE;
        return;
    }
    FLatentActionInfo LoadAction(0, FMath::Rand(), TEXT("OnMapSublevelLoaded"), this);
    UGameplayStatics::LoadStreamLevel(World, FName(*Target), true, false, LoadAction);
}

void UMapSwitchService::OnMapSublevelUnloaded(int32 /*Linkage*/, float /*Unused*/)
{
    // 旧子关卡已卸载干净，继续加载目标子关卡
    LoadPendingMap();
}

void UMapSwitchService::OnMapSublevelLoaded(int32 /*Linkage*/, float /*Unused*/)
{
    if (MapPackageNames.IsValidIndex(PendingMapIndex))
    {
        CurrentMapPackageName = MapPackageNames[PendingMapIndex];
        UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 地图 %s 加载完成"), *CurrentMapPackageName);
        ShowScreenMessage(this, 110, 3.f, FColor::Green,
            FString::Printf(TEXT("地图 %s 加载完成"), *MapDisplayNames[PendingMapIndex]));
        if (HighlightMap)
        {
            HighlightMap(PendingMapIndex);
        }
        // 新地形高度与旧图无关：把载具复位回出生点，避免悬空/埋地
        if (bResetVehiclesOnSwitch && ResetVehicles)
        {
            ResetVehicles();
        }
    }
    bMapSwitchInProgress = false;
    PendingMapIndex = INDEX_NONE;
}

void UMapSwitchService::Init(UWorld* InWorld, const TArray<FString>& InPackageNames,
    const TArray<FString>& InDisplayNames, bool bInResetVehiclesOnSwitch,
    TFunction<void(int32)> InHighlightMap, TFunction<void()> InResetVehicles)
{
    WorldPtr = InWorld;
    MapPackageNames = InPackageNames;
    MapDisplayNames = InDisplayNames;
    bResetVehiclesOnSwitch = bInResetVehiclesOnSwitch;
    HighlightMap = MoveTemp(InHighlightMap);
    ResetVehicles = MoveTemp(InResetVehicles);
}

void UMapSwitchService::ShowScreenMessage(const UObject* Context, int32 KeyOffset, float Duration,
    const FColor& Color, const FString& Message)
{
    if (GEngine && Context)
    {
        GEngine->AddOnScreenDebugMessage((uint64)Context->GetUniqueID() + KeyOffset, Duration, Color, Message);
    }
}
