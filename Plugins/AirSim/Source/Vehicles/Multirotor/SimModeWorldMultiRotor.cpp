// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

#include "SimModeWorldMultiRotor.h"
#include "UObject/ConstructorHelpers.h"
#include "Logging/MessageLog.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

#include "AirBlueprintLib.h"
#include "vehicles/multirotor/api/MultirotorApiBase.hpp"
#include "MultirotorPawnSimApi.h"
// BEIMING patch: 混合载具支持 —— 多旋翼 SimMode 下同时运行 PhysXCar 车
#include "Vehicles/Car/CarPawn.h"
#include "Vehicles/Car/CarPawnSimApi.h"
#include "SimMode/BeimingCombinedRpcLibServer.h"
#include "physics/PhysicsBody.hpp"
#include "common/ClockFactory.hpp"
#include <memory>
#include "vehicles/multirotor/api/MultirotorRpcLibServer.hpp"
#include "common/SteppableClock.hpp"

void ASimModeWorldMultiRotor::BeginPlay()
{
    Super::BeginPlay();

    //let base class setup physics world
    initializeForPlay();
}

void ASimModeWorldMultiRotor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    //stop physics thread before we dismantle
    stopAsyncUpdator();

    Super::EndPlay(EndPlayReason);
}

void ASimModeWorldMultiRotor::setupClockSpeed()
{
    typedef msr::airlib::ClockFactory ClockFactory;

    float clock_speed = getSettings().clock_speed;

    //setup clock in ClockFactory
    std::string clock_type = getSettings().clock_type;

    if (clock_type == "ScalableClock") {
        //scalable clock returns interval same as wall clock but multiplied by a scale factor
        ClockFactory::get(std::make_shared<msr::airlib::ScalableClock>(clock_speed == 1 ? 1 : 1 / clock_speed));
    }
    else if (clock_type == "SteppableClock") {
        //steppable clock returns interval that is a constant number irrespective of wall clock
        //we can either multiply this fixed interval by scale factor to speed up/down the clock
        //but that would cause vehicles like quadrotors to become unstable
        //so alternative we use here is instead to scale control loop frequency. The downside is that
        //depending on compute power available, we will max out control loop frequency and therefore can no longer
        //get increase in clock speed

        //Approach 1: scale clock period, no longer used now due to quadrotor instability
        //ClockFactory::get(std::make_shared<msr::airlib::SteppableClock>(
        //static_cast<msr::airlib::TTimeDelta>(getPhysicsLoopPeriod() * 1E-9 * clock_speed)));

        //Approach 2: scale control loop frequency if clock is speeded up
        if (clock_speed >= 1) {
            ClockFactory::get(std::make_shared<msr::airlib::SteppableClock>(
                static_cast<msr::airlib::TTimeDelta>(getPhysicsLoopPeriod() * 1E-9))); //no clock_speed multiplier

            setPhysicsLoopPeriod(getPhysicsLoopPeriod() / static_cast<long long>(clock_speed));
        }
        else {
            //for slowing down, this don't generate instability
            ClockFactory::get(std::make_shared<msr::airlib::SteppableClock>(
                static_cast<msr::airlib::TTimeDelta>(getPhysicsLoopPeriod() * 1E-9 * clock_speed)));
        }
    }
    else
        throw std::invalid_argument(common_utils::Utils::stringf(
            "clock_type %s is not recognized", clock_type.c_str()));
}

//-------------------------------- overrides -----------------------------------------------//

std::unique_ptr<msr::airlib::ApiServerBase> ASimModeWorldMultiRotor::createApiServer() const
{
#ifdef AIRLIB_NO_RPC
    return ASimModeBase::createApiServer();
#else
    // BEIMING patch: 混合载具 —— 用合并 server，同一端口同时暴露多旋翼与车辆 API
    return std::unique_ptr<msr::airlib::ApiServerBase>(new msr::airlib::BeimingCombinedRpcLibServer(
        getApiProvider(), getSettings().api_server_address, getSettings().api_port));
#endif
}

void ASimModeWorldMultiRotor::getExistingVehiclePawns(TArray<AActor*>& pawns) const
{
    UAirBlueprintLib::FindAllActor<TVehiclePawn>(this, pawns);
}

bool ASimModeWorldMultiRotor::isVehicleTypeSupported(const std::string& vehicle_type) const
{
    // BEIMING patch: 混合载具 —— 放行 physxcar，与多旋翼在同一 SimMode 并存
    return ((vehicle_type == AirSimSettings::kVehicleTypeSimpleFlight) ||
            (vehicle_type == AirSimSettings::kVehicleTypePX4) ||
            (vehicle_type == AirSimSettings::kVehicleTypeArduCopterSolo) ||
            (vehicle_type == AirSimSettings::kVehicleTypeArduCopter) ||
            (vehicle_type == AirSimSettings::kVehicleTypePhysXCar));
}

std::string ASimModeWorldMultiRotor::getVehiclePawnPathName(const AirSimSettings::VehicleSetting& vehicle_setting) const
{
    //decide which derived BP to use
    std::string pawn_path = vehicle_setting.pawn_path;
    if (pawn_path == "") {
        // BEIMING patch: 混合载具 —— 车辆类型默认用 DefaultCar 蓝图，其余沿用四旋翼
        if (vehicle_setting.vehicle_type == AirSimSettings::kVehicleTypePhysXCar)
            pawn_path = "DefaultCar";
        else
            pawn_path = "DefaultQuadrotor";
    }

    return pawn_path;
}

// BEIMING patch: 混合载具 —— 按 Pawn 实际类型分支（车走 ACarPawn，其余走多旋翼），
// 不能再像原版那样把所有 pawn 无脑 static_cast 成 AFlyingPawn
PawnEvents* ASimModeWorldMultiRotor::getVehiclePawnEvents(APawn* pawn) const
{
    if (Cast<ACarPawn>(pawn))
        return static_cast<ACarPawn*>(pawn)->getPawnEvents();
    return static_cast<TVehiclePawn*>(pawn)->getPawnEvents();
}
const common_utils::UniqueValueMap<std::string, APIPCamera*> ASimModeWorldMultiRotor::getVehiclePawnCameras(
    APawn* pawn) const
{
    if (Cast<ACarPawn>(pawn))
        return (static_cast<const ACarPawn*>(pawn))->getCameras();
    return (static_cast<const TVehiclePawn*>(pawn))->getCameras();
}
void ASimModeWorldMultiRotor::initializeVehiclePawn(APawn* pawn)
{
    if (ACarPawn* car_pawn = Cast<ACarPawn>(pawn)) {
        car_pawn->initializeForBeginPlay(getSettings().engine_sound);
        return;
    }
    static_cast<TVehiclePawn*>(pawn)->initializeForBeginPlay();
}
std::unique_ptr<PawnSimApi> ASimModeWorldMultiRotor::createVehicleSimApi(
    const PawnSimApi::Params& pawn_sim_api_params) const
{
    // BEIMING patch: 混合载具 —— 车辆生成 CarPawnSimApi（无 AirSim 物理体，
    // 走 Chaos 车辆物理 + CarApiBase），多旋翼仍走 MultirotorPawnSimApi
    if (ACarPawn* car_pawn = Cast<ACarPawn>(pawn_sim_api_params.pawn)) {
        auto car_sim_api = std::unique_ptr<PawnSimApi>(
            new CarPawnSimApi(pawn_sim_api_params, car_pawn->getKeyBoardControls()));
        car_sim_api->initialize();
        // 注意：这里不能再 reset() —— createVehicleAtRuntime 路线会再经
        // registerPhysicsBody 统一 reset 一次，UpdatableObject 会以
        // "Multiple reset() calls without update" 抛异常（多旋翼路线同样不在此 reset）
        return car_sim_api;
    }
    auto vehicle_sim_api = std::unique_ptr<PawnSimApi>(new MultirotorPawnSimApi(pawn_sim_api_params));
    vehicle_sim_api->initialize();
    //For multirotors the vehicle_sim_api are in PhysicsWOrld container and then get reseted when world gets reseted
    //vehicle_sim_api->reset();
    return vehicle_sim_api;
}
msr::airlib::VehicleApiBase* ASimModeWorldMultiRotor::getVehicleApi(const PawnSimApi::Params& pawn_sim_api_params,
                                                                    const PawnSimApi* sim_api) const
{
    // BEIMING patch: 混合载具 —— 车辆 API 取自 CarPawnSimApi
    //（CarPawnSimApi 是纯 C++ 类不能用 Cast，借助 params.pawn 的 UObject 类型判断）
    if (Cast<ACarPawn>(pawn_sim_api_params.pawn))
        return static_cast<const CarPawnSimApi*>(sim_api)->getVehicleApi();
    const auto multirotor_sim_api = static_cast<const MultirotorPawnSimApi*>(sim_api);
    return multirotor_sim_api->getVehicleApi();
}
