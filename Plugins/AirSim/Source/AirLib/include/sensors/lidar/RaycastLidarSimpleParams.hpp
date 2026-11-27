// BEIMING patch: 自研碰撞射线雷达参数（UE SceneQuery 射线路线，替代渲染深度 GPULidar）。
// 参数集对齐 GPULidarSimpleParams 的可用子集，去掉渲染专用字段
// （Resolution / async_capture_mode / rain / materials.csv / Annotation 层）。

#ifndef msr_airlib_RaycastLidarSimpleParams_hpp
#define msr_airlib_RaycastLidarSimpleParams_hpp

#include "common/Common.hpp"
#include "common/AirSimSettings.hpp"

namespace msr
{
namespace airlib
{

    struct RaycastLidarSimpleParams {

        uint number_of_channels = 64;                // Amount of lasers of the sensor
        real_T range = 50.0f;                        // maximum range a point is detected in meters
        uint measurement_per_cycle = 2048;           // The horizontal measurement count/frequency (columns per cycle)
        real_T horizontal_rotation_frequency = 10;   // rotation frequency of the sensor in Hz
        real_T horizontal_FOV_start = 0;             // starting angle of rotation in degrees
        real_T horizontal_FOV_end = 360;             // ending angle of rotation in degrees
        real_T vertical_FOV_upper = -15;             // Upper angle of vertical FOV in degrees
        real_T vertical_FOV_lower = -45;             // lower angle of vertical FOV in degrees

        bool generate_noise = false;                 // Toggle range based noise
        real_T min_noise_standard_deviation = 0;     // Minimum noise standard deviation
        real_T noise_distance_scale = 1;             // Factor to scale noise based on distance

        bool generate_intensity = false;             // Toggle intensity output (Lambertian from hit normal)
        real_T reflectivity = 0.85f;                 // Lambertian reflectance coefficient of surfaces
        bool ground_truth = false;                   // Generate stable per-actor-name segmentation color (0xRRGGBB packed)
        bool ignore_marked = false;                  // Skip hits on actors tagged 'LidarIgnore' or with Lidar_Ignore physical material

        bool external = false;                       // attached to the vehicle (false) or to the world (true)
        bool external_ned = true;                    // report external sensor pose in local NED or Unreal coordinates

        bool draw_debug_points = false;              // Draw debug points of the pointcloud in the world
        bool draw_sensor = false;                    // Draw the physical sensor position/orientation in the world

        real_T update_frequency = 10;                // Frequency to update the sensor at in Hz
        real_T startup_delay = 1;                    // Delay until sensor is enabled in seconds

        Pose relative_pose{
            Vector3r(0, 0, -1),                      // position - a little above vehicle (especially for cars)
            Quaternionr::Identity()                  // orientation - by default Quaternionr(1, 0, 0, 0)
        };

        float pitch = 0;                             // Pitch of the sensor in degrees
        float roll = 0;                              // Roll of the sensor in degrees
        float yaw = 0;                               // Yaw of the sensor in degrees

        void initializeFromSettings(const AirSimSettings::RaycastLidarSetting& settings)
        {
            std::string simmode_name = AirSimSettings::singleton().simmode_name;
            const auto& settings_json = settings.settings;

            number_of_channels = settings_json.getInt("NumberOfChannels", number_of_channels);
            range = settings_json.getFloat("Range", range);
            measurement_per_cycle = settings_json.getInt("MeasurementsPerCycle", measurement_per_cycle);
            horizontal_rotation_frequency = settings_json.getInt("RotationsPerSecond", horizontal_rotation_frequency);
            update_frequency = settings_json.getFloat("UpdateFrequency", update_frequency);
            vertical_FOV_upper = settings_json.getFloat("VerticalFOVUpper", Utils::nan<float>());
            draw_debug_points = settings_json.getBool("DrawDebugPoints", draw_debug_points);
            draw_sensor = settings_json.getBool("DrawSensor", draw_sensor);
            external = settings_json.getBool("External", external);
            external_ned = settings_json.getBool("ExternalLocal", external_ned);
            generate_noise = settings_json.getBool("GenerateNoise", generate_noise);
            min_noise_standard_deviation = settings_json.getFloat("MinNoiseStandardDeviation", min_noise_standard_deviation);
            noise_distance_scale = settings_json.getFloat("NoiseDistanceScale", noise_distance_scale);
            generate_intensity = settings_json.getBool("GenerateIntensity", generate_intensity);
            reflectivity = settings_json.getFloat("Reflectivity", reflectivity);
            ground_truth = settings_json.getBool("GroundTruth", ground_truth);
            ignore_marked = settings_json.getBool("IgnoreMarked", ignore_marked);

            // By default, for multirotors the lidars FOV points downwards;
            // for cars, the lidars FOV is more forward facing.
            if (std::isnan(vertical_FOV_upper)) {
                if (simmode_name == AirSimSettings::kSimModeTypeMultirotor)
                    vertical_FOV_upper = -15;
                else
                    vertical_FOV_upper = +10;
            }

            vertical_FOV_lower = settings_json.getFloat("VerticalFOVLower", Utils::nan<float>());
            if (std::isnan(vertical_FOV_lower)) {
                if (simmode_name == AirSimSettings::kSimModeTypeMultirotor)
                    vertical_FOV_lower = -45;
                else
                    vertical_FOV_lower = -10;
            }

            horizontal_FOV_start = settings_json.getFloat("HorizontalFOVStart", horizontal_FOV_start);
            horizontal_FOV_end = settings_json.getFloat("HorizontalFOVEnd", horizontal_FOV_end);

            relative_pose.position = AirSimSettings::createVectorSetting(settings_json, VectorMath::nanVector());
            auto rotation = AirSimSettings::createRotationSetting(settings_json, AirSimSettings::Rotation::nanRotation());

            if (std::isnan(relative_pose.position.x()))
                relative_pose.position.x() = 0;
            if (std::isnan(relative_pose.position.y()))
                relative_pose.position.y() = 0;
            if (std::isnan(relative_pose.position.z()))
                relative_pose.position.z() = 0;

            pitch = !std::isnan(rotation.pitch) ? rotation.pitch : 0;
            roll = !std::isnan(rotation.roll) ? rotation.roll : 0;
            yaw = !std::isnan(rotation.yaw) ? rotation.yaw : 0;
            relative_pose.orientation = VectorMath::toQuaternion(
                Utils::degreesToRadians(pitch), // pitch - rotation around Y axis
                Utils::degreesToRadians(roll),  // roll - rotation around X axis
                Utils::degreesToRadians(yaw));  // yaw - rotation around Z axis
        }
    };

}
} //namespace
#endif
