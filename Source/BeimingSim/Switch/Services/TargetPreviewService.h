#pragma once

#include "CoreMinimal.h"

class UControlTargetSwitchWidget;
class UMapSwitchService;
class UTexture;

struct FTargetPreviewService
{
    // 背包复用人物预览，调用方用 UPROPERTY 持有输出数组。
    static void Apply(UControlTargetSwitchWidget* MenuWidget,
        const TArray<FString>& DisplayNames, const TArray<FString>& CharacterNames,
        const FString& VehicleDisplayName, const UMapSwitchService* MapService,
        TArray<TObjectPtr<UTexture>>& CharacterThumbnails);
};
