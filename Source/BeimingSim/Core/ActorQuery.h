#pragma once

#include "CoreMinimal.h"
#include "EngineUtils.h"

/**
 * 通用 Actor 查询工具（BEIMING）：替代散落各处的
 * "for (TActorIterator<T> It(World); It; ++It) return *It;" 模板。
 */
namespace BeimingQuery
{
    /** 场景中第一个 T 类型 Actor（无则 nullptr） */
    template <typename T>
    T* FindFirstActor(UWorld* World)
    {
        for (TActorIterator<T> It(World); It; ++It)
        {
            return *It;
        }
        return nullptr;
    }
}
