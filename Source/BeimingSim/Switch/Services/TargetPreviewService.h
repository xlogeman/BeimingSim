#pragma once

#include "Switch/UI/ControlTargetEntryData.h"

struct FTargetPreviewService
{
    static TArray<FControlTargetEntryData> BuildEntries(const TArray<FString>& Names,
        const TMap<FString, FDroneModelInfo>* ModelInfos = nullptr);
};
