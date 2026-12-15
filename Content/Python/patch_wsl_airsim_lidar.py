# BEIMING: patch flylab_flight airsim_lidar node (WSL) to fetch RaycastLidar
# (SensorType 12) via getRaycastLidarData, auto-falling back to getGPULidarData
# when the server has no raycast sensor/method (old UE plugin or SensorType 8).
# No launch file changes needed.
#   python3 /mnt/d/A_Code/MyProject/BeimingSim/Content/Python/patch_wsl_airsim_lidar.py
import io
import sys

SRC = "/root/flylab/ros2_ws/src/flylab_flight/src/sensors/airsim_lidar.cpp"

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

patch(SRC, [
    # 1. file header doc: note the raycast time model
    (
        "//   未命中的 (0,0,0) 占位点被过滤。\n",
        "//   未命中的 (0,0,0) 占位点被过滤。\n"
        "//   - 自研碰撞射线雷达 (SensorType 12, getRaycastLidarData): 无段级渲染\n"
        "//     时刻, 走 CPU 雷达同款快照时间模型; 首次调用失败自动回退 GPU 雷达。\n",
    ),
    # 2. fetch logic: raycast-first with fallback
    (
        "            if (use_gpu_lidar_) {\n"
        "                auto d = client_->getGPULidarData(lidar_name_, vehicle_name_);\n"
        "                sim_stamp = d.time_stamp;\n"
        "                points = std::move(d.point_cloud);\n"
        "                seg_stamps.reserve(d.segment_stamps.size());\n"
        "                for (const auto& s : d.segment_stamps) {\n"
        "                    seg_stamps.push_back({s.start_angle, s.sweep_angle, s.time_stamp});\n"
        "                }\n"
        "            } else {",
        "            if (use_gpu_lidar_) {\n"
        "                // BEIMING patch: UE 端 Lidar1 已切自研碰撞射线雷达 (SensorType 12,\n"
        "                // getRaycastLidarData)。优先走新 RPC; 服务端无该传感器/方法\n"
        "                // (旧 UE 插件或 SensorType 8) 时自动回退 getGPULidarData。\n"
        "                // RaycastLidar 无段级渲染时刻, 走快照时间模型。\n"
        "                bool fetched = false;\n"
        "                if (raycast_mode_ != 0) {\n"
        "                    try {\n"
        "                        auto d = client_->getRaycastLidarData(lidar_name_, vehicle_name_);\n"
        "                        sim_stamp = d.time_stamp;\n"
        "                        points = std::move(d.point_cloud);\n"
        "                        raycast_mode_ = 1;\n"
        "                        fetched = true;\n"
        "                    } catch (const rpc::rpc_error& e) {\n"
        "                        if (raycast_mode_ == 1) {\n"
        "                            throw;\n"
        "                        }\n"
        "                        raycast_mode_ = 0;\n"
        "                        RCLCPP_WARN(this->get_logger(),\n"
        "                                    \"getRaycastLidarData 不可用 (%s), 回退 getGPULidarData\", e.what());\n"
        "                    }\n"
        "                }\n"
        "                if (!fetched) {\n"
        "                    auto d = client_->getGPULidarData(lidar_name_, vehicle_name_);\n"
        "                    sim_stamp = d.time_stamp;\n"
        "                    points = std::move(d.point_cloud);\n"
        "                    seg_stamps.reserve(d.segment_stamps.size());\n"
        "                    for (const auto& s : d.segment_stamps) {\n"
        "                        seg_stamps.push_back({s.start_angle, s.sweep_angle, s.time_stamp});\n"
        "                    }\n"
        "                }\n"
        "            } else {",
    ),
    # 3. member state
    (
        "    bool use_gpu_lidar_ = false;",
        "    bool use_gpu_lidar_ = false;\n"
        "    // BEIMING patch: -1 未知(下次尝试 raycast) / 1 raycast 可用 / 0 已回退 gpulidar\n"
        "    int raycast_mode_ = -1;",
    ),
])

print("AIRSIM_LIDAR PATCH DONE")
