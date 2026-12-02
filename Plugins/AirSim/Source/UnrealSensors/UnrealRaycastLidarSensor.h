// BEIMING patch: 自研碰撞射线雷达（UE SceneQuery 射线路线，替代渲染深度 GPULidar）。
// 用 UE 物理碰撞场景查询（LineTraceSingleByChannel）批量打射线：
//  - 浮点精确距离，不受渲染深度编码精度限制
//  - 不需要硬件光追 / GPU 回读，无 Actor 与渲染资源需要管理（重建 SimMode 安全）
//  - 按转速×每圈列数累积推进扫描列，一整圈扫完输出一帧（对齐 GPULidar 帧语义）
//  - 每列 time 为其所在 burst 的真实捕获时刻（相对圈起始，仿真时钟），
//    不再按方位角推相位 —— 同一 tick 的射线共享同一位姿与同一捕获时刻，
//    下游 FAST-LIO 据此去畸变不会注入假运动
//  - 点云布局 6 floats/点: x,y,z(NED 米) + rgb + intensity + time(圈内相对秒)
#pragma once

#include "common/Common.hpp"
#include "GameFramework/Actor.h"
#include "sensors/lidar/RaycastLidarSimple.hpp"
#include "NedTransform.h"
#include <random>

class UnrealRaycastLidarSensor : public msr::airlib::RaycastLidarSimple {
public:
    typedef msr::airlib::AirSimSettings AirSimSettings;

public:
    UnrealRaycastLidarSensor(const AirSimSettings::RaycastLidarSetting& setting,
        AActor* actor, const NedTransform* ned_transform);
    virtual ~UnrealRaycastLidarSensor() = default;

protected:
    virtual bool getPointCloud(const msr::airlib::Pose& lidar_pose, const msr::airlib::Pose& vehicle_pose,
        msr::airlib::TTimeDelta delta_time,
        msr::airlib::vector<msr::airlib::real_T>& point_cloud_temp,
        msr::airlib::vector<msr::airlib::real_T>& point_cloud_final) override;
    // 碰撞射线不依赖时钟同步的渲染 Actor，暂停无需操作
    virtual void pause(const bool is_paused) override;
    virtual void updatePose(const msr::airlib::Pose& lidar_pose, const msr::airlib::Pose& vehicle_pose) override;
    virtual void getLocalPose(msr::airlib::Pose& sensor_pose) override;

private:
    using Vector3r = msr::airlib::Vector3r;
    using Quaternionr = msr::airlib::Quaternionr;
    using VectorMath = msr::airlib::VectorMath;
    using Utils = msr::airlib::Utils;

    void createRays();
    FVector Vector3rToFVector(const Vector3r& input_vector) const;
    // FNV-1a(actor name) → 稳定 HSV 调色板颜色，打包 0xRRGGBB 后以 float 返回
    float paletteColorForActor(const FString& actor_name) const;

private:
    AActor* actor_;
    const NedTransform* ned_transform_;
    const msr::airlib::RaycastLidarSimpleParams sensor_params_;
    const float draw_time_;
    const bool external_;

    msr::airlib::Pose sensor_reference_frame_;

    TArray<float> h_angles_;   // measurement_per_cycle columns across [HFOV_start, HFOV_end]
    TArray<float> v_angles_;   // one vertical angle per channel
    float scan_pos_ = 0;       // fractional column position accumulated within the cycle
    int32 col_index_ = 0;      // next column to scan (0..measurement_per_cycle-1)
    bool temp_initialized_ = false;
    // 圈时序（BEIMING patch: burst 真实捕获时刻）
    uint64 cycle_start_ns_ = 0; // 当前圈起始时刻（仿真时钟，ns；0 表示未起圈）
    int32 pending_cols_ = 0;    // 跨圈结转、待下一条调用扫描的列数

    std::mt19937 gen_;
    std::normal_distribution<float> dist_;
};
