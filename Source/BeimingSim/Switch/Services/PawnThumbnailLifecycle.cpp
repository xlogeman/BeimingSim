#include "Switch/Services/PawnThumbnailLifecycle.h"

#include "Switch/Services/PawnThumbnailService.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

// 注：本文件不定义匿名命名空间辅助函数，避免 Unity Build 中与其它 cpp 同名冲突。

void FThumbnailLifecycle::CaptureAndDestroyAll(const TArray<TObjectPtr<AActor>>& TempInstances,
    TArray<TObjectPtr<UTexture>>& OutThumbs)
{
    OutThumbs.Reset();
    for (const TObjectPtr<AActor>& Temp : TempInstances)
    {
        UTextureRenderTarget2D* Thumb = nullptr;
        if (Temp)
        {
            Thumb = FPawnThumbnailService::CaptureThumbnail(Temp.Get());
            Temp->Destroy();
        }
        OutThumbs.Add(Thumb);
    }
}
