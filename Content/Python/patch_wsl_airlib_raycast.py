# BEIMING: patch WSL-side vendored Cosys-AirSim AirLib with RaycastLidar client support.
# Client-side only: enum + settings parsing + data struct + RPC adaptor + client method.
# Mirrors the Windows-side plugin patches (SensorType 12). Run inside WSL as:
#   python3 /mnt/d/A_Code/MyProject/BeimingSim/Content/Python/patch_wsl_airlib_raycast.py
import io
import sys

AIRLIB = "/root/flylab/Cosys-AirSim/AirLib"

def patch(path, replacements, required=True):
    with io.open(path, encoding="utf-8") as f:
        text = f.read()
    for old, new in replacements:
        if old not in text:
            if required:
                print(f"ANCHOR NOT FOUND in {path}:\n{old}")
                sys.exit(1)
            continue
        if new in text:
            print(f"skip (already patched): {path}")
            continue
        text = text.replace(old, new, 1)
    with io.open(path, "w", encoding="utf-8") as f:
        f.write(text)
    print(f"patched: {path}")

# 1. SensorBase.hpp: enum value
patch(f"{AIRLIB}/include/sensors/SensorBase.hpp", [(
    "            Wifi = 11\n        };",
    "            Wifi = 11,\n"
    "            // BEIMING patch: 自研碰撞射线雷达（Windows 端 UE 插件实现，本端仅客户端解析/RPC）\n"
    "            RaycastLidar = 12\n        };",
)])

# 2. AirSimSettings.hpp: setting struct + createSensorSetting case
patch(f"{AIRLIB}/include/common/AirSimSettings.hpp", [
    (
        "        struct GPULidarSetting : SensorSetting\n        {\n        };",
        "        struct GPULidarSetting : SensorSetting\n"
        "        {\n"
        "        };\n\n"
        "        // BEIMING patch: 自研碰撞射线雷达传感器类型（SensorType 12）\n"
        "        struct RaycastLidarSetting : SensorSetting\n"
        "        {\n"
        "        };",
    ),
    (
        "            case SensorBase::SensorType::GPULidar:\n"
        "                sensor_setting = std::unique_ptr<SensorSetting>(new GPULidarSetting());\n"
        "                break;",
        "            case SensorBase::SensorType::GPULidar:\n"
        "                sensor_setting = std::unique_ptr<SensorSetting>(new GPULidarSetting());\n"
        "                break;\n"
        "            // BEIMING patch: 自研碰撞射线雷达传感器类型\n"
        "            case SensorBase::SensorType::RaycastLidar:\n"
        "                sensor_setting = std::unique_ptr<SensorSetting>(new RaycastLidarSetting());\n"
        "                break;",
    ),
])

# 3. CommonStructs.hpp: RaycastLidarData after GPULidarData struct (insert after its closing brace)
path = f"{AIRLIB}/include/common/CommonStructs.hpp"
with io.open(path, encoding="utf-8") as f:
    text = f.read()
if "struct RaycastLidarData" in text:
    print(f"skip (already patched): {path}")
else:
    start = text.index("    struct GPULidarData {")
    end = text.index("\n    };", start)
    end = text.index("};", end) + 2  # closing brace + trailing semicolon
    insertion = (
        "\n\n"
        "    // BEIMING patch: 自研碰撞射线雷达（UE SceneQuery 射线，非渲染深度路线）。\n"
        "    // point_cloud 每 5 个 float 一个点：x, y, z（传感器系 NED，米）+\n"
        "    // rgb（0xRRGGBB 打包进 float，groundtruth 关闭时为 0）+ intensity；\n"
        "    // 未命中点补 5 个 0，与 GPULidarData 布局保持一致。\n"
        "    struct RaycastLidarData {\n\n"
        "        TTimePoint time_stamp = 0;\n"
        "        vector<real_T> point_cloud;\n"
        "        Pose pose;\n\n"
        "        RaycastLidarData()\n"
        "        {}\n"
        "    };"
    )
    text = text[:end] + insertion + text[end:]
    with io.open(path, "w", encoding="utf-8") as f:
        f.write(text)
    print(f"patched: {path}")

# 4. RpcLibAdaptorsBase.hpp: adaptor after GPULidarData struct
path = f"{AIRLIB}/include/api/RpcLibAdaptorsBase.hpp"
with io.open(path, encoding="utf-8") as f:
    text = f.read()
if "struct RaycastLidarData" in text:
    print(f"skip (already patched): {path}")
else:
    start = text.index("        struct GPULidarData {")
    end = text.index("\n        };", start)
    end = text.index("};", end) + 2  # closing brace + trailing semicolon
    insertion = (
        "\n\n"
        "        // BEIMING patch: 自研碰撞射线雷达数据序列化\n"
        "        struct RaycastLidarData {\n\n"
        "            msr::airlib::TTimePoint time_stamp;    // timestamp\n"
        "            std::vector<float> point_cloud;        // data\n\n"
        "            Pose pose;\n\n"
        "            MSGPACK_DEFINE_MAP(time_stamp, point_cloud, pose);\n\n"
        "            RaycastLidarData()\n"
        "            {}\n\n"
        "            RaycastLidarData(const msr::airlib::RaycastLidarData& s)\n"
        "            {\n"
        "                time_stamp = s.time_stamp;\n"
        "                point_cloud = s.point_cloud;\n\n"
        "                //TODO: remove bug workaround for https://github.com/rpclib/rpclib/issues/152\n"
        "                if (point_cloud.size() == 0)\n"
        "                    point_cloud.push_back(0);\n"
        "                pose = s.pose;\n"
        "            }\n\n"
        "            msr::airlib::RaycastLidarData to() const\n"
        "            {\n"
        "                msr::airlib::RaycastLidarData d;\n\n"
        "                d.time_stamp = time_stamp;\n"
        "                d.point_cloud = point_cloud;\n"
        "                d.pose = pose.to();\n\n"
        "                return d;\n"
        "            }\n"
        "        };"
    )
    text = text[:end] + insertion + text[end:]
    with io.open(path, "w", encoding="utf-8") as f:
        f.write(text)
    print(f"patched: {path}")

# 5. RpcLibClientBase.hpp / .cpp: client method
patch(f"{AIRLIB}/include/api/RpcLibClientBase.hpp", [(
    '        msr::airlib::GPULidarData getGPULidarData(const std::string& lidar_name = "", const std::string& vehicle_name = "") const;',
    '        msr::airlib::GPULidarData getGPULidarData(const std::string& lidar_name = "", const std::string& vehicle_name = "") const;\n\n'
    "        // BEIMING patch: 自研碰撞射线雷达客户端 API\n"
    '        msr::airlib::RaycastLidarData getRaycastLidarData(const std::string& lidar_name = "", const std::string& vehicle_name = "") const;',
)])
patch(f"{AIRLIB}/src/api/RpcLibClientBase.cpp", [(
    '            return pimpl_->client.call("getGPULidarData", lidar_name, vehicle_name).as<RpcLibAdaptorsBase::GPULidarData>().to();\n'
    "        }",
    '            return pimpl_->client.call("getGPULidarData", lidar_name, vehicle_name).as<RpcLibAdaptorsBase::GPULidarData>().to();\n'
    "        }\n\n"
    "        // BEIMING patch: 自研碰撞射线雷达客户端 API\n"
    "        msr::airlib::RaycastLidarData RpcLibClientBase::getRaycastLidarData(const std::string& lidar_name, const std::string& vehicle_name) const\n"
    "        {\n"
    '            return pimpl_->client.call("getRaycastLidarData", lidar_name, vehicle_name).as<RpcLibAdaptorsBase::RaycastLidarData>().to();\n'
    "        }",
)])

print("ALL AIRLIB PATCHES DONE")
