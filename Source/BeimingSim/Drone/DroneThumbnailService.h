#pragma once

#include "CoreMinimal.h"

class AActor;
class UTextureRenderTarget2D;

/** 把临时生成的机型/人物实例拍成 256×256 预览图（深色背景、只渲染该 Actor）。 */
class FDroneThumbnailService
{
public:
    static UTextureRenderTarget2D* CaptureThumbnail(AActor* Source);
};
