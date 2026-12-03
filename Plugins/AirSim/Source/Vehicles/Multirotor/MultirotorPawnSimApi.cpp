#include "MultirotorPawnSimApi.h"
#include "AirBlueprintLib.h"
#include "vehicles/multirotor/MultiRotorParamsFactory.hpp"
#include "UnrealSensors/UnrealSensorFactory.h"
#include <exception>

using namespace msr::airlib;

MultirotorPawnSimApi::MultirotorPawnSimApi(const Params& params)
    : PawnSimApi(params), pawn_events_(static_cast<MultirotorPawnEvents*>(params.pawn_events))
{
}

// BEIMING patch: 把新载具配置装进插件模块自己的 AirSimSettings 单例（见头文件注释：
// header-only AirLib 导致各模块各有一份 singleton() 静态实例，必须在本模块内替换）
const AirSimSettings::VehicleSetting* MultirotorPawnSimApi::installVehicleSetting(
    const std::string& vehicle_name,
    std::unique_ptr<AirSimSettings::VehicleSetting> setting)
{
    if (!setting) {
        return nullptr;
    }
    const AirSimSettings::VehicleSetting* installed = setting.get();
    AirSimSettings::singleton().vehicles[vehicle_name] = std::move(setting);
    return installed;
}

// BEIMING patch: 机型热换装实现。关键约束：
//  - 不重建 vehicle_api_：PX4 MavLink 连接（TCP/UDP/lockstep）原样保留
//  - 不替换 multirotor_physics_body_ 指针：FastPhysicsEngine 缓存了 PhysicsBody*，
//    改为 MultiRotorPhysicsBody::applyAirframeParams 原地重建内容
//  - vehicle_params_->initialize 会清空并重建传感器（sensor_storage_ RAII 换新），
//    MavLinkMultirotorApi 持有的 SensorCollection* 指向同一对象，热换装对它透明
bool MultirotorPawnSimApi::swapAirframe(const AirSimSettings::VehicleSetting* new_vehicle_setting)
{
    if (!new_vehicle_setting || !vehicle_params_ || !vehicle_api_ || !multirotor_physics_body_) {
        return false;
    }
    try {
        // 重建机型参数与传感器集（setupParams 回到框架默认值，
        // 再套用新 settings 的 PhysicsParams/Sensors 覆盖）
        vehicle_params_->initialize(new_vehicle_setting);
        multirotor_physics_body_->applyAirframeParams();

        // BEIMING debug: 转储重建后的实际参数，供热换装行为比对
        {
            const auto& p = vehicle_params_->getParams();
            const real_T arm0 = p.rotor_poses.empty()
                ? 0 : static_cast<real_T>(std::sqrt(
                      std::pow(p.rotor_poses[0].position.x(), 2) +
                      std::pow(p.rotor_poses[0].position.y(), 2)));
            Utils::log(Utils::stringf(
                "swapAirframe result: rotor_count=%d mass=%.3f arm=%.3f rotor_z=%.3f "
                "CT=%.5f CP=%.5f max_rpm=%.0f prop_d=%.3f max_thrust=%.2f tilt_angle=%.3f drag=%.3f",
                p.rotor_count, p.mass, arm0,
                p.rotor_poses.empty() ? 0.0f : p.rotor_poses[0].position.z(),
                p.rotor_params.C_T, p.rotor_params.C_P, p.rotor_params.max_rpm,
                p.rotor_params.propeller_diameter, p.rotor_params.max_thrust,
                p.rotor_params.max_tilt_angle, p.linear_drag_coefficient),
                Utils::kLogLevelInfo);
        }
    }
    catch (const std::exception& e) {
        Utils::log(Utils::stringf("swapAirframe failed: %s", e.what()), Utils::kLogLevelError);
        return false;
    }

    //桨叶数量/状态与新机型对齐（旧值长度可能不同）
    rotor_count_ = multirotor_physics_body_->wrenchVertexCount();
    rotor_actuator_info_.assign(rotor_count_, RotorActuatorInfo());
    rotor_states_.rotors.assign(rotor_count_, RotorParameters());
    return true;
}

bool MultirotorPawnSimApi::setSensorHotPlug(msr::airlib::SensorBase::SensorType type,
                                            const AirSimSettings::SensorSetting* setting, bool bEnabled)
{
    if (!vehicle_params_ || !multirotor_physics_body_) {
        return false;
    }
    try {
        // 先摘除该类型全部旧传感器（避免同类型叠加）
        vehicle_params_->removeSensorsByType(type);
        if (!bEnabled) {
            return true;
        }
        if (!vehicle_params_->addSensorFromSettings(setting)) {
            return false;
        }
        // 新传感器接入 ground truth（kinematics/environment）
        multirotor_physics_body_->attachSensor(
            vehicle_params_->getSensors().getMutableByType(type));
    }
    catch (const std::exception& e) {
        Utils::log(Utils::stringf("setSensorHotPlug failed: %s", e.what()), Utils::kLogLevelError);
        return false;
    }
    return true;
}

void MultirotorPawnSimApi::initialize()
{
    PawnSimApi::initialize();

    //create vehicle API
    std::shared_ptr<UnrealSensorFactory> sensor_factory = std::make_shared<UnrealSensorFactory>(getPawn(), &getNedTransform());
    vehicle_params_ = MultiRotorParamsFactory::createConfig(getVehicleSetting(), sensor_factory);
    vehicle_api_ = vehicle_params_->createMultirotorApi();
    //setup physics vehicle
    multirotor_physics_body_ = std::unique_ptr<MultiRotor>(new MultiRotorPhysicsBody(vehicle_params_.get(), vehicle_api_.get(), getKinematics(), getEnvironment()));
    rotor_count_ = multirotor_physics_body_->wrenchVertexCount();
    rotor_actuator_info_.assign(rotor_count_, RotorActuatorInfo());

    vehicle_api_->setSimulatedGroundTruth(getGroundTruthKinematics(), getGroundTruthEnvironment());

    //initialize private vars
    last_phys_pose_ = Pose::nanPose();
    pending_pose_status_ = PendingPoseStatus::NonePending;
    reset_pending_ = false;
    did_reset_ = false;
    rotor_states_.rotors.assign(rotor_count_, RotorParameters());

    //reset roll & pitch of vehicle as multirotors required to be on plain surface at start
    Pose pose = getPose();
    float pitch, roll, yaw;
    VectorMath::toEulerianAngle(pose.orientation, pitch, roll, yaw);
    pose.orientation = VectorMath::toQuaternion(0, 0, yaw);
    setPose(pose, false);
}

void MultirotorPawnSimApi::pawnTick(float dt)
{
    unused(dt);
    //calls to update* are handled by physics engine and in SimModeWorldBase
}

void MultirotorPawnSimApi::updateRenderedState(float dt)
{
    //Utils::log("------Render tick-------");

    //if reset is pending then do it first, no need to do other things until next tick
    if (reset_pending_) {
        reset_task_();
        did_reset_ = true;
        return;
    }

    //move collision info from rendering engine to vehicle
    const CollisionInfo& collision_info = getCollisionInfo();
    multirotor_physics_body_->setCollisionInfo(collision_info);

    last_phys_pose_ = multirotor_physics_body_->getPose();

    collision_response = multirotor_physics_body_->getCollisionResponseInfo();

    //update rotor poses
    for (unsigned int i = 0; i < rotor_count_; ++i) {
        const auto& rotor_output = multirotor_physics_body_->getRotorOutput(i);
        // update private rotor variable
        rotor_states_.rotors[i].update(rotor_output.thrust, rotor_output.torque_scaler, rotor_output.speed);
        RotorActuatorInfo* info = &rotor_actuator_info_[i];
        info->rotor_speed = rotor_output.speed;
        info->rotor_direction = static_cast<int>(rotor_output.turning_direction);
        info->rotor_thrust = rotor_output.thrust;
        info->rotor_control_filtered = rotor_output.control_signal_filtered;
    }

    vehicle_api_->getStatusMessages(vehicle_api_messages_);

    if (getRemoteControlID() >= 0)
        vehicle_api_->setRCData(getRCData());
    rotor_states_.timestamp = clock()->nowNanos();
    vehicle_api_->setRotorStates(rotor_states_);
}

void MultirotorPawnSimApi::updateRendering(float dt)
{
    //if we did reset then don't worry about synchronizing states for this tick
    if (reset_pending_) {
        // Continue to wait for reset
        if (!did_reset_) {
            return;
        }
        else {
            reset_pending_ = false;
            did_reset_ = false;
            return;
        }
    }

    if (!VectorMath::hasNan(last_phys_pose_)) {
        if (pending_pose_status_ == PendingPoseStatus::RenderPending) {
            PawnSimApi::setPose(last_phys_pose_, pending_pose_collisions_);
            pending_pose_status_ = PendingPoseStatus::NonePending;
        }
        else
            PawnSimApi::setPose(last_phys_pose_, false);
    }

    //UAirBlueprintLib::LogMessage(TEXT("Collision (raw) Count:"), FString::FromInt(collision_response.collision_count_raw), LogDebugLevel::Unimportant);
    UAirBlueprintLib::LogMessage(TEXT("Collision Count:"),
                                 FString::FromInt(collision_response.collision_count_non_resting),
                                 LogDebugLevel::Informational);

    for (auto i = 0; i < vehicle_api_messages_.size(); ++i) {
        UAirBlueprintLib::LogMessage(FString(vehicle_api_messages_[i].c_str()), TEXT(""), LogDebugLevel::Success, 30);
    }

    try {
        vehicle_api_->sendTelemetry(dt);
    }
    catch (std::exception& e) {
        UAirBlueprintLib::LogMessage(FString(e.what()), TEXT(""), LogDebugLevel::Failure, 30);
    }

    pawn_events_->getActuatorSignal().emit(rotor_actuator_info_);
}

void MultirotorPawnSimApi::setPose(const Pose& pose, bool ignore_collision)
{
    multirotor_physics_body_->lock();
    multirotor_physics_body_->setPose(pose);
    multirotor_physics_body_->setGrounded(false);
    multirotor_physics_body_->unlock();
    pending_pose_collisions_ = ignore_collision;
    pending_pose_status_ = PendingPoseStatus::RenderPending;
}

void MultirotorPawnSimApi::setKinematics(const Kinematics::State& state, bool ignore_collision)
{
    multirotor_physics_body_->lock();
    multirotor_physics_body_->updateKinematics(state);
    multirotor_physics_body_->setGrounded(false);
    multirotor_physics_body_->unlock();
    pending_pose_collisions_ = ignore_collision;
    pending_pose_status_ = PendingPoseStatus::RenderPending;
}

//*** Start: UpdatableState implementation ***//
void MultirotorPawnSimApi::resetImplementation()
{
    PawnSimApi::resetImplementation();

    vehicle_api_->reset();
    multirotor_physics_body_->reset();
    vehicle_api_messages_.clear();
}

//this is high frequency physics tick, flier gets ticked at rendering frame rate
void MultirotorPawnSimApi::update(float delta)
{
    //environment update for current position
    PawnSimApi::update(delta);

    //update forces on vertices
    multirotor_physics_body_->update(delta);

    //update to controller must be done after kinematics have been updated by physics engine
}

void MultirotorPawnSimApi::reportState(StateReporter& reporter)
{
    PawnSimApi::reportState(reporter);

    multirotor_physics_body_->reportState(reporter);
}

MultirotorPawnSimApi::UpdatableObject* MultirotorPawnSimApi::getPhysicsBody()
{
    return multirotor_physics_body_->getPhysicsBody();
}
//*** End: UpdatableState implementation ***//
