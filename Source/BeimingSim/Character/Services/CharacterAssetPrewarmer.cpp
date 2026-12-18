#include "Character/Services/CharacterAssetPrewarmer.h"

#include "Engine/SkeletalMesh.h"

#include "Character/BeimingCharacter.h"

void FCharacterAssetPrewarmer::Prewarm(const TArray<TSoftClassPtr<APawn>>& CharacterClasses,
    TArray<TObjectPtr<UClass>>& OutClasses,
    TArray<TObjectPtr<USkeletalMesh>>& OutMeshes,
    TArray<TObjectPtr<UClass>>& OutAnimClasses)
{
    // 预热人物资产并钉住，防首次切换卡顿：缩略图阶段虽然加载过全部人物类，
    // 但临时实例销毁后无人引用，GC 会把蓝图类及其网格/动画整链回收——首次
    // 切人物时游戏线程整链同步重载，卡顿可达数秒，足以令地面站全体 RPC
    // 同时超时断连（GCS 云台随之误复位，表现为云台画面突变）。
    OutClasses.Reset();
    OutMeshes.Reset();
    OutAnimClasses.Reset();
    for (const TSoftClassPtr<APawn>& ClassRef : CharacterClasses)
    {
        UClass* Loaded = ClassRef.LoadSynchronous();
        if (!Loaded)
        {
            continue;
        }
        OutClasses.Add(Loaded);
        // 资产上报由各角色子类通过 CollectPrewarmAssets 虚函数完成
        //（基类钉住外观，需要额外资产的子类补充自己的资产）——
        // 新增角色不再需要改本文件
        if (const ABeimingCharacter* CDO = Cast<ABeimingCharacter>(Loaded->GetDefaultObject()))
        {
            CDO->CollectPrewarmAssets(OutMeshes, OutAnimClasses);
        }
    }
}
