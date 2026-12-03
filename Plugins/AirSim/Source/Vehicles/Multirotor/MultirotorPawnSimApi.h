#pragma once

#include "CoreMinimal.h"

#include "PawnSimApi.h"
#include "vehicles/multirotor/MultiRotorPhysicsBody.hpp"
#include "vehicles/multirotor/MultiRotorParams.hpp"
#include "physics//Kinematics.hpp"
#include "common/Common.hpp"
#include "common/CommonStructs.hpp"
#include "common/common_utils/UniqueValueMap.hpp"
#include "MultirotorPawnEvents.h"
#include <future>

// BEIMING patch: 类加 AIRSIM_API 导出——BeimingSim 模块的热换装服务直接调用
// swapAirframe/setSensorHotPlug，必须跨模块可见
class AIRSIM_API MultirotorPawnSimApi : public PawnSimApi
{
public:
    typedef msr::airlib::real_T real_T;
    typedef msr::airlib::Utils Utils;
    typedef msr::airlib::MultiRotorPhysicsBody MultiRotor;
    typedef msr::airlib::StateReporter StateReporter;
    typedef msr::airlib::UpdatableObject UpdatableObject;
    typedef msr::airlib::Pose Pose;
    typedef msr::airlib::CollisionResponse CollisionResponse;
    typedef msr::airlib::RotorStates RotorStates;

    typedef MultirotorPawnEvents::RotorActuatorInfo RotorActuatorInfo;

public:
    virtual void initialize() override;

    virtual ~MultirotorPawnSimApi() = default;

    //VehicleSimApiBase interface
    //implements game interface to update pawn
    MultirotorPawnSimApi(const Params& params);
    virtual void updateRenderedState(float dt) override;
    virtual void updateRendering(float dt) override;

    //PhysicsBody interface
    //this just wrapped around MultiRotor physics body
    virtual void resetImplementation() override;
    virtual void update(float delta = 0) override;
    virtual void reportState(StateReporter& reporter) override;
    virtual UpdatableObject* getPhysicsBody() override;

    virtual void setPose(const Pose& pose, bool ignore_collision) override;
    virtual void setKinematics(const Kinematics::State& state, bool ignore_collision) override;
    virtual void pawnTick(float dt) override;

    msr::airlib::MultirotorApiBase* getVehicleApi() const
    {
        return vehicle_api_.get();
    }

    // BEIMING patch: 机型热换装——vehicle_api（含 PX4 MavLink 连接）与物理注册关系
    // 全部保持不变，仅按 new_vehicle_setting 原地重建物理参数（质量/桨布局/惯量）
    // 与传感器集。new_setting 由 installVehicleSetting 返回（已在插件模块单例中），
    // 且调用方须先 ASimModeBase::pause(true) 暂停物理、在游戏线程调用，结束后再恢复
    bool swapAirframe(const msr::airlib::AirSimSettings::VehicleSetting* new_vehicle_setting);

    // BEIMING patch: 把新载具配置装进 AirSim 插件模块自己的 AirSimSettings 单例。
    // AirLib 为 header-only（AIRLIB_HEADER_ONLY=1），AirSimSettings::singleton() 的
    // 函数局部静态在每个包含它的模块各有一份——BeimingSim 游戏模块直接改
    // singleton().vehicles 改的是游戏模块那份，插件侧 getVehicleSetting()（相机/
    // 灯光刷新、HUD 等）读的永远是启动时主 settings.json 的旧值。本函数定义在
    // 插件 .cpp 中，编译进 AirSim 模块，保证改的是插件侧单例。
    // 返回装进单例的裸指针，供 swapAirframe 使用（所有权归单例）
    static const msr::airlib::AirSimSettings::VehicleSetting* installVehicleSetting(
        const std::string& vehicle_name,
        std::unique_ptr<msr::airlib::AirSimSettings::VehicleSetting> setting);

    // BEIMING patch: 单传感器热开关（配置面板即时生效）。
    // bEnabled=false：摘除并销毁该类型全部传感器；
    // bEnabled=true：先摘同类型旧传感器，再按 setting 创建新传感器并接入 ground truth。
    // 同样要求调用方暂停物理后于游戏线程调用
    bool setSensorHotPlug(msr::airlib::SensorBase::SensorType type,
                          const msr::airlib::AirSimSettings::SensorSetting* setting, bool bEnabled);

    virtual msr::airlib::VehicleApiBase* getVehicleApiBase() const override
    {
        return vehicle_api_.get();
    }

private:
    std::unique_ptr<msr::airlib::MultirotorApiBase> vehicle_api_;
    std::unique_ptr<msr::airlib::MultiRotorParams> vehicle_params_;

    std::unique_ptr<MultiRotor> multirotor_physics_body_;
    unsigned int rotor_count_;
    std::vector<RotorActuatorInfo> rotor_actuator_info_;

    //show info on collision response from physics engine
    CollisionResponse collision_response;

    MultirotorPawnEvents* pawn_events_;

    //when pose needs to set from non-physics thread, we set it as pending
    bool pending_pose_collisions_;
    enum class PendingPoseStatus
    {
        NonePending,
        RenderPending
    } pending_pose_status_;
    Pose pending_phys_pose_; //force new pose through API

    //reset must happen while World is locked so its async task initiated from API thread
    bool reset_pending_;
    bool did_reset_;
    std::packaged_task<void()> reset_task_;

    Pose last_phys_pose_; //for trace lines showing vehicle path
    std::vector<std::string> vehicle_api_messages_;
    RotorStates rotor_states_;
};
