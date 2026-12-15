#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# scene_output.py —— 场景输出: JSON 清单写入 + matplotlib 预览绘制
# CLI 保存 png、GUI 内嵌画布共用同一套 draw_scene_preview。

import json
import math
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

from scene_core import Box


def default_out_path(params):
    """默认输出路径: 与本模块同目录的 scenes/ 下, scene_s<seed>_d<密度>.json"""
    here = os.path.dirname(os.path.abspath(__file__))
    return os.path.join(here, "scenes",
                        f"scene_s{params['seed']}_d{int(params['density'])}.json")


def build_meta(params, stats):
    sx, sy = params["size"]
    spawn = params["spawn"]
    return {
        "_readme": "障碍清单, 每行一根。坐标单位: 米 (UE 编辑器中 x100 变厘米); 旋转单位: 度; "
                   "z 为障碍底部高度 (地面=0)。统一字段: length/width (圆柱两者相等, 即直径) + height; "
                   "方体 length 沿 yaw 方向。type=beam 为横梁: length 沿 yaw 方向, height 为截面厚度, "
                   "z 为梁底高度, pitch 为斜梁俯仰角, 两端嵌入所连接的竖直障碍。"
                   "UE 摆放: 网格体 pivot 在中心时, 竖直障碍位置 z = (高/2)×100; "
                   "横梁位置 z = (z + height/2)×100, 带 pitch 时用 UE 旋转对齐两端。",
        "seed": params["seed"],
        "size_m": [sx, sy],
        "height_m": params["height"],
        "density_target_pct": params["density"],
        "density_achieved_pct": round(stats["achieved"], 2),
        "robot_r_m": params["robot_r"],
        "min_gap_m": params["min_gap"],
        "min_gap_realized_m": round(stats["gap_min"], 2),
        "counts": {"cylinder": stats["n_cyl"], "cube": stats["n_box"],
                   "beam": stats.get("n_beam", 0), "total": stats["total"]},
        "spawn_m": [spawn[0], spawn[1]],
        "goals_m": [[round(g[0], 2), round(g[1], 2)] for g in stats["goals"]],
        "connectivity": f"OK: 出生点->4目标 BFS 可通行 (膨胀 {stats['conn_margin']}m)",
    }


def write_scene_json(out_path, params, obs, stats):
    """meta 平铺在前, obstacles 一行一根 (便于 UE 逐根对照摆放)"""
    os.makedirs(os.path.dirname(os.path.abspath(out_path)) or ".", exist_ok=True)
    meta = build_meta(params, stats)
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("{\n")
        for key, val in meta.items():
            f.write(f'  "{key}": {json.dumps(val, ensure_ascii=False)},\n')
        f.write('  "obstacles": [\n')
        for idx, (o, info) in enumerate(obs):
            kind, sizedict, h = info[0], info[1], info[2]
            extra = info[3] if len(info) > 3 else None   # beam 专有: z / pitch_deg
            rec = {"id": idx + 1, "type": kind}
            rec.update(sizedict)
            rec["height"] = h
            rec["x"] = round(o.x, 2)
            rec["y"] = round(o.y, 2)
            rec["z"] = extra["z"] if extra else 0.0      # beam: 梁底高度; 竖直: 0
            rec["roll"] = 0.0
            rec["pitch"] = extra["pitch_deg"] if extra else 0.0
            rec["yaw"] = round(math.degrees(o.yaw), 1) if isinstance(o, Box) else 0.0
            comma = "," if idx < len(obs) - 1 else ""
            f.write("    " + json.dumps(rec, ensure_ascii=False) + comma + "\n")
        f.write("  ]\n}\n")
    return out_path


def draw_scene_preview(fig, params, obs, stats):
    """在给定 figure 上绘制俯视预览 (CLI 与 GUI 共用)"""
    from matplotlib.patches import Circle
    from scene_core import Cylinder
    sx, sy = params["size"]
    hx, hy = sx / 2.0, sy / 2.0
    spawn = params["spawn"]

    fig.clf()
    ax = fig.add_subplot(111)
    for o, info in obs:
        kind, h = info[0], info[2]
        if kind == "beam":
            # 横梁: 绿色矩形 (空中特征, 与竖直障碍区分)
            ax.add_patch(plt.Polygon(o.verts, fill=False, color="tab:green", lw=2, ls="--"))
            continue
        if isinstance(o, Cylinder):
            ax.add_patch(Circle((o.x, o.y), o.r, fill=True, alpha=0.4 + 0.06 * h / 10,
                                color="tab:blue", lw=0.5))
        else:
            # 直接用 4 个顶点画多边形: 与数据几何完全一致
            ax.add_patch(plt.Polygon(o.verts, fill=True, alpha=0.4 + 0.06 * h / 10,
                                     color="tab:orange", lw=0.5))
    ax.add_patch(Circle(spawn, params["spawn_clear"], fill=False, color="green", lw=2))
    ax.plot(*spawn, "g*", ms=18, label="spawn")
    for g in stats["goals"]:
        ax.add_patch(Circle(g, params["goal_clear"], fill=False, color="red", lw=1.5, ls="--"))
        ax.plot(*g, "rx", ms=10)
    ax.set_xlim(-hx, hx); ax.set_ylim(-hy, hy); ax.set_aspect("equal")
    ax.grid(alpha=0.3); ax.legend()
    ax.set_title(f"seed={params['seed']} density={stats['achieved']:.1f}% "
                 f"cyl={stats['n_cyl']} cube={stats['n_box']} beam={stats.get('n_beam', 0)} "
                 f"min_gap={stats['gap_min']:.2f}m\n"
                 f"blue=cylinder(darker=taller) orange=cube green-dashed=beam(overhead) "
                 f"green=spawn-clear red=goal-clear")
    fig.tight_layout()


def save_preview_png(png_path, params, obs, stats):
    fig = plt.figure(figsize=(10, 10))
    draw_scene_preview(fig, params, obs, stats)
    fig.savefig(png_path, dpi=120)
    plt.close(fig)
