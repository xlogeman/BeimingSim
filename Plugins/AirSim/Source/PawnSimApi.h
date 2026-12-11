#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Particles/ParticleSystemComponent.h"
#include "UnrealImageCapture.h"

#include <vector>
#include <memory>
#include "common/Common.hpp"
#include "common/common_utils/Signal.hpp"
#include "common/CommonStructs.hpp"
#include "common/GeodeticConverter.hpp"
#include "PIPCamera.h"
#include "physics/Kinematics.hpp"
#include "NedTransform.h"
#include "common/AirSimSettings.hpp"
#include "SimJoyStick/SimJoyStick.h"
#include "api/VehicleApiBase.hpp"
#include "api/VehicleSimApiBase.hpp"
#include "Components/RectLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/PointLight.h"
#include "Engine/RectLight.h"
#include "Engine/SpotLight.h"
#include "Engine/Light.h"

#include "common/common_utils/UniqueValueMap.hpp"

#include "PawnEvents.h"

// BEIMING patch: 类加 AIRSIM_API 导出——BeimingSim 模块的机型热换装服务
// 直接调用 getPawn/refreshCamerasAndLightsFromSettings，必须跨模块可见
class AIRSIM_API PawnSimApi : public msr::airlib::VehicleSimApiBase
{
public: //types
    typedef msr::airlib::GeoPoint GeoPoint;
    typedef msr::airlib::Vector2r Vector2r;
    typedef msr::airlib::Vector3r Vector3r;
    typedef msr::airlib::Pose Pose;
    typedef msr::airlib::Quaternionr Quaternionr;
    typedef msr::airlib::CollisionInfo CollisionInfo;
    typedef msr::airlib::VectorMath VectorMath;
    typedef msr::airlib::real_T real_T;
    typedef msr::airlib::Utils Utils;
    typedef msr::airlib::AirSimSettings::VehicleSetting VehicleSetting;
    typedef msr::airlib::ImageCaptureBase ImageCaptureBase;
    typedef msr::airlib::DetectionInfo DetectionInfo;
    typedef msr::airlib::Kinematics Kinematics;

    struct Params
    {
        APawn* pawn;
        const NedTransform* global_transform;
        PawnEvents* pawn_events;
        common_utils::UniqueValueMap<std::string, APIPCamera*> cameras;
        UClass* pip_camera_class;
        common_utils::UniqueValueMap<std::string, ALight*> lights;
        UParticleSystem* collision_display_template;
        msr::airlib::GeoPoint home_geopoint;
        std::string vehicle_name;

        Params()
        {
        }

        Params(APawn* pawn_val, const NedTransform* global_transform_val, PawnEvents* pawn_events_val,
               const common_utils::UniqueValueMap<std::string, APIPCamera*>& cameras_val, UClass* pip_camera_class_val,
               const common_utils::UniqueValueMap<std::string, ALight*>& lights_val,
               UParticleSystem* collision_display_template_val, const msr::airlib::GeoPoint& home_geopoint_val,
               const std::string& vehicle_name_val)
            : pawn(pawn_val)
            , global_transform(global_transform_val)
            , pawn_events(pawn_events_val)
            , cameras(cameras_val)
            , pip_camera_class(pip_camera_class_val)
            , lights(lights_val)
            , collision_display_template(collision_display_template_val)
            , home_geopoint(home_geopoint_val)
            , vehicle_name(vehicle_name_val)
        {
        }
    };

public: //implementation of VehicleSimApiBase
    virtual void initialize() override;

    virtual void resetImplementation() override;
    virtual void update(float delta = 0) override;

    virtual const UnrealImageCapture* getImageCapture() const override;
    virtual Pose getPose() const override;
    virtual void setPose(const Pose& pose, bool ignore_collision) override;
    virtual msr::airlib::CameraInfo getCameraInfo(const std::string& camera_name) const override;
    virtual void setCameraOrientation(const std::string& camera_name, const Quaternionr& orientation) override;

    // BEIMING patch: 机型身份与相机 settings 参数查询 (地面站机型同步用,
    // 返回 JSON: model + 各相机机体系安装位姿/FOV/enabled), 纯读配置可
    // 在 RPC 线程直接调用
    std::string getVehicleConfigJson() const;
    // BEIMING patch: 按 settings 把指定相机摆回安装位 (位姿+FOV)。供地面
    // 站重连/机型切换后归一相机 —— GCS 不再从"相机当前位姿"反推安装基准
    // (UE 从不复位相机, 残留位姿会污染基准)。须在游戏线程调用
    bool resetCameraToSettings(const std::string& camera_name);
    virtual CollisionInfo getCollisionInfo() const override;
    virtual CollisionInfo getCollisionInfoAndReset() override;
    virtual int getRemoteControlID() const override;
    virtual msr::airlib::RCData getRCData() const override;
    virtual std::string getVehicleName() const override
    {
        return params_.vehicle_name;
    }
    virtual void toggleTrace() override;
    virtual void setTraceLine(const std::vector<float>& color_rgba, float thickness) override;

    virtual void updateRenderedState(float dt) override;
    virtual void updateRendering(float dt) override;
    virtual const msr::airlib::Kinematics::State* getGroundTruthKinematics() const override;
    virtual void setKinematics(const msr::airlib::Kinematics::State& state, bool ignore_collision) override;
    virtual msr::airlib::Kinematics::State getPhysicsRawKinematics() override;
    virtual void setPhysicsRawKinematics(const msr::airlib::Kinematics::State& state) override;
    virtual const msr::airlib::Environment* getGroundTruthEnvironment() const override;
    virtual std::string getRecordFileLine(bool is_header_line) const override;
    virtual void reportState(msr::airlib::StateReporter& reporter) override;

protected: //additional interface for derived class
    virtual void pawnTick(float dt);
    void setPoseInternal(const Pose& pose, bool ignore_collision);
    virtual msr::airlib::VehicleApiBase* getVehicleApiBase() const;
    msr::airlib::Kinematics* getKinematics();
    msr::airlib::Environment* getEnvironment();

public: //Unreal specific methods
    PawnSimApi(const Params& params);
    // BEIMING patch: 幂等断开 PawnEvents 上的信号槽位（重建 SimMode 后旧 Pawn 仍存活）。
    // 析构前由 SimModeBase::EndPlay 在游戏线程提前调用——provider 销毁移交关停
    // 辅助线程后，析构可能运行在 Pawn 已被销毁之后，不能再解引用 pawn_events
    void disconnectPawnEvents();
    virtual ~PawnSimApi();

    //returns one of the cameras attached to the pawn
    const APIPCamera* getCamera(const std::string& camera_name) const;
    APIPCamera* getCamera(const std::string& camera_name);
    int getCameraCount();

    const ALight* getLight(const std::string& light_name) const;
    ALight* getLight(const std::string& light_name);
    
    virtual bool testLineOfSightToPoint(const msr::airlib::GeoPoint& point) const;

    //if enabled, this would show some flares
    void displayCollisionEffect(FVector hit_location, const FHitResult& hit);

    //return the attached pawn
    APawn* getPawn();

    //get/set pose
    //parameters in NED frame
    void setDebugPose(const Pose& debug_pose);

    FVector getUUPosition() const;
    FRotator getUUOrientation() const;

    const NedTransform& getNedTransform() const;

    bool setLightVisibility(const std::string& light_name, bool is_visible);
    bool setLightIntensity(const std::string& light_name, float intensity);

    void possess();
    void setRCForceFeedback(float rumble_strength, float auto_center);

    // BEIMING patch: 机型热换装后的渲染侧刷新——按（已被调用方替换进 singleton 的）
    // 新 VehicleSetting 复用/重配相机与灯光（复用逻辑见 createCamerasFromSettings v3 注释）
    void refreshCamerasAndLightsFromSettings();

private: //methods
    bool canTeleportWhileMove() const;
    void allowPassthroughToggleInput();
    void detectUsbRc();
    void setupCamerasFromSettings(const common_utils::UniqueValueMap<std::string, APIPCamera*>& cameras);
    void setupLightsFromSettings(const common_utils::UniqueValueMap<std::string, ALight*>& lights);
    void createCamerasFromSettings();
    void createAndInitializeFromSettings();
    //on collision, pawns should update this
    void onCollision(class UPrimitiveComponent* MyComp, class AActor* Other, class UPrimitiveComponent* OtherComp,
                     bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit);

    //these methods are for future usage
    void plot(std::istream& s, FColor color, const Vector3r& offset);
    PawnSimApi::Pose toPose(const FVector& u_position, const FQuat& u_quat) const;
    void updateKinematics(float dt);
    void setStartPosition(const FVector& position, const FRotator& rotator);

private: //vars
    typedef msr::airlib::AirSimSettings AirSimSettings;
    typedef msr::airlib::Environment Environment;

    Params params_;
    common_utils::UniqueValueMap<std::string, APIPCamera*> cameras_;
    common_utils::UniqueValueMap<std::string, ALight*> lights_;
    // BEIMING patch: 由本类 SpawnActor 生成的灯光（Pawn 蓝图自带的除外），
    // 重建 SimMode 时先销毁上一轮的再重新生成，避免无限堆积。
    // 相机不走此数组：v3 起改为按 BEIMING_Cam_<载具>_<键> 稳定名跨轮复用
    // （反复创建销毁 SceneCapture 会使渲染器 ViewState/显存池持续膨胀）
    TArray<ALight*> spawned_lights_;
    msr::airlib::GeoPoint home_geo_point_;

    // BEIMING patch: 信号槽位 id（析构时断开，防止重建 SimMode 后悬空调用）
    int pawn_tick_signal_id_ = -1;
    int collision_signal_id_ = -1;

    std::string vehicle_name_;
    NedTransform ned_transform_;

    FVector ground_trace_end_;
    FVector ground_margin_;
    std::unique_ptr<UnrealImageCapture> image_capture_;
    std::string log_line_;

    mutable msr::airlib::RCData rc_data_;
    mutable SimJoyStick joystick_;
    mutable SimJoyStick::State joystick_state_;

    struct State
    {
        FVector start_location;
        FRotator start_rotation;
        FVector last_position;
        FVector last_debug_position;
        FVector current_position;
        FVector current_debug_position;
        FVector debug_position_offset;
        bool tracing_enabled;
        bool collisions_enabled;
        bool passthrough_enabled;
        bool was_last_move_teleport;
        CollisionInfo collision_info;

        FVector mesh_origin;
        FVector mesh_bounds;
        FVector ground_offset;
        FVector transformation_offset;
    };

    State state_, initial_state_;

    std::unique_ptr<msr::airlib::Kinematics> kinematics_;
    std::unique_ptr<msr::airlib::Environment> environment_;

    FColor trace_color_ = FColor::Purple;
    float trace_thickness_ = 3.0f;
};
