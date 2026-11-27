// Copyright Epic Games, Inc. All Rights Reserved.

#include "BeimingSim.h"
#include "Modules/ModuleManager.h"

#if WITH_EDITOR
#include "Misc/CoreDelegates.h"
#include "Editor/SciFiBeastBlendSpaceGenerator.h"
#endif

class FBeimingSimModule : public FDefaultGameModuleImpl
{
public:
#if WITH_EDITOR
    virtual void StartupModule() override
    {
        FCoreDelegates::GetOnPostEngineInit().AddStatic(&EnsureBeastBlendSpace);
    }
#endif
};

IMPLEMENT_PRIMARY_GAME_MODULE(FBeimingSimModule, BeimingSim, "BeimingSim");
