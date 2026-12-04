#pragma once

#include "CoreMinimal.h"

class AActor;
class UTexture;
class UWorld;
template <class T> class TSoftClassPtr;

/**
 * 缩略图生命周期服务：机型/人物条目 3D 预览缩略图的"临时实例"两段纯操作。
 * 时间片编排（延迟一拍再拍）与菜单刷新由 AControlTargetSwitcher 负责
 * （临时实例与结果缩略图数组作为 UPROPERTY 留在 Actor 上防 GC），本服务只搬函数体。
 */
namespace FThumbnailLifecycle
{
    /**
     * 阶段 1：为每个类生成临时实例（远离场景的高空 (0,0,5000)），等一拍再拍，
     * 避免同帧生成+拍照时网格渲染代理尚未就绪拍到黑图。
     * 类加载失败时对应位置存 nullptr（拍照阶段按 nullptr 跳过）。
     */
    template <typename T>
    void SpawnTempInstances(UWorld* World, const TArray<TSoftClassPtr<T>>& Classes,
        TArray<TObjectPtr<AActor>>& OutTemp)
    {
        OutTemp.Reset();
        const FVector SpawnLoc(0.0, 0.0, 5000.0);
        for (int32 i = 0; i < Classes.Num(); ++i)
        {
            AActor* Source = nullptr;
            UClass* TargetClass = Classes[i].LoadSynchronous();
            if (TargetClass)
            {
                FActorSpawnParameters Params;
                Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                Params.ObjectFlags |= RF_Transient;
                Source = World->SpawnActor<AActor>(TargetClass, FTransform(SpawnLoc), Params);
            }
            OutTemp.Add(Source);
        }
    }

    /**
     * 阶段 2：逐个拍照、销毁临时实例。OutThumbs 先清空再按入参下标一一填充
     * （实例为空或拍照失败的条目为 nullptr）。
     */
    void CaptureAndDestroyAll(const TArray<TObjectPtr<AActor>>& TempInstances,
        TArray<TObjectPtr<UTexture>>& OutThumbs);
}
