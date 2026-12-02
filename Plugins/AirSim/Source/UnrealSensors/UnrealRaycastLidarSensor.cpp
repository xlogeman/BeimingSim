// BEIMING patch: 自研碰撞射线雷达实现（UE SceneQuery 射线路线）。
// 射线走 ECC_Visibility 碰撞通道（与 UnrealLidarSensor::shootLaser 同一封装
// UAirBlueprintLib::GetObstacleAdv），ParallelFor 按列并行，噪声在主线程预生成
// （mt19937 非线程安全；UnrealLidarSensor 在并行段内直接采样存在竞态，此处规避）。
// 点云布局 6 floats/点: x, y, z(NED 米) + rgb + intensity + time（圈内相对时间，
// 秒；供下游 FAST-LIO 逐点去畸变）。time 为该列所在 burst 的真实捕获时刻
// （仿真时钟，相对圈起始）——同一 tick 的射线共享同一位姿与同一捕获时刻，
// 不再按方位角推算相位，避免把"单时刻快照"标注成跨越整个扫描周期的假运动。
#include "UnrealRaycastLidarSensor.h"
#include "AirBlueprintLib.h"
#include "common/Common.hpp"
#include "common/ClockFactory.hpp"
#include "Async/ParallelFor.h"
#include "NedTransform.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include <random>

// ctor
UnrealRaycastLidarSensor::UnrealRaycastLidarSensor(const AirSimSettings::RaycastLidarSetting& setting,
    AActor* actor, const NedTransform* ned_transform)
    : RaycastLidarSimple(setting), actor_(actor), ned_transform_(ned_transform),
    sensor_params_(getParams()),
    draw_time_(1.05f / sensor_params_.horizontal_rotation_frequency),
    external_(sensor_params_.external)
{
    // Seed and initiate noise
    std::random_device rd;
    gen_ = std::mt19937(rd());
    dist_ = std::normal_distribution<float>(0, sensor_params_.min_noise_standard_deviation);
    createRays();
}

// initializes ray angle tables based on lidar configuration
void UnrealRaycastLidarSensor::createRays()
{
    msr::airlib::RaycastLidarSimpleParams params = getParams();

    const auto number_of_lasers = params.number_of_channels;

    // horizontal angles: measurement_per_cycle columns spread over the horizontal FOV
    float horizontal_delta = (params.horizontal_FOV_end - params.horizontal_FOV_start) / float(params.measurement_per_cycle);
    h_angles_.SetNumUninitialized(params.measurement_per_cycle);
    for (uint32 i = 0; i < params.measurement_per_cycle; i++) {
        h_angles_[i] = params.horizontal_FOV_start + i * horizontal_delta;
    }

    if (number_of_lasers <= 0)
        return;

    // vertical angles: one per channel, from upper to lower FOV bound
    float delta_angle = 0;
    if (number_of_lasers > 1)
        delta_angle = (params.vertical_FOV_upper - params.vertical_FOV_lower) /
        static_cast<float>(number_of_lasers - 1);

    v_angles_.Reset();
    for (auto i = 0u; i < number_of_lasers; ++i)
    {
        const float vertical_angle = params.vertical_FOV_upper - static_cast<float>(i) * delta_angle;
        v_angles_.Add(vertical_angle);
    }
}

// Pause: no render actor / clock coupling for collision rays, nothing to do
void UnrealRaycastLidarSensor::pause(const bool is_paused)
{
    unused(is_paused);
}

// Draw the sensor position/orientation in the world when enabled
void UnrealRaycastLidarSensor::updatePose(const msr::airlib::Pose& lidar_pose, const msr::airlib::Pose& vehicle_pose)
{
    sensor_reference_frame_ = VectorMath::add(lidar_pose, vehicle_pose);
    if (sensor_params_.draw_sensor) {
        FVector sensor_position;
        if (external_) {
            sensor_position = ned_transform_->toFVector(sensor_reference_frame_.position, 100, true);
        }
        else {
            sensor_position = ned_transform_->fromLocalNed(sensor_reference_frame_.position);
        }
        UAirBlueprintLib::DrawPoint(actor_->GetWorld(), sensor_position, 5, FColor::Black, false, draw_time_);
        FVector sensor_direction = Vector3rToFVector(VectorMath::rotateVector(VectorMath::front(), sensor_reference_frame_.orientation, 1));
        UAirBlueprintLib::DrawCoordinateSystem(actor_->GetWorld(), sensor_position, sensor_direction.Rotation(), 25, false, draw_time_, 10);
    }
}

// Get echo pose in Local NED
void UnrealRaycastLidarSensor::getLocalPose(msr::airlib::Pose& sensor_pose)
{
    FVector sensor_direction = Vector3rToFVector(VectorMath::rotateVector(VectorMath::front(), sensor_reference_frame_.orientation, 1));
    sensor_pose = ned_transform_->toLocalNed(FTransform(sensor_direction.Rotation(), ned_transform_->toFVector(sensor_reference_frame_.position, 100, true), FVector(1, 1, 1)));
}

// returns a point-cloud frame for the tick
bool UnrealRaycastLidarSensor::getPointCloud(const msr::airlib::Pose& lidar_pose, const msr::airlib::Pose& vehicle_pose,
    msr::airlib::TTimeDelta delta_time,
    msr::airlib::vector<msr::airlib::real_T>& point_cloud_temp,
    msr::airlib::vector<msr::airlib::real_T>& point_cloud_final)
{
    const auto& params = sensor_params_;
    const auto number_of_lasers = params.number_of_channels;
    const uint32 measurement_per_cycle = params.measurement_per_cycle;
    const uint32 total_points = number_of_lasers * measurement_per_cycle;

    if (!temp_initialized_ || point_cloud_temp.size() != total_points * 6) {
        point_cloud_temp.assign(total_points * 6, 0);
        temp_initialized_ = true;
    }

    if (number_of_lasers == 0 || h_angles_.Num() == 0)
        return false;

    // 仿真时钟"现在"：本调用内所有射线共享同一捕获时刻（同一位姿、同一 instant）
    const uint64 now_ns = msr::airlib::ClockFactory::get()->nowNanos();
    if (cycle_start_ns_ == 0)
        cycle_start_ns_ = now_ns;

    // columns to scan this tick, spread by rotation frequency (fractional remainder carries over)
    float advance = static_cast<float>(delta_time) * params.horizontal_rotation_frequency * measurement_per_cycle;
    scan_pos_ += advance;
    int32 cols_to_scan = static_cast<int32>(scan_pos_);
    if (cols_to_scan <= 0 && pending_cols_ <= 0)
        return false;
    scan_pos_ -= cols_to_scan;
    // clamp pathological dt (pause/resume spikes): never accumulate more than one cycle per tick
    if (cols_to_scan > static_cast<int32>(measurement_per_cycle))
        cols_to_scan = measurement_per_cycle;

    int32 budget = pending_cols_ + cols_to_scan;
    if (budget <= 0)
        return false;
    if (budget > static_cast<int32>(measurement_per_cycle))
        budget = measurement_per_cycle;

    // debug points are collected during the parallel loop, drawn afterwards on the game thread
    TArray<FVector> draw_points;
    if (params.draw_debug_points)
        draw_points.Init(FVector::ZeroVector, budget * number_of_lasers);

    // pre-generate raw noise samples on this thread (mt19937 is not thread safe);
    // distance-dependent scaling is applied inside the parallel loop per hit
    std::vector<float> noise_buf;
    if (params.generate_noise) {
        noise_buf.resize(budget * number_of_lasers);
        for (auto& n : noise_buf)
            n = dist_(gen_);
    }

    // 分段扫描：一次调用的列预算可能跨越整圈边界。跨圈即交付已完成帧，
    // 剩余列划入新圈（新圈起始时刻 = 跨圈后的真实捕获时刻），杜绝旧实现中
    // "下一圈的列带着帧首相位时间混进当前帧、随后又被清零跳过"的错位扇区。
    bool delivered = false;
    int32 scanned_total = 0;

    // ray origin in world (NED, composed from relative poses)
    const Vector3r start = VectorMath::add(lidar_pose, vehicle_pose).position;

    while (scanned_total < budget) {
        const int32 remaining = static_cast<int32>(measurement_per_cycle) - col_index_;
        const int32 n = FMath::Min(budget - scanned_total, remaining);

        // 本段 burst 的真实捕获时刻（圈内相对秒）：同段所有列同一时刻
        const double capture_elapsed =
            static_cast<double>(now_ns - cycle_start_ns_) * 1e-9;

        for (int32 c = 0; c < n; ++c) {
            const int32 col = col_index_ + c;
            const float h_angle = h_angles_[col];

            ParallelFor(number_of_lasers, [&](int32 laser) {
                const float v_angle = v_angles_[laser];
                const int32 noise_index = (scanned_total + c) * number_of_lasers + laser;
                const uint32 point_index = (col * number_of_lasers + laser) * 6;

                // ray quaternion in lidar frame (angles must be in radians)
                const Quaternionr ray_q_l = VectorMath::toQuaternion(
                    Utils::degreesToRadians(v_angle),    // pitch - rotation around Y axis
                    0,                                   // roll  - rotation around X axis
                    Utils::degreesToRadians(h_angle));   // yaw   - rotation around Z axis

                // ray direction in sensor frame (used to reconstruct the point at hit distance)
                const Vector3r dir_sensor = VectorMath::rotateVector(VectorMath::front(), ray_q_l, true);

                // ray quaternion in world frame
                const Quaternionr ray_q_b = VectorMath::coordOrientationAdd(ray_q_l, lidar_pose.orientation);
                const Quaternionr ray_q_w = VectorMath::coordOrientationAdd(ray_q_b, vehicle_pose.orientation);
                const Vector3r dir_world_ned = VectorMath::rotateVector(VectorMath::front(), ray_q_w, true);

                // NED → Unreal coordinates
                const Vector3r end = dir_world_ned * params.range + start;
                FVector start_ue, end_ue;
                if (external_) {
                    start_ue = ned_transform_->toFVector(start, 100, true);
                    end_ue = ned_transform_->toFVector(end, 100, true);
                }
                else {
                    start_ue = ned_transform_->fromLocalNed(start);
                    end_ue = ned_transform_->fromLocalNed(end);
                }
                const FVector dir_ue = (end_ue - start_ue).GetSafeNormal();

                FHitResult hit_result = FHitResult(ForceInit);
                TArray<AActor*> actor_array;
                const bool is_hit = UAirBlueprintLib::GetObstacleAdv(actor_, start_ue, end_ue, hit_result, actor_array, ECC_Visibility, true, true);

                // optionally skip hits on marked objects (LidarIgnore tag / ignore physical material)
                bool ignored = false;
                if (is_hit && params.ignore_marked) {
                    const AActor* hit_actor = hit_result.GetActor();
                    if (hit_actor && hit_actor->ActorHasTag(FName("LidarIgnore")))
                        ignored = true;
                    if (hit_result.PhysMaterial.IsValid() &&
                        hit_result.PhysMaterial.Get()->GetFName().ToString().Contains(TEXT("Lidar_Ignore_PhysicalMaterial")))
                        ignored = true;
                }

                if (is_hit && !ignored) {
                    // float-precise distance along the ray (cm → m)
                    float distance = hit_result.Distance / 100.0f;
                    if (params.generate_noise) {
                        // Add noise based on normal distribution taking into account scaling of noise with distance
                        distance += noise_buf[noise_index] *
                            (1 + ((hit_result.Distance / 100) / params.range) * (params.noise_distance_scale - 1));
                    }

                    // point in sensor frame (NED, meters)
                    const Vector3r point = dir_sensor * distance;

                    // Lambertian intensity from the collision hit normal
                    float final_intensity = 1.0f;
                    if (params.generate_intensity) {
                        float impact_angle = FVector::DotProduct(-dir_ue, hit_result.ImpactNormal);
                        impact_angle = FMath::Clamp(FMath::Abs(impact_angle), 0.0f, 1.0f);
                        final_intensity = impact_angle * params.reflectivity;
                    }

                    // stable per-actor segmentation color, 0xRRGGBB packed into a float
                    float rgb = 0;
                    if (params.ground_truth) {
                        const AActor* hit_actor = hit_result.GetActor();
                        rgb = paletteColorForActor(hit_actor ? hit_actor->GetName() : FString(""));
                    }

                    point_cloud_temp[point_index] = point.x();
                    point_cloud_temp[point_index + 1] = point.y();
                    point_cloud_temp[point_index + 2] = point.z();
                    point_cloud_temp[point_index + 3] = rgb;
                    point_cloud_temp[point_index + 4] = final_intensity;
                    point_cloud_temp[point_index + 5] = static_cast<float>(capture_elapsed);

                    if (params.draw_debug_points)
                        draw_points[noise_index] = hit_result.ImpactPoint;
                }
                else {
                    // out of range / no hit: pad with zeros (aligned with GPULidar semantics;
                    // index 5 time stays 0 but the point is dropped downstream via (0,0,0))
                    point_cloud_temp[point_index] = 0;
                    point_cloud_temp[point_index + 1] = 0;
                    point_cloud_temp[point_index + 2] = 0;
                    point_cloud_temp[point_index + 3] = 0;
                    point_cloud_temp[point_index + 4] = 0;
                    point_cloud_temp[point_index + 5] = 0;
                }
            });
        }

        col_index_ += n;
        scanned_total += n;

        if (col_index_ >= static_cast<int32>(measurement_per_cycle)) {
            // a full cycle is complete → deliver the frame, start a new cycle
            point_cloud_final = point_cloud_temp;
            point_cloud_temp.assign(total_points * 6, 0);
            col_index_ = 0;
            cycle_start_ns_ = now_ns;
            delivered = true;
        }
    }
    pending_cols_ = budget - scanned_total;

    if (params.draw_debug_points) {
        for (const FVector& draw_point : draw_points) {
            if (!draw_point.IsZero()) {
                UAirBlueprintLib::DrawPoint(
                    actor_->GetWorld(),
                    draw_point,
                    5,
                    FColor::Green,
                    false,
                    (1 / (params.horizontal_rotation_frequency * 2))
                );
            }
        }
    }

    return delivered;
}

FVector UnrealRaycastLidarSensor::Vector3rToFVector(const Vector3r& input_vector) const
{
    return FVector(input_vector.x(), input_vector.y(), -input_vector.z());
}

float UnrealRaycastLidarSensor::paletteColorForActor(const FString& actor_name) const
{
    // FNV-1a 32bit hash of the actor name → stable hue per actor across runs
    std::string name = TCHAR_TO_UTF8(*actor_name);
    uint32 hash = 2166136261u;
    for (const unsigned char ch : name) {
        hash ^= ch;
        hash *= 16777619u;
    }

    // stable palette: fixed saturation/value, hue derived from the hash
    const float hue = static_cast<float>(hash % 3600) / 3600.0f;
    const float saturation = 0.8f;
    const float value = 0.95f;

    // HSV → RGB
    const float c = value * saturation;
    const float hp = hue * 6.0f;
    const float x = c * (1 - FMath::Abs(FMath::Fmod(hp, 2.0f) - 1));
    float r = 0, g = 0, b = 0;
    if (hp < 1)      { r = c; g = x; }
    else if (hp < 2) { r = x; g = c; }
    else if (hp < 3) { g = c; b = x; }
    else if (hp < 4) { g = x; b = c; }
    else if (hp < 5) { r = x; b = c; }
    else             { r = c; b = x; }
    const float m = value - c;

    const uint32 rgb = (static_cast<uint32>(FMath::Clamp((r + m) * 255.0f, 0.0f, 255.0f)) << 16)
        | (static_cast<uint32>(FMath::Clamp((g + m) * 255.0f, 0.0f, 255.0f)) << 8)
        | static_cast<uint32>(FMath::Clamp((b + m) * 255.0f, 0.0f, 255.0f));
    return static_cast<float>(rgb);
}
