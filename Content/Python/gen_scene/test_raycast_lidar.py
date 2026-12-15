# BEIMING: RaycastLidar (SensorType 12) RPC verification script.
# Talks the raw msgpack-rpc protocol to AirSim's server (port 41451 by default),
# no airsim/msgpackrpc python deps needed. Usage:
#   python Content/Python/gen_scene/test_raycast_lidar.py [host] [port] [lidar_name] [vehicle_name]
import socket
import sys

import msgpack

host = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
port = int(sys.argv[2]) if len(sys.argv) > 2 else 41451
lidar_name = sys.argv[3] if len(sys.argv) > 3 else "Lidar1"
vehicle_name = sys.argv[4] if len(sys.argv) > 4 else "PX4"

sock = socket.create_connection((host, port), timeout=10)
packer = msgpack.Packer()
sock.sendall(packer.pack([1, 1, "getRaycastLidarData", [lidar_name, vehicle_name]]))

unpacker = msgpack.Unpacker(raw=False)
response = None
while response is None:
    chunk = sock.recv(65536)
    if not chunk:
        break
    unpacker.feed(chunk)
    for msg in unpacker:
        response = msg
        break
sock.close()

if response is None:
    print("ERROR: no response from server")
    sys.exit(1)

_, msg_id, error, result = response
if error:
    print("RPC error:", error)
    sys.exit(1)

point_cloud = result["point_cloud"]
num_points = len(point_cloud) // 6
print("time_stamp :", result["time_stamp"])
print("pose       :", result["pose"])
print("points/6f  :", num_points)

hits = 0
intensities = []
rgbs = set()
times = []
sample_hits = []
for i in range(num_points):
    x, y, z, rgb, intensity, t = point_cloud[i * 6:(i + 1) * 6]
    if x != 0 or y != 0 or z != 0:
        hits += 1
        intensities.append(intensity)
        rgbs.add(rgb)
        times.append(t)
        if len(sample_hits) < 5:
            sample_hits.append((round(x, 2), round(y, 2), round(z, 2), rgb, round(intensity, 3), round(t, 4)))

print("hits       :", hits, f"({100.0 * hits / max(num_points, 1):.1f}%)")
if intensities:
    print("intensity  : min %.3f max %.3f mean %.3f" % (min(intensities), max(intensities), sum(intensities) / len(intensities)))
    print("point time : min %.4fs max %.4fs (should span ~1/rotation_frequency)" % (min(times), max(times)))
    print("distinct rgbs:", len(rgbs))
    print("sample hits (x, y, z, rgb, intensity, time):")
    for s in sample_hits:
        print("  ", s)
else:
    print("NO HITS - check drone position/environment or sensor pose")
