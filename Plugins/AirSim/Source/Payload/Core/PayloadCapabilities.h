#pragma once

#include "Payload/Core/PayloadTypes.h"

struct FPayloadPropertyDefinition
{
    FPayloadValue DefaultValue; // 变体本身即声明了必填的类型。
    TOptional<double> Min;
    TOptional<double> Max;
    bool bWritable = true;
    FString Unit;
};

struct FPayloadActionDefinition
{
    TMap<FString, FPayloadPropertyDefinition> Parameters; // 参数全部必填。
};

struct FPayloadCapabilities
{
    TMap<FString, FPayloadPropertyDefinition> Properties;
    TMap<FString, FPayloadActionDefinition> Actions;
};
