# -*- coding: utf-8 -*-
# ue_spawn_scene.py —— 在 UE 编辑器内批量生成避障基准场景 (读 scene JSON)
#
# 用法 (Windows 侧, UE 编辑器内):
#   1. 把 scene JSON 和本脚本拷到 Windows 任意目录;
#   2. 修改下方 SCENE_JSON 为 JSON 的实际路径;
#   3. UE: Edit -> Plugins 启用 "Python Editor Script Plugin", 重启编辑器;
#   4. Output Log 面板切到 Python (或 Tools -> Execute Python Script), 执行本脚本;
#   5. 完成后 Outliner 出现 obs_1 ... obs_N (Scenes 分组), File -> Save All 保存关卡。
#
# 坐标映射 (依据 flylab airsim_odom.cpp 的 NED->ENU 转换链):
#   JSON(米, x东/y北/z上) -> UE(厘米): UE_X = y*100, UE_Y = x*100, UE_Z = z*100
#   即 x/y 轴互换! JSON 的 z 是障碍底部高度(地面=0), 网格体 pivot 在中心时 UE_Z 需加半高。
#   旋转: 方体 JSON yaw -> UE yaw = 90 - yaw (绕 +Z); 随机场景下朝向手性差异不影响统计,
#         摆完飞一圈对比即可确认。
#
# 摆放后务必做一次核对: 起飞悬停, 对比 /airsim/odom 的 (x,y) 与无人机在 UE 中的位置,
# 若方向镜像/互换, 检查 PlayerStart 与世界原点的相对位置是否为 0。

import json
import math
import unreal

# ---------------- 配置 ----------------
SCENE_JSON = r"d:\A_Code\MyProject\BeimingSim\Content\Python\gen_scene\scenes\scene_s42_d10.json"   # <- 改成你的 JSON 路径
CYL_MESH   = "/Engine/BasicShapes/Cylinder"     # 引擎自带圆柱 (轴向 +Z)
CUBE_MESH  = "/Engine/BasicShapes/Cube"         # 引擎自带方体
FOLDER     = "Scenes"                           # Outliner 里的分组名
# -------------------------------------

M_TO_CM = 100.0


def mesh_size_cm(static_mesh):
    """网格体局部包围盒三轴尺寸 (厘米)"""
    box = static_mesh.get_bounding_box()
    size = box.max - box.min
    return size.x, size.y, size.z


def main(scene_json=None, cyl_mesh=None, cube_mesh=None, folder=None, clear_first=True):
    """所有配置均可运行时覆盖。两种用法:
       1. 直接执行本文件: 用下方模块常量生成;
       2. UE 控制台带参调用 (推荐, 免改文件):
            import ue_spawn_scene
            ue_spawn_scene.main(scene_json=r"d:\\...\\scene_x.json", folder="Scenes2")
          (import 会先按默认配置跑一遍; 只想带参跑的话把文件末尾的 main() 注释掉)"""
    scene_json = scene_json or SCENE_JSON
    cyl_mesh = cyl_mesh or CYL_MESH
    cube_mesh = cube_mesh or CUBE_MESH
    folder = folder or FOLDER

    with open(scene_json, "r", encoding="utf-8") as f:
        data = json.load(f)

    cyl = unreal.EditorAssetLibrary.load_asset(cyl_mesh)
    cube = unreal.EditorAssetLibrary.load_asset(cube_mesh)
    if cyl is None or cube is None:
        unreal.log_error("找不到 /Engine/BasicShapes 网格体, 请确认路径")
        return
    cyl_dim = mesh_size_cm(cyl)   # 引擎圆柱: 直径100 x 高200 (cm), 以实际包围盒为准
    cube_dim = mesh_size_cm(cube)  # 引擎方体: 100 x 100 x 100 (cm)

    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if actors is None:
        unreal.log_error("获取 EditorActorSubsystem 失败 (需 UE5)")
        return

    n_ok, n_fail = 0, 0

    # 重跑前清空上次生成的场景 (按标签前缀 obs_ / spawn_marker 识别), 避免叠放两份
    if clear_first:
        n_del = 0
        for a in actors.get_all_level_actors():
            label = a.get_actor_label()
            if label.startswith("obs_") or label == "spawn_marker":
                actors.destroy_actor(a)
                n_del += 1
        if n_del:
            unreal.log(f'[ue_spawn_scene] 已清除上次生成的 {n_del} 个 actor')

    for o in data["obstacles"]:
        try:
            if o["type"] == "cylinder":
                mesh, dim = cyl, cyl_dim
                # 引擎自带 Cylinder 轴向沿 Z (直立), 无需额外旋转;
                # 直径 -> 局部 X/Y, 高度 -> 局部 Z
                sx = o["length"] * M_TO_CM / dim[0]   # 直径
                sy = o["width"] * M_TO_CM / dim[1]    # 直径
                sz = o["height"] * M_TO_CM / dim[2]   # 高度
            else:
                mesh, dim = cube, cube_dim
                sx = o["length"] * M_TO_CM / dim[0]
                sy = o["width"] * M_TO_CM / dim[1]
                sz = o["height"] * M_TO_CM / dim[2]
                # 斜横梁 pitch 在下方 rot 处处理 (UE 取相反数);
                # 梁中心高度由下方包围盒贴底吸附自动校正 (斜梁 bbox 最低点 = z 字段)。

            # 位置: UE_X = y*100, UE_Y = x*100; z 底部抬高半高 (pivot 居中)
            loc = unreal.Vector(
                o["y"] * M_TO_CM,
                o["x"] * M_TO_CM,
                (o["z"] + o["height"] / 2.0) * M_TO_CM,
            )
            ue_yaw = 90.0 - o.get("yaw", 0.0)
            # unreal.Rotator 参数顺序: (roll, pitch, yaw)。
            # UE pitch: 横梁取 JSON pitch 的相反数 (JSON 正 = B 端抬高 nose up, UE 正 = nose down),
            # 其余类型直接透传 (JSON 里恒为 0)。
            json_pitch = o.get("pitch", 0.0)
            ue_pitch = -json_pitch if o["type"] == "beam" else json_pitch
            rot = unreal.Rotator(o.get("roll", 0.0), ue_pitch, ue_yaw)

            actor = actors.spawn_actor_from_object(mesh, loc, rot)
            if actor is None:
                n_fail += 1
                continue
            actor.set_actor_scale3d(unreal.Vector(sx, sy, sz))
            actor.set_actor_label(f'obs_{o["id"]:03d}_{o["type"]}')
            actor.set_folder_path(folder)
            actor.set_mobility(unreal.ComponentMobility.STATIC)
            # 不假设网格体 pivot 居中: 读实际世界包围盒, 把底面精确吸附到 o["z"]。
            # 单独 try: 即使 5.8 返回值结构变化也不影响标签/归组
            try:
                res = actor.get_actor_bounds()
                origin, extent = res[0], res[1]  # 兼容 (origin, extent[, valid]) 等返回结构
                bottom = origin.z - extent.z
                delta_z = o["z"] * M_TO_CM - bottom
                if abs(delta_z) > 0.01:
                    actor.set_actor_location(unreal.Vector(
                        origin.x, origin.y, origin.z + delta_z), False, True)
            except Exception as e2:
                unreal.log_warning(f'obs_{o["id"]} 贴地吸附失败({e2}), 已按 pivot 居中假设摆放')
            n_ok += 1
        except Exception as e:
            n_fail += 1
            unreal.log_warning(f'obs_{o.get("id")} 生成失败: {e}')

    # 出生点标记 (绿球, 直径0.4m)
    spawn = data.get("spawn_m", [0.0, 0.0])
    sph = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Sphere")
    if sph is not None:
        s = actors.spawn_actor_from_object(
            sph, unreal.Vector(spawn[1] * M_TO_CM, spawn[0] * M_TO_CM, 200.0),
            unreal.Rotator(0, 0, 0))
        if s:
            s.set_actor_scale3d(unreal.Vector(0.4, 0.4, 0.4))
            s.set_actor_label("spawn_marker")
            s.set_folder_path(folder)

    unreal.log(f'[ue_spawn_scene] 完成: 成功 {n_ok} / 失败 {n_fail} (JSON 共 {len(data["obstacles"])} 根)。'
               f'记得 File -> Save All 保存关卡。')


if __name__ == "__main__":
    main()
