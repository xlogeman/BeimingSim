#pragma once

#include "CoreMinimal.h"

class UTexture2D;

/** 机型选择面板与行控件共享的配色/尺寸，以及程序生成的齿轮图标纹理。 */
namespace ControlSwitchStyle
{
    const FLinearColor EntryBg(0.10f, 0.12f, 0.18f, 0.75f);
    const FLinearColor EntryHoverBg(0.16f, 0.21f, 0.31f, 0.90f);
    const FLinearColor EntryPressBg(0.21f, 0.28f, 0.41f, 0.95f);
    // 与快照 RT 的 ClearColor 完全一致且不透明，避免方块内出现深浅不一的边界
    const FLinearColor ThumbBg(0.02f, 0.03f, 0.06f, 1.f);
    // 预览截图缺失时的占位底色（深灰，替代默认白色空块）
    const FLinearColor ThumbPlaceholder(0.22f, 0.24f, 0.29f, 1.f);
    const FLinearColor TooltipBg(0.05f, 0.06f, 0.11f, 0.97f);
    // 齿轮按钮专属配色：比条目卡片底色更深一档 + 细描边，与卡片明显区分
    const FLinearColor GearBtnBg(0.02f, 0.03f, 0.06f, 0.95f);
    const FLinearColor GearBtnHoverBg(0.09f, 0.12f, 0.20f, 0.95f);
    const FLinearColor GearBtnPressBg(0.01f, 0.02f, 0.04f, 0.95f);
    const FLinearColor GearBtnOutline(0.28f, 0.34f, 0.46f, 0.60f);

    constexpr float EntryRadius = 8.f;
    constexpr float TooltipRadius = 10.f;
    constexpr float GearIconDisplaySize = 22.f; // 齿轮按钮内图标显示尺寸
    constexpr float GearButtonPad = 10.f;       // 齿轮按钮四边内边距（图标 22 + 边距 10*2 = 42px 方形按钮）
    constexpr float SlotSize = 56.f;            // 背包/装备物品格边长
    constexpr float SlotRadius = 6.f;           // 物品格圆角
    const FVector2D ThumbSize(80.f, 80.f);
    const FVector2D TooltipImageSize(220.f, 220.f);
    constexpr float TooltipTextWidth = 240.f;

    /** 生成白色齿轮图标纹理（进程内弱引用缓存，PIE 重启后不会因 GC 失效） */
    UTexture2D* GetGearIconTexture();

    /** 生成白色背包图标纹理（缓存策略同齿轮图标） */
    UTexture2D* GetBagIconTexture();
}
