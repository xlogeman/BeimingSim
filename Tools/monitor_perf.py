# -*- coding: utf-8 -*-
"""
BeimingSim 性能监控脚本
======================
用途：监控打包版/PIE 的 UE 进程资源占用并按秒采样记录到 CSV，
用于分析"反复切换机型后越来越卡"的问题。

依赖：
    pip install psutil
    （可选，NVIDIA 显卡）pip install nvidia-ml-py   -> 能额外记录 GPU 利用率/显存

用法：
    python monitor_perf.py                    # 自动查找 UE 进程
    python monitor_perf.py --proc beimingsim  # 指定进程名关键字（不区分大小写）
    python monitor_perf.py --out perf.csv     # 指定输出文件

操作：
    - 脚本启动后开始按秒采样
    - 每切一次机型，切到本窗口按回车 + 回车（输入 s 也可）打一个"切换"标记
    - 输入 q + 回车 或 Ctrl+C 结束，CSV 自动保存
"""
import argparse
import csv
import os
import sys
import threading
import time
from datetime import datetime

import psutil

# ---------- 可选 GPU 支持（NVIDIA） ----------
GPU_AVAILABLE = False
try:
    import pynvml
    pynvml.nvmlInit()
    GPU_AVAILABLE = True
except Exception:
    pass

# 自动查找的进程名关键字（打包版 / 编辑器 / 源码版可执行名都覆盖）
AUTO_KEYWORDS = ("beimingsim", "unrealeditor", "unrealengine", "crashreportclient")


def find_ue_process(keyword):
    """按关键字查找目标进程，返回 psutil.Process 或 None"""
    hits = []
    for p in psutil.process_iter(["name", "pid"]):
        try:
            name = (p.info["name"] or "").lower()
            if keyword.lower() in name:
                hits.append(p)
        except (psutil.NoSuchProcess, psutil.AccessDenied):
            continue
    if not hits:
        return None
    if len(hits) == 1:
        return hits[0]
    # 多个命中时选 CPU 时间最长的（主进程通常最老/最忙）
    best = max(hits, key=lambda p: (p.cpu_times().user + p.cpu_times().system) if p.is_running() else 0)
    return best


class EventMarker(threading.Thread):
    """后台读控制台输入，打事件标记；输入 q 结束"""
    def __init__(self):
        super().__init__(daemon=True)
        self.events = []          # (时刻, 说明)
        self.stop_flag = False

    def run(self):
        while not self.stop_flag:
            try:
                line = input().strip().lower()
            except EOFError:
                break
            if line.startswith("q"):
                self.stop_flag = True
                break
            if line == "" or line.startswith("s"):
                self.events.append((time.time(), "switch"))
                print(f"[标记] 已记录第 {len(self.events)} 次切换  @ {datetime.now():%H:%M:%S}")


def main():
    parser = argparse.ArgumentParser(description="BeimingSim 性能监控")
    parser.add_argument("--proc", default=None, help="目标进程名关键字（默认自动查找 UE 进程）")
    parser.add_argument("--out", default=None, help="输出 CSV 路径（默认 perf_时间戳.csv）")
    parser.add_argument("--interval", type=float, default=1.0, help="采样间隔秒（默认 1.0）")
    args = parser.parse_args()

    keyword = args.proc or "beimingsim"
    proc = find_ue_process(keyword)
    if proc is None:
        # 关键字没找到时退回全部自动关键字逐个试
        for kw in AUTO_KEYWORDS:
            proc = find_ue_process(kw)
            if proc is not None:
                break
    if proc is None:
        print("未找到 UE 进程，请先启动游戏，或用 --proc 指定进程名关键字，例如：")
        print("  python monitor_perf.py --proc beimingsim")
        sys.exit(1)

    proc_name = proc.info["name"] if proc.info.get("name") else proc.name()
    print(f"目标进程: {proc_name} (PID {proc.pid})")
    print(f"GPU 监控: {'已启用 (NVIDIA)' if GPU_AVAILABLE else '不可用（未检测到 NVIDIA 驱动，跳过）'}")

    out_path = args.out or f"perf_{datetime.now():%Y%m%d_%H%M%S}.csv"
    marker = EventMarker()
    marker.start()

    print("-" * 60)
    print("开始采样，每 %.1f 秒一次。" % args.interval)
    print("每切一次机型：切到本窗口按回车打标记；输入 q 或 Ctrl+C 结束。")
    print("-" * 60)

    gpu_handle = pynvml.nvmlDeviceGetHandleByIndex(0) if GPU_AVAILABLE else None

    # 记录列：切换序号事件、进程指标、系统指标、GPU 指标
    header = [
        "time", "event", "switch_no",
        "proc_cpu_pct", "proc_rss_mb", "proc_threads", "proc_handles",
        "sys_cpu_pct", "sys_mem_used_mb", "sys_mem_pct",
        "gpu_util_pct", "gpu_mem_used_mb",
    ]
    rows = []
    start_ts = time.time()
    sample_count = 0

    try:
        while not marker.stop_flag:
            row = {
                "time": datetime.now().strftime("%H:%M:%S.%f")[:-3],
                "event": "",
                "switch_no": 0,
                "proc_cpu_pct": "", "proc_rss_mb": "", "proc_threads": "",
                "proc_handles": "", "sys_cpu_pct": "", "sys_mem_used_mb": "",
                "sys_mem_pct": "", "gpu_util_pct": "", "gpu_mem_used_mb": "",
            }

            try:
                with proc.oneshot():
                    # cpu_percent(interval=None) 相对上次调用；首调用置零预热
                    cpu = proc.cpu_percent(interval=None)
                    mem = proc.memory_info()
                    row["proc_cpu_pct"] = round(cpu, 1)
                    row["proc_rss_mb"] = round(mem.rss / 1048576.0, 1)
                    row["proc_threads"] = proc.num_threads()
                    row["proc_handles"] = proc.num_handles() if os.name == "nt" else proc.num_fds()
            except (psutil.NoSuchProcess, psutil.AccessDenied):
                print("[警告] 目标进程已退出，自动结束")
                break

            row["sys_cpu_pct"] = psutil.cpu_percent(interval=None)
            sys_mem = psutil.virtual_memory()
            row["sys_mem_used_mb"] = round(sys_mem.used / 1048576.0, 1)
            row["sys_mem_pct"] = sys_mem.percent

            if GPU_AVAILABLE and gpu_handle is not None:
                try:
                    util = pynvml.nvmlDeviceGetUtilizationRates(gpu_handle)
                    meminfo = pynvml.nvmlDeviceGetMemoryInfo(gpu_handle)
                    row["gpu_util_pct"] = util.gpu
                    row["gpu_mem_used_mb"] = round(meminfo.used / 1048576.0, 1)
                except Exception:
                    pass

            # 归属本采样周期内打的"切换"标记
            pending = [e for e in marker.events if e[0] > start_ts]
            if pending:
                latest_no = len(pending)
                row["event"] = "switch"
                row["switch_no"] = latest_no

            rows.append(row)
            sample_count += 1

            # 控制台轻量回显（每 10 秒一条，避免刷屏）
            if sample_count % 10 == 0:
                print(f"[{row['time']}] CPU {row['proc_cpu_pct']}% | 内存 {row['proc_rss_mb']} MB | "
                      f"线程 {row['proc_threads']} | 句柄 {row['proc_handles']} | GPU {row['gpu_util_pct']}%/{row['gpu_mem_used_mb']}MB")

            time.sleep(args.interval)
            start_ts = time.time()
    except KeyboardInterrupt:
        print("\n收到 Ctrl+C，结束采样")

    marker.stop_flag = True

    # ---------- 写 CSV ----------
    with open(out_path, "w", newline="", encoding="utf-8-sig") as f:
        writer = csv.DictWriter(f, fieldnames=header)
        writer.writeheader()
        writer.writerows(rows)

    switches = len(marker.events)
    duration = sum(1 for r in rows) * args.interval
    print("-" * 60)
    print(f"已保存: {os.path.abspath(out_path)}")
    print(f"采样 {len(rows)} 行（约 {duration:.0f} 秒），标记切换 {switches} 次")
    if rows:
        first = rows[0]
        last = rows[-1]
        print("对比  首采样 -> 末采样：")
        for k in ("proc_rss_mb", "proc_threads", "proc_handles", "gpu_mem_used_mb"):
            try:
                print(f"  {k}: {first[k]} -> {last[k]}")
            except Exception:
                pass


if __name__ == "__main__":
    main()
