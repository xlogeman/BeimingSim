#include "Character/Services/CharacterAssetPrewarmer.h"

#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"

#include "Character/BeimingCharacter.h"
#include "Character/SciFiBeastCharacter.h"

void FCharacterAssetPrewarmer::Prewarm(const TArray<TSoftClassPtr<APawn>>& CharacterClasses,
    TArray<TObjectPtr<UClass>>& OutClasses,
    TArray<TObjectPtr<USkeletalMesh>>& OutMeshes,
    TArray<TObjectPtr<UClass>>& OutAnimClasses,
    TArray<TObjectPtr<UAnimSequence>>& OutAnims,
    TArray<TObjectPtr<UBlendSpace>>& OutBlendSpaces)
{
    // 预热人物资产并钉住，防首次切换卡顿：缩略图阶段虽然加载过全部人物类，
    // 但临时实例销毁后无人引用，GC 会把蓝图类及其网格/动画整链回收——首次
    // 切人物时游戏线程整链同步重载，卡顿可达数秒，足以令地面站全体 RPC
    // 同时超时断连（GCS 云台随之误复位，表现为云台画面突变）。
    OutClasses.Reset();
    OutMeshes.Reset();
    OutAnimClasses.Reset();
    OutAnims.Reset();
    OutBlendSpaces.Reset();
    for (const TSoftClassPtr<APawn>& ClassRef : CharacterClasses)
    {
        UClass* Loaded = ClassRef.LoadSynchronous();
        if (!Loaded)
        {
            continue;
        }
        OutClasses.Add(Loaded);
        // C++ 默认人物的外观走 TSoftObjectPtr/TSoftClassPtr 惰性加载，
        // 这里读 CDO 默认值一并加载钉住
        if (ABeimingCharacter* CDO = Cast<ABeimingCharacter>(Loaded->GetDefaultObject()))
        {
            if (USkeletalMesh* Mesh = CDO->MeshAsset.LoadSynchronous())
            {
                OutMeshes.Add(Mesh);
            }
            if (UClass* AnimClass = CDO->MeshAnimClass.LoadSynchronous())
            {
                OutAnimClasses.Add(AnimClass);
            }
        }
        // 无 AnimBP 的裸动画角色（SciFi Beast）：动画序列由 C++ 状态机播放，
        // 同样需要钉住，否则缩略图阶段的临时实例销毁后首切会卡顿
        if (ASciFiBeastCharacter* BeastCDO = Cast<ASciFiBeastCharacter>(Loaded->GetDefaultObject()))
        {
            BeastCDO->PinAnimationAssets(OutAnims);
            if (UBlendSpace* BlendSpace = BeastCDO->LocomotionAsset.LoadSynchronous())
            {
                OutBlendSpaces.Add(BlendSpace);
            }
        }
    }
}
