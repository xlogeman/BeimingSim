#pragma once

#include "Payload/Core/PayloadTypes.h"

struct FPayloadPropertyDefinition
{
    FPayloadValue DefaultValue; // The variant also defines the required type.
    TOptional<double> Min;
    TOptional<double> Max;
    bool bWritable = true;
    FString Unit;
};

struct FPayloadActionDefinition
{
    TMap<FString, FPayloadPropertyDefinition> Parameters; // All required.
};

struct FPayloadCapabilities
{
    TMap<FString, FPayloadPropertyDefinition> Properties;
    TMap<FString, FPayloadActionDefinition> Actions;
};
