# BEIMING: patch airsim_ros_pkgs wrapper (WSL) to publish RaycastLidar via the
# existing gpulidar pipeline (same topic .../gpulidar/points/<name>, so downstream
# nodes like fast_lio/super_planner need zero changes).
#   python3 /mnt/d/A_Code/MyProject/BeimingSim/Content/Python/patch_wsl_wrapper_raycast.py
import io
import sys

HDR = "/root/flylab/ros2_ws/src/airsim_ros_pkgs/include/airsim_ros_wrapper.h"
SRC = "/root/flylab/ros2_ws/src/airsim_ros_pkgs/src/airsim_ros_wrapper.cpp"

def patch(path, replacements):
    with io.open(path, encoding="utf-8") as f:
        text = f.read()
    for old, new in replacements:
        if new in text:
            print(f"skip (already patched): {path}")
            continue
        if old not in text:
            print(f"ANCHOR NOT FOUND in {path}:\n{old}")
            sys.exit(1)
        text = text.replace(old, new, 1)
    with io.open(path, "w", encoding="utf-8") as f:
        f.write(text)
    print(f"patched: {path}")

# ---- header: include + member + helper decl ----
patch(HDR, [
    (
        "#include <unordered_map>",
        "#include <unordered_map>\n#include <set>  // BEIMING patch",
    ),
    (
        "    std::unordered_map<std::string, msr::airlib::TTimePoint> gpulidar_last_timestamps_;",
        "    std::unordered_map<std::string, msr::airlib::TTimePoint> gpulidar_last_timestamps_;\n\n"
        "    // BEIMING patch: RaycastLidar 传感器（vehicle/sensor 名）标记，发布管线复用 gpulidar\n"
        "    std::set<std::string> raycast_lidar_names_;",
    ),
    (
        "    void append_static_gpulidar_tf(VehicleROS* vehicle_ros, const std::string& gpulidar_name, const msr::airlib::GPULidarSimpleParams& gpulidar_setting);",
        "    void append_static_gpulidar_tf(VehicleROS* vehicle_ros, const std::string& gpulidar_name, const msr::airlib::GPULidarSimpleParams& gpulidar_setting);\n\n"
        "    // BEIMING patch: RaycastLidar 静态 TF（参数复用 GPULidarSimpleParams，external/位姿语义一致）\n"
        "    void append_static_raycastlidar_tf(VehicleROS* vehicle_ros, const std::string& raycast_lidar_name, const msr::airlib::GPULidarSimpleParams& raycast_lidar_setting);",
    ),
])

# ---- source: sensor switch case + timer cb fetch + tf helper ----
patch(SRC, [
    # 1. publisher creation: mirror GPULidar case, same topic
    (
        "                case SensorBase::SensorType::GPULidar: {\n"
        "                    auto gpulidar_setting = *static_cast<GPULidarSetting*>(sensor_setting.get());\n"
        "                    msr::airlib::GPULidarSimpleParams params;\n"
        "                    params.initializeFromSettings(gpulidar_setting);\n"
        "                    append_static_gpulidar_tf(vehicle_ros.get(), sensor_name, params);\n\n"
        "                    SensorPublisher<sensor_msgs::msg::PointCloud2> sensor_publisher =\n"
        "                        create_sensor_publisher<sensor_msgs::msg::PointCloud2>(\"GPULidar sensor\", sensor_setting->sensor_name, sensor_setting->sensor_type, curr_vehicle_name + \"/gpulidar/points/\" + sensor_name, 10);\n"
        "                    vehicle_ros->gpulidar_pubs_.emplace_back(sensor_publisher);\n"
        "                    gpulidar_cnt += 1;\n"
        "                    break;\n"
        "                }",
        "                case SensorBase::SensorType::GPULidar: {\n"
        "                    auto gpulidar_setting = *static_cast<GPULidarSetting*>(sensor_setting.get());\n"
        "                    msr::airlib::GPULidarSimpleParams params;\n"
        "                    params.initializeFromSettings(gpulidar_setting);\n"
        "                    append_static_gpulidar_tf(vehicle_ros.get(), sensor_name, params);\n\n"
        "                    SensorPublisher<sensor_msgs::msg::PointCloud2> sensor_publisher =\n"
        "                        create_sensor_publisher<sensor_msgs::msg::PointCloud2>(\"GPULidar sensor\", sensor_setting->sensor_name, sensor_setting->sensor_type, curr_vehicle_name + \"/gpulidar/points/\" + sensor_name, 10);\n"
        "                    vehicle_ros->gpulidar_pubs_.emplace_back(sensor_publisher);\n"
        "                    gpulidar_cnt += 1;\n"
        "                    break;\n"
        "                }\n"
        "                // BEIMING patch: 自研碰撞射线雷达（SensorType 12），复用 gpulidar 发布管线与话题，下游零改动\n"
        "                case SensorBase::SensorType::RaycastLidar: {\n"
        "                    auto raycast_lidar_setting = *static_cast<GPULidarSetting*>(sensor_setting.get());\n"
        "                    msr::airlib::GPULidarSimpleParams raycast_params;\n"
        "                    raycast_params.initializeFromSettings(raycast_lidar_setting);\n"
        "                    append_static_raycastlidar_tf(vehicle_ros.get(), sensor_name, raycast_params);\n\n"
        "                    SensorPublisher<sensor_msgs::msg::PointCloud2> sensor_publisher =\n"
        "                        create_sensor_publisher<sensor_msgs::msg::PointCloud2>(\"RaycastLidar sensor\", sensor_setting->sensor_name, sensor_setting->sensor_type, curr_vehicle_name + \"/gpulidar/points/\" + sensor_name, 10);\n"
        "                    vehicle_ros->gpulidar_pubs_.emplace_back(sensor_publisher);\n"
        "                    raycast_lidar_names_.insert(curr_vehicle_name + \"/\" + sensor_name);\n"
        "                    gpulidar_cnt += 1;\n"
        "                    break;\n"
        "                }",
    ),
    # 2. timer callback fetch: branch by sensor kind
    (
        "                    auto gpulidar_data = airsim_client_gpulidar_.getGPULidarData(gpulidar_publisher.sensor_name, vehicle_name_ptr_pair.first);",
        "                    // BEIMING patch: RaycastLidar 走新 RPC，字段搬运到 GPULidarData 后复用原有去重/转换/发布管线\n"
        "                    msr::airlib::GPULidarData gpulidar_data;\n"
        "                    if (raycast_lidar_names_.count(vehicle_name_ptr_pair.first + \"/\" + gpulidar_publisher.sensor_name) > 0) {\n"
        "                        const auto raycast_data = airsim_client_gpulidar_.getRaycastLidarData(gpulidar_publisher.sensor_name, vehicle_name_ptr_pair.first);\n"
        "                        gpulidar_data.time_stamp = raycast_data.time_stamp;\n"
        "                        gpulidar_data.point_cloud = raycast_data.point_cloud;\n"
        "                        gpulidar_data.pose = raycast_data.pose;\n"
        "                    }\n"
        "                    else {\n"
        "                        gpulidar_data = airsim_client_gpulidar_.getGPULidarData(gpulidar_publisher.sensor_name, vehicle_name_ptr_pair.first);\n"
        "                    }",
    ),
    # 3. tf helper: insert before append_static_gpulidar_tf implementation
    (
        "void AirsimROSWrapper::append_static_gpulidar_tf(VehicleROS* vehicle_ros, const std::string& gpulidar_name, const msr::airlib::GPULidarSimpleParams& gpulidar_setting)",
        "// BEIMING patch: RaycastLidar 静态 TF（external/位姿语义与 GPULidar 一致，数据走新 RPC）\n"
        "void AirsimROSWrapper::append_static_raycastlidar_tf(VehicleROS* vehicle_ros, const std::string& raycast_lidar_name, const msr::airlib::GPULidarSimpleParams& raycast_lidar_setting)\n"
        "{\n"
        "    geometry_msgs::msg::TransformStamped raycast_lidar_tf_msg;\n"
        "    if (raycast_lidar_setting.external)\n"
        "        raycast_lidar_tf_msg.header.frame_id = world_frame_id_;\n"
        "    else\n"
        "        raycast_lidar_tf_msg.header.frame_id = vehicle_ros->vehicle_name_;\n"
        "    raycast_lidar_tf_msg.child_frame_id = vehicle_ros->vehicle_name_ + \"/\" + raycast_lidar_name;\n"
        "    auto raycast_lidar_data = airsim_client_gpulidar_.getRaycastLidarData(raycast_lidar_name, vehicle_ros->vehicle_name_);\n"
        "    raycast_lidar_tf_msg.transform = get_transform_msg_from_airsim(raycast_lidar_data.pose.position, raycast_lidar_data.pose.orientation);\n"
        "    convert_tf_msg_to_ros(raycast_lidar_tf_msg);\n"
        "    vehicle_ros->static_tf_msg_vec_.emplace_back(raycast_lidar_tf_msg);\n"
        "}\n\n"
        "void AirsimROSWrapper::append_static_gpulidar_tf(VehicleROS* vehicle_ros, const std::string& gpulidar_name, const msr::airlib::GPULidarSimpleParams& gpulidar_setting)",
    ),
])

print("ALL WRAPPER PATCHES DONE")
