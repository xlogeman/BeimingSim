#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# scene_gui.py —— 场景生成交互界面 (Tkinter + matplotlib 内嵌预览)
#
# 左侧: 参数输入框; 右侧: 俯视预览图。
# 点击"生成场景"后才开始计算 (线程中执行, 不卡界面), 只更新预览;
# 满意后点"保存"才写入默认路径 (gen_scene/scenes/scene_s<seed>_d<密度>.json)。
#
# 运行: python scene_gui.py

import threading
import tkinter as tk
from tkinter import messagebox, ttk

import matplotlib
matplotlib.use("TkAgg")
from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg
from matplotlib.figure import Figure

from scene_core import generate_scene, DEFAULT_PARAMS, ROBOT_R_DEFAULT
from scene_output import default_out_path, write_scene_json, draw_scene_preview, save_preview_png

# 参数表: (key, 显示名, 默认值) —— 顺序即界面自上而下的排布
FIELDS = [
    ("seed", "随机种子 seed", DEFAULT_PARAMS["seed"]),
    ("density", "密度: 足印面积占比 (%)", DEFAULT_PARAMS["density"]),
    ("min_gap", "最小间隙 (m)", DEFAULT_PARAMS["min_gap"]),
    ("cyl_ratio", "圆柱比例 0~1 (其余方体)", DEFAULT_PARAMS["cyl_ratio"]),
    ("size_x", "场地长 size_x (m)", DEFAULT_PARAMS["size"][0]),
    ("size_y", "场地宽 size_y (m)", DEFAULT_PARAMS["size"][1]),
    ("height", "场景限高 (m)", DEFAULT_PARAMS["height"]),
    ("boundary", "边界无障碍带宽 (m)", DEFAULT_PARAMS["boundary"]),
    ("spawn_x", "出生点 x (m)", DEFAULT_PARAMS["spawn"][0]),
    ("spawn_y", "出生点 y (m)", DEFAULT_PARAMS["spawn"][1]),
    ("spawn_clear", "出生点净空半径 (m)", DEFAULT_PARAMS["spawn_clear"]),
    ("goal_clear", "目标点净空半径 (m)", DEFAULT_PARAMS["goal_clear"]),
    ("robot_r", "机器人半径 robot_r (m)", ROBOT_R_DEFAULT),
    ("beam_n", "横梁邻居数上限 (0~5)", DEFAULT_PARAMS["beam_n"]),
]

# 场景类型下拉框: (显示文本, mode 值)
MODE_CHOICES = [
    ("仅竖直障碍 (原样)", "vertical"),
    ("竖直+横梁 (同高)", "beam_same"),
    ("竖直+横梁 (斜梁)", "beam_tilt"),
]


class SceneGUI:
    def __init__(self, root):
        self.root = root
        root.title("避障基准场景生成器")
        self.entries = {}
        self.last_result = None
        self.busy = False
        # 左侧面板字体调大
        style = ttk.Style()
        style.configure("TLabel", font=("Microsoft YaHei", 12))
        style.configure("TButton", font=("Microsoft YaHei", 12))
        style.configure("TEntry", font=("Microsoft YaHei", 12))
        style.configure("TCombobox", font=("Microsoft YaHei", 12))
        self.root.option_add("*TCombobox*Listbox.font", ("Microsoft YaHei", 12))
        self.root.geometry("1380x820")
        self._build_left()
        self._build_right()

    # ---------------- 左侧参数面板 ----------------
    def _build_left(self):
        left = ttk.Frame(self.root, padding=10)
        left.pack(side="left", fill="y")

        ttk.Label(left, text="场景参数", font=("Microsoft YaHei", 14, "bold")).pack(anchor="w", pady=(0, 8))

        form = ttk.Frame(left)
        form.pack(fill="x")
        for row, (key, label, default) in enumerate(FIELDS):
            ttk.Label(form, text=label, width=21).grid(row=row, column=0, sticky="w", pady=2)
            var = tk.StringVar(value=str(default))
            ttk.Entry(form, textvariable=var, width=10,
                      font=("Microsoft YaHei", 12)).grid(row=row, column=1, padx=6, pady=2)
            self.entries[key] = var

        # 场景类型下拉框
        row = len(FIELDS)
        ttk.Label(form, text="场景类型", width=21).grid(row=row, column=0, sticky="w", pady=2)
        self.mode_var = tk.StringVar(value=MODE_CHOICES[0][0])
        ttk.Combobox(form, textvariable=self.mode_var, state="readonly", width=16,
                     font=("Microsoft YaHei", 12),
                     values=[txt for txt, _ in MODE_CHOICES]).grid(row=row, column=1, padx=6, pady=2,
                                                                   sticky="ew")
        form.columnconfigure(1, weight=1)

        self.gen_btn = ttk.Button(left, text="生成", command=self.on_generate)
        self.gen_btn.pack(fill="x", pady=(16, 6))
        self.save_btn = ttk.Button(left, text="保存", command=self.on_save,
                                   state="disabled")
        self.save_btn.pack(fill="x")
        ttk.Button(left, text="换seed", command=self.on_random_seed).pack(fill="x", pady=(6, 0))

        self.status_var = tk.StringVar(value="调整参数后点击「生成」预览, 满意再「保存」")
        ttk.Label(left, textvariable=self.status_var, wraplength=260, justify="left",
                  font=("Microsoft YaHei", 11)).pack(anchor="w", pady=(12, 0))

    def _build_right(self):
        right = ttk.Frame(self.root)
        right.pack(side="left", fill="both", expand=True)
        self.fig = Figure(figsize=(7, 7), dpi=100)
        self.canvas = FigureCanvasTkAgg(self.fig, master=right)
        self.canvas.get_tk_widget().pack(fill="both", expand=True)

    # ---------------- 交互动作 ----------------
    def on_random_seed(self):
        import random
        self.entries["seed"].set(str(random.randint(1, 999999)))

    def _read_params(self):
        vals = {}
        for key, label, _ in FIELDS:
            raw = self.entries[key].get().strip()
            try:
                vals[key] = int(raw) if key == "seed" else float(raw)
            except ValueError:
                raise ValueError(f"「{label}」不是有效数字: {raw!r}")
        if vals["size_x"] <= 0 or vals["size_y"] <= 0:
            raise ValueError("场地长宽必须为正数")
        if not (0.0 <= vals["cyl_ratio"] <= 1.0):
            raise ValueError("圆柱比例须在 0~1 之间")
        if not (0 <= int(vals["beam_n"]) <= 5):
            raise ValueError("横梁邻居数上限须在 0~5 之间")
        mode = dict((txt, m) for txt, m in MODE_CHOICES)[self.mode_var.get()]
        return dict(
            seed=vals["seed"],
            size=(vals["size_x"], vals["size_y"]),
            height=vals["height"],
            density=vals["density"],
            cyl_ratio=vals["cyl_ratio"],
            min_gap=vals["min_gap"],
            robot_r=vals["robot_r"],
            boundary=vals["boundary"],
            spawn=(vals["spawn_x"], vals["spawn_y"]),
            spawn_clear=vals["spawn_clear"],
            goal_clear=vals["goal_clear"],
            mode=mode,
            beam_n=int(vals["beam_n"]),
        )

    def on_generate(self):
        if self.busy:
            return
        try:
            params = self._read_params()
        except ValueError as e:
            messagebox.showerror("参数错误", str(e))
            return
        self.busy = True
        self.gen_btn.state(["disabled"])
        self.save_btn.state(["disabled"])
        self.status_var.set("生成中……")
        threading.Thread(target=self._worker, args=(params,), daemon=True).start()

    def _worker(self, params):
        try:
            obs, stats, params = generate_scene(params)
            self.root.after(0, self._done, params, obs, stats, None)
        except Exception as e:
            self.root.after(0, self._done, None, None, None, e)

    def _done(self, params, obs, stats, err):
        self.busy = False
        self.gen_btn.state(["!disabled"])
        if err is not None:
            self.status_var.set(f"生成失败: {err}")
            messagebox.showerror("生成失败", str(err))
            return
        self.last_result = (params, obs, stats)
        draw_scene_preview(self.fig, params, obs, stats)
        self.canvas.draw()
        self.save_btn.state(["!disabled"])
        self.status_var.set(
            f"预览完成! 障碍 {stats['total']} 根 (圆柱 {stats['n_cyl']} / 方体 {stats['n_box']}"
            f" / 横梁 {stats.get('n_beam', 0)})\n"
            f"面积占比 {stats['achieved']:.2f}% (目标 {params['density']}%), "
            f"最小间隙 {stats['gap_min']:.2f} m\n连通性: 出生点→4目标 BFS 可通行\n"
            "满意请点「保存」")

    def on_save(self):
        if self.last_result is None:
            return
        params, obs, stats = self.last_result
        try:
            json_path = default_out_path(params)
            write_scene_json(json_path, params, obs, stats)
            png_path = json_path.replace(".json", "_preview.png")
            save_preview_png(png_path, params, obs, stats)
        except Exception as e:
            messagebox.showerror("保存失败", str(e))
            return
        self.status_var.set(f"已保存:\nJSON: {json_path}\n图片: {png_path}")


def main():
    root = tk.Tk()
    try:
        ttk.Style().theme_use("clam")
    except tk.TclError:
        pass
    SceneGUI(root)
    root.mainloop()


if __name__ == "__main__":
    main()
