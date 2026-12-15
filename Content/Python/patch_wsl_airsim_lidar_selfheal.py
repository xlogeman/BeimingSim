# BEIMING: self-healing improvement for airsim_lidar fallback logic.
# If raycast probe failed transiently (demoted to mode 0) and the GPULidar
# fetch ALSO fails (UE is SensorType 12, no gpulidar sensor), reset the mode
# to unknown so the next tick re-probes raycast instead of erroring forever.
#   python3 /mnt/d/A_Code/MyProject/BeimingSim/Content/Python/patch_wsl_airsim_lidar_selfheal.py
import io
import sys

SRC = "/root/flylab/ros2_ws/src/flylab_flight/src/sensors/airsim_lidar.cpp"

with io.open(SRC, encoding="utf-8") as f:
    text = f.read()

new = """                if (!fetched) {
                    try {
                        auto d = client_->getGPULidarData(lidar_name_, vehicle_name_);
                        sim_stamp = d.time_stamp;
                        points = std::move(d.point_cloud);
                        seg_stamps.reserve(d.segment_stamps.size());
                        for (const auto& s : d.segment_stamps) {
                            seg_stamps.push_back({s.start_angle, s.sweep_angle, s.time_stamp});
                        }
                    } catch (const rpc::rpc_error& e) {
                        if (raycast_mode_ == 0) {
                            // BEIMING patch: 降级后 gpulidar 也拿不到（如 UE 已切
                            // SensorType 12 而首次探测遇瞬时故障）→ 重置为未知,
                            // 下个 tick 重新探测 raycast, 避免永久锁死在错误通道
                            raycast_mode_ = -1;
                        }
                        throw;
                    }
                }"""

old = """                if (!fetched) {
                    auto d = client_->getGPULidarData(lidar_name_, vehicle_name_);
                    sim_stamp = d.time_stamp;
                    points = std::move(d.point_cloud);
                    seg_stamps.reserve(d.segment_stamps.size());
                    for (const auto& s : d.segment_stamps) {
                        seg_stamps.push_back({s.start_angle, s.sweep_angle, s.time_stamp});
                    }
                }"""

if new in text:
    print("skip (already patched)")
    sys.exit(0)
assert old in text, "anchor not found"
text = text.replace(old, new, 1)
with io.open(SRC, "w", encoding="utf-8") as f:
    f.write(text)
print("patched:", SRC)
