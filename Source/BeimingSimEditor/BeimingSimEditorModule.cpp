// Copyright Epic Games, Inc. All Rights Reserved.

#include "BeimingSimEditorModule.h"
#include "Misc/CoreDelegates.h"
#include "SciFiBeastBlendSpaceGenerator.h"

class FBeimingSimEditorModule : public FDefaultModuleImpl
{
public:
	virtual void StartupModule() override
	{
		// 编辑器首次打开项目时生成 SciFi Beast 的混合空间资产（commandlet/Cook 时跳过，见生成器内说明）
		FCoreDelegates::GetOnPostEngineInit().AddStatic(&EnsureBeastBlendSpace);
	}
};

IMPLEMENT_MODULE(FBeimingSimEditorModule, BeimingSimEditor)
