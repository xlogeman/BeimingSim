#include "Drone/Services/DroneThumbnailService.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"

UTextureRenderTarget2D* FDroneThumbnailService::CaptureThumbnail(AActor* Source)
{
    if (!Source)
    {
        return nullptr;
    }

    UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
    RT->ClearColor = FLinearColor(0.02f, 0.03f, 0.06f, 1.f);
    RT->InitAutoFormat(256, 256);
    RT->UpdateResourceImmediate(true);

    USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>(Source);
    Capture->TextureTarget = RT;
    // 根据包围盒自适应取景距离（系数越小模型在预览图中越大），约 3/4 俯视角度
    const FBox Bounds = Source->GetComponentsBoundingBox();
    const float Radius = FMath::Max3(Bounds.GetExtent().X, Bounds.GetExtent().Y, Bounds.GetExtent().Z);
    const float Dist = FMath::Clamp(Radius * 2.2f, 60.f, 400.f);
    const FVector Center = Bounds.GetCenter();
    const FVector Offset = FVector(-0.7f, -0.6f, 0.45f).GetSafeNormal() * Dist;
    Capture->SetWorldLocationAndRotation(Center + Offset, (-Offset).Rotation());
    Capture->FOVAngle = 60.f;
    Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
    Capture->bCaptureEveryFrame = false;
    Capture->bCaptureOnMovement = false;
    Capture->bAlwaysPersistRenderingState = true;
    // 只渲染该机型实例，背景为 ClearColor，得到干净的预览图
    Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Capture->ShowOnlyActors.Add(Source);
    Capture->RegisterComponent();
    Capture->CaptureScene();

    return RT;
}
