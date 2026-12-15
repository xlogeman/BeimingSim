#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# gen_benchmark_scene.py —— 避障基准场景生成器 CLI 入口
# 算法在 scene_core.py, 输出在 scene_output.py; 交互界面请运行 scene_gui.py。
#
# 用法示例:
#   python gen_benchmark_scene.py --seed 42 --density 10
#   python gen_benchmark_scene.py --seed 7 --size 100 100 --density 15 --min-gap 2.0

import argparse

from scene_core import generate_scene, ROBOT_R_DEFAULT
from scene_output import default_out_path, write_scene_json, save_preview_png


def main():
    ap = argparse.ArgumentParser(description="随机避障基准场景生成器")
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--size", type=float, nargs=2, default=[80.0, 80.0], help="场地长宽 (m)")
    ap.add_argument("--height", type=float, default=10.0, help="场景限高 (m)")
    ap.add_argument("--density", type=float, default=10.0, help="障碍足印面积占比目标 (%%)")
    ap.add_argument("--cyl-ratio", type=float, default=0.5, help="圆柱比例 (其余为方体)")
    ap.add_argument("--min-gap", type=float, default=1.8, help="障碍间最小间隙 (m)")
    ap.add_argument("--robot-r", type=float, default=ROBOT_R_DEFAULT)
    ap.add_argument("--boundary", type=float, default=2.0, help="四周无障碍带宽 (m)")
    ap.add_argument("--spawn", type=float, nargs=2, default=[0.0, 0.0], help="出生点 (场地中心)")
    ap.add_argument("--spawn-clear", type=float, default=5.0, help="出生点净空半径 (m)")
    ap.add_argument("--goal-clear", type=float, default=3.0, help="目标点净空半径 (m)")
    ap.add_argument("--out", default=None, help="输出 json 路径 (默认同目录 scenes/scene_s<seed>_d<密度>.json)")
    ap.add_argument("--mode", choices=["vertical", "beam_same", "beam_tilt"], default="vertical",
                    help="场景类型: vertical=仅竖直 / beam_same=横梁同高 / beam_tilt=斜横梁")
    ap.add_argument("--beam-n", type=int, default=2,
                    help="每个障碍采样横梁邻居数上限 0~5 (实际每根随机取 k∈[0,上限])")
    ap.add_argument("--beam-clear", type=float, default=1.5, help="横梁底部最低高度 (m)")
    args = ap.parse_args()

    params = dict(
        seed=args.seed,
        size=tuple(args.size),
        height=args.height,
        density=args.density,
        cyl_ratio=args.cyl_ratio,
        min_gap=args.min_gap,
        robot_r=args.robot_r,
        boundary=args.boundary,
        spawn=tuple(args.spawn),
        spawn_clear=args.spawn_clear,
        goal_clear=args.goal_clear,
        mode=args.mode,
        beam_n=args.beam_n,
        beam_clear=args.beam_clear,
    )

    try:
        obs, stats, params = generate_scene(params)
    except RuntimeError as e:
        raise SystemExit(str(e))

    out_path = args.out or default_out_path(params)
    write_scene_json(out_path, params, obs, stats)
    png = out_path.replace(".json", "_preview.png")
    try:
        save_preview_png(png, params, obs, stats)
        print(f"预览图: {png}")
    except Exception as e:
        print(f"(预览图跳过: {e})")

    print(f"场景 JSON: {out_path}")
    print(f"  障碍数: {stats['total']} (圆柱 {stats['n_cyl']} / 方体 {stats['n_box']})")
    print(f"  面积占比: 目标 {params['density']}% -> 实际 {stats['achieved']:.2f}%")
    print(f"  最小间隙: {stats['gap_min']:.2f} m (要求 >= {params['min_gap']})")
    print(f"  连通性: 出生点 -> 4 目标 BFS 全部可通行")


if __name__ == "__main__":
    main()
