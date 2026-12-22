// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

#include "AirSim.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Modules/ModuleInterface.h"
#include "Beiming/BeimingRpc.h" // BEIMING patch: 自有协议绑定收拢入口

class FAirSim : public IModuleInterface
{
    virtual void StartupModule() override;
    virtual void ShutdownModule() override;
};

IMPLEMENT_MODULE(FAirSim, AirSim)

void FAirSim::StartupModule()
{
    //plugin startup
    UE_LOG(LogTemp, Log, TEXT("StartupModule: AirSim plugin"));
    // BEIMING patch: 注册自有协议绑定器（在任何 RPC server 构造之前装入，
    // 见 Beiming/BeimingRpc.cpp——绑定收拢后上游 RpcLibServerBase 只留一行分发）
    BeimingRpc::RegisterRpcBinder();
}

void FAirSim::ShutdownModule()
{
    //plugin shutdown
}