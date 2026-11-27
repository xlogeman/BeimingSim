#pragma once

#include "CoreMinimal.h"

#if WITH_EDITOR
/** 编辑器首次打开项目时生成 SciFi Beast 的 2D 混合空间资产（commandlet/Cook 时跳过）。 */
void EnsureBeastBlendSpace();
#endif
