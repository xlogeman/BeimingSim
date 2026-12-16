#pragma once

#include "CoreMinimal.h"

class UTexture2D;

/** 背包/装备面板共享的物品格尺寸与程序生成的背包图标纹理（归属 Character 模块）。 */
namespace InventoryStyle
{
    constexpr float SlotSize = 56.f;    // 背包/装备物品格边长
    constexpr float SlotRadius = 6.f;   // 物品格圆角

    /** 生成白色背包图标纹理（进程内弱引用缓存，PIE 重启后不会因 GC 失效） */
    UTexture2D* GetBagIconTexture();
}
