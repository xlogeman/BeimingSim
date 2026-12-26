#pragma once

#include "CoreMinimal.h"
#include "Drone/Types/DroneTypes.h"
#include "ControlTargetEntryData.generated.h"

class UTexture;

// 每个条目独立持有预览资源。条目下标与调用方的目标数组一致。
USTRUCT()
struct FControlTargetEntryData
{
    GENERATED_BODY()

    FString Name;
    UPROPERTY(Transient)
    TObjectPtr<UTexture> Thumbnail = nullptr;
    FText Description;
    TArray<FDroneModelParam> Params;
};
