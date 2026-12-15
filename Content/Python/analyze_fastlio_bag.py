# BEIMING: fast-lio 输入数据诊断脚本 (在 WSL ROS2 环境运行)
# 用途: 分析录制的 rosbag2, 判断 fast-lio 地图歪/漂是点云产出侧的问题还是时钟问题。
#   cd ~/bags
#   python3 /mnt/d/A_Code/MyProject/BeimingSim/Content/Python/analyze_fastlio_bag.py <bag目录>
# 依赖: ROS2 (rclpy, rosbag2_py, sensor_msgs, nav_msgs)。python3 直接运行即可。
import sys
import math

import rclpy.serialization
import rosbag2_py
from sensor_msgs.msg import PointCloud2, Imu
from nav_msgs.msg import Odometry
from sensor_msgs_py import point_cloud2
from rclpy.duration import Duration


def bus_speed(odo):
    v = odo.twist.twist.linear
    return math.sqrt(v.x * v.x + v.y * v.y + v.z * v.z)


def main():
    if len(sys.argv) < 2:
        print("用法: python3 analyze_fastlio_bag.py <bag目录>")
        sys.exit(1)
    bag_dir = sys.argv[1]

    reader = rosbag2_py.SequentialReader()
    reader.open(rosbag2_py.StorageOptions(uri=bag_dir, storage_id=""),
                rosbag2_py.ConverterOptions("", ""))
    topics = {t.name: t for t in reader.get_all_topics_and_types()}
    print("== bag 话题 ==")
    for name, t in topics.items():
        print(f"  {name}  [{t.type}]")

    cloud_stats = []      # (recv_ns, header_ns, n_points, fields, xyz范围)
    odo_samples = []      # (header_ns, speed, pos)
    imu_samples = []      # (header_ns,)
    recv_minus_header = {"cloud": [], "odo": []}   # 墙钟 - header.stamp, 检测时钟漂移

    type_map = {"sensor_msgs/msg/PointCloud2": PointCloud2,
                "nav_msgs/msg/Odometry": Odometry,
                "sensor_msgs/msg/Imu": Imu}

    while reader.has_next():
        topic, data, recv_ns = reader.read_next()
        if topics[topic].type not in type_map:
            continue
        msg = rclpy.serialization.deserialize_message(data, type_map[topics[topic].type])
        header_ns = msg.header.stamp.sec * 10**9 + msg.header.stamp.nanosec
        is_cloud = isinstance(msg, PointCloud2)
        key = "cloud" if is_cloud else "odo"
        recv_minus_header[key].append((recv_ns - header_ns) / 1e9)
        if isinstance(msg, Imu):
            imu_samples.append(header_ns)
        elif is_cloud:
            n = msg.width * msg.height
            fields = sorted(f.name for f in msg.fields)
            pts = []
            try:
                pts = point_cloud2.read_points(msg, field_names=("x", "y", "z"), skip_nans=True)
                xs = [p[0] for p in pts]
                ys = [p[1] for p in pts]
                zs = [p[2] for p in pts]
                rng = (min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)) if xs else None
            except Exception:
                rng = None
            cloud_stats.append((recv_ns, header_ns, n, fields, rng))
        else:
            odo_samples.append((header_ns, bus_speed(msg), msg.pose.pose.position))

    def report():
        if cloud_stats:
            print("\n== 点云 (/gpulidar/points) ==")
            n_frames = len(cloud_stats)
            print(f"  帧数: {n_frames}")
            intervals = [(cloud_stats[i][0] - cloud_stats[i - 1][0]) / 1e9
                         for i in range(1, n_frames)]
            if intervals:
                intervals.sort()
                print(f"  帧间隔: 中位 {intervals[len(intervals)//2]*1000:.1f} ms, "
                      f"P5 {intervals[len(intervals)//20]*1000:.1f} ms, "
                      f"P95 {intervals[-max(1, len(intervals)//20)]*1000:.1f} ms")
            fields_union = set()
            for c in cloud_stats:
                fields_union.update(c[3])
            print(f"  点字段: {sorted(fields_union)}")
            has_time = "time" in fields_union or "curvature" in fields_union
            print(f"  >>> per-point 时间字段 (time/curvature): {'存在' if has_time else '缺失!'}")
            if not has_time:
                print("      缺失 → fast-lio 无法逐点去畸变; 一帧跨整圈(~100ms)时快速运动必然歪图。")
            pts_list = [c[2] for c in cloud_stats]
            if pts_list:
                pts_list.sort()
                print(f"  每帧点数: 中位 {pts_list[len(pts_list)//2]}, "
                      f"min {pts_list[0]}, max {pts_list[-1]}")
            offsets = sorted(recv_minus_header["cloud"])
            if offsets:
                print(f"  墙钟-header.stamp 偏差: 中位 {offsets[len(offsets)//2]:.3f}s, "
                      f"min {offsets[0]:.3f}s, max {offsets[-1]:.3f}s (>1s 或随时间增长 → sim 时钟未同步)")
        if imu_samples:
            print("\n== IMU (/airsim/imu/data) ==")
            print(f"  条数: {len(imu_samples)}")
            if len(imu_samples) > 1:
                iv = sorted((imu_samples[i] - imu_samples[i - 1]) / 1e9
                            for i in range(1, len(imu_samples)))
                med = iv[len(iv) // 2]
                print(f"  中位频率: {1.0 / med:.0f} Hz" if med > 0 else "")
        if odo_samples:
            print("\n== 里程计 (fast-lio /odom) ==")
            odo_samples.sort()
            print(f"  条数: {len(odo_samples)}")
            speeds = sorted(s for _, s, _ in odo_samples)
            print(f"  速度: 中位 {speeds[len(speeds)//2]:.2f} m/s, "
                  f"max {speeds[-1]:.2f} m/s")
            offsets = sorted(recv_minus_header["odo"])
            if offsets:
                print(f"  墙钟-header.stamp 偏差: 中位 {offsets[len(offsets)//2]:.3f}s, "
                      f"min {offsets[0]:.3f}s, max {offsets[-1]:.3f}s")
            if cloud_stats and odo_samples:
                # 点云帧的 header.stamp 与最近里程计 stamp 的差
                odo_stamps = [h for h, _, _ in odo_samples]
                deltas = []
                for _, h_cloud, _, _, _ in cloud_stats:
                    import bisect
                    i = bisect.bisect_left(odo_stamps, h_cloud)
                    cands = [odo_stamps[j] for j in (i - 1, i) if 0 <= j < len(odo_stamps)]
                    if cands:
                        deltas.append(min(abs(h_cloud - o) for o in cands) / 1e9)
                if deltas:
                    deltas.sort()
                    print(f"  点云stamp与最近odom stamp差: 中位 {deltas[len(deltas)//2]*1000:.1f} ms, "
                          f"max {deltas[-1]*1000:.1f} ms (>50ms → 点云/里程计时间不同步)")

    report()
    print("\n== 判读指引 ==")
    print("  1) 点字段缺 time/curvature + 快速运动时歪图 → 主因是 RaycastLidar 整帧单时间戳、无逐点时间,")
    print("     fast-lio 无法去畸变。修法: UE侧或wrapper侧按列角度生成逐点相对时间填充 time 字段。")
    print("  2) 墙钟-stamp 偏差大且随时间增长 → header.stamp 是 sim 时间, 与 ROS 墙钟不同基,")
    print("     需 wrapper 用 sim 时间基准发布 /clock 或统一改墙钟。")
    print("  3) 点云-odom stamp 差大 → fast-lio 收到的点云时间与 IMU/odom 轴不对齐。")


if __name__ == "__main__":
    main()
