#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# scene_core.py —— 场景生成核心: 泊松采样 / 障碍几何 / 连通性检查 / 主生成流程
# 纯算法, 不做任何 IO 与 UI; 被 CLI (gen_benchmark_scene.py) 与 GUI (scene_gui.py) 共用。

import math
import random
from collections import deque

ROBOT_R_DEFAULT = 0.4  # flylab SUPER 配置 robot_r


# ---------------- 泊松圆盘采样 (Bridson 2007) ----------------
def poisson_disk(xmin, xmax, ymin, ymax, r_min, rng, k=30):
    """返回 [xmin,xmax]×[ymin,ymax] 内的泊松圆盘采样点, 相邻点间距 >= r_min"""
    cell = r_min / math.sqrt(2.0)
    gw = int(math.ceil((xmax - xmin) / cell))
    gh = int(math.ceil((ymax - ymin) / cell))
    grid = [[None] * gh for _ in range(gw)]
    points = []
    active = []

    def grid_ij(p):
        return int((p[0] - xmin) / cell), int((p[1] - ymin) / cell)

    def too_close(p):
        i, j = grid_ij(p)
        for di in (-2, -1, 0, 1, 2):
            for dj in (-2, -1, 0, 1, 2):
                q = grid[i + di][j + dj] if 0 <= i + di < gw and 0 <= j + dj < gh else None
                if q and (q[0] - p[0]) ** 2 + (q[1] - p[1]) ** 2 < r_min * r_min:
                    return True
        return False

    p0 = (rng.uniform(xmin, xmax), rng.uniform(ymin, ymax))
    points.append(p0)
    active.append(p0)
    i, j = grid_ij(p0)
    grid[i][j] = p0

    while active:
        idx = rng.randrange(len(active))
        p = active[idx]
        found = False
        for _ in range(k):
            ang = rng.uniform(0, 2 * math.pi)
            rad = rng.uniform(r_min, 2 * r_min)
            q = (p[0] + rad * math.cos(ang), p[1] + rad * math.sin(ang))
            if xmin <= q[0] <= xmax and ymin <= q[1] <= ymax and not too_close(q):
                points.append(q)
                active.append(q)
                i, j = grid_ij(q)
                grid[i][j] = q
                found = True
                break
        if not found:
            active.pop(idx)
    return points


# ---------------- 障碍足印几何 (2D, 用于间隙与连通性计算) ----------------
class Cylinder:
    def __init__(self, x, y, r):
        self.x, self.y, self.r = x, y, r

    def bbox(self, infl):
        return (self.x - self.r - infl, self.y - self.r - infl,
                self.x + self.r + infl, self.y + self.r + infl)

    def gap_to(self, o):
        if isinstance(o, Cylinder):
            return math.hypot(self.x - o.x, self.y - o.y) - self.r - o.r
        return o.gap_to(self)  # 圆-方距离对称, 交给方实现

    def covers(self, px, py, infl):
        return math.hypot(px - self.x, py - self.y) <= self.r + infl


class Box:
    def __init__(self, x, y, hw, hl, yaw):
        self.x, self.y, self.hw, self.hl = x, y, hw, hl  # hw: 长/2 (局部x), hl: 宽/2 (局部y)
        self.yaw = yaw
        c, s = math.cos(yaw), math.sin(yaw)
        self.ux, self.uy = c, s          # 局部 x 轴
        self.vx, self.vy = -s, c         # 局部 y 轴
        self.verts = [  # 绕矩形一圈的顺序 (画多边形必须有序; 间隙计算只用顶点集合, 不受顺序影响)
            (x + hw * c + hl * (-s), y + hw * s + hl * c),   # (+hw, +hl)
            (x + hw * c - hl * (-s), y + hw * s - hl * c),   # (+hw, -hl)
            (x - hw * c - hl * (-s), y - hw * s - hl * c),   # (-hw, -hl)
            (x - hw * c + hl * (-s), y - hw * s + hl * c),   # (-hw, +hl)
        ]

    def bbox(self, infl):
        xs = [v[0] for v in self.verts]
        ys = [v[1] for v in self.verts]
        return (min(xs) - infl, min(ys) - infl, max(xs) + infl, max(ys) + infl)

    def _point_dist(self, px, py):
        """点到矩形 (含边界) 的距离; 点在内部返回负的入深代理值"""
        dx, dy = px - self.x, py - self.y
        lx, ly = dx * self.ux + dy * self.uy, dx * self.vx + dy * self.vy
        qx, qy = max(abs(lx) - self.hw, 0.0), max(abs(ly) - self.hl, 0.0)
        if qx == 0.0 and qy == 0.0:  # 内部
            return -(min(self.hw - abs(lx), self.hl - abs(ly)))
        return math.hypot(qx, qy)

    def gap_to(self, o):
        if isinstance(o, Box):
            # 分离凸多边形最近点对必含顶点: 8 顶点对 4 边取最小
            return min(min(self._point_dist(*v) for v in o.verts),
                       min(o._point_dist(*v) for v in self.verts))
        # 圆 vs 矩形: 圆心到矩形距离 - r (内部为负)
        return self._point_dist(o.x, o.y) - o.r

    def covers(self, px, py, infl):
        dx, dy = px - self.x, py - self.y
        lx, ly = dx * self.ux + dy * self.uy, dx * self.vx + dy * self.vy
        return (abs(lx) <= self.hw + infl) and (abs(ly) <= self.hl + infl)


def min_gap_obstacles(obs):
    """全场最小两两间隙 (暴力, n~400 可接受)"""
    best, pair = float("inf"), None
    for i in range(len(obs)):
        for j in range(i + 1, len(obs)):
            g = obs[i].gap_to(obs[j])
            if g < best:
                best, pair = g, (i, j)
    return best, pair


def vertical_only(obs):
    """滤出竖直障碍 (横梁不参与 2D 连通性/间隙统计)"""
    return [o for o, info in obs if info[0] != "beam"]


# ---------------- 横梁 (连接两根竖直障碍的空中水平/斜梁) ----------------
def _radial_extent(o, dx, dy):
    """障碍中心沿单位方向 (dx,dy) 到足印边界的距离"""
    if isinstance(o, Cylinder):
        return o.r
    return (o.hw * abs(dx * o.ux + dy * o.uy) +
            o.hl * abs(dx * o.vx + dy * o.vy))


def generate_beams(obs, p, rng):
    """在竖直障碍之间架横梁 (type='beam'), 追加进 obs, 返回梁数。
    每个障碍随机采样 k∈[0,beam_n] 个最近邻, 配对去重 (i,j) 只架一根;
    两端沿连线各嵌入障碍 beam_embed 米; 长度由两端附着点决定, 只采样截面;
    高度: beam_same 两端同高, beam_tilt 两端各采样 (斜梁, 输出 pitch);
    碰撞: 梁足印 vs 其他障碍仅在高度区间重叠时要求 min_gap (锚柱豁免),
    梁 vs 梁同理; 横梁不参与 2D 连通性检查 (梁底 >= beam_clear, 可从下方穿过)。"""
    if p["mode"] == "vertical" or p["beam_n"] <= 0:
        return 0
    e = p["beam_embed"]
    shapes = [o for o, _ in obs]
    heights = [info[2] for _, info in obs]
    beams = []                       # (box2d, zmin, zmax, t, w)
    tried = set()
    n = int(p["beam_n"])

    def conflicted(box2d, zmin, zmax, skip_idx):
        """足印间隙检查, 仅对高度区间重叠者生效; True = 冲突"""
        for m, (o2, info2) in enumerate(obs):
            if m in skip_idx or zmin >= info2[2]:   # 梁从该障碍顶上方飞过
                continue
            if box2d.gap_to(o2) < p["min_gap"] + 0.02:
                return True
        for b2d, bzmin, bzmax, _, _ in beams:
            if bzmin >= zmax or zmin >= bzmax:
                continue
            if box2d.gap_to(b2d) < p["min_gap"] + 0.02:
                return True
        return False

    for i in range(len(shapes)):
        k = rng.randint(0, n)
        A, hA = shapes[i], heights[i]
        order = sorted((j for j in range(len(shapes)) if j != i),
                       key=lambda j: math.hypot(A.x - shapes[j].x, A.y - shapes[j].y))
        for j in order[:k]:
            key = (min(i, j), max(i, j))
            if key in tried:
                continue
            tried.add(key)
            B, hB = shapes[j], heights[j]
            dx, dy = B.x - A.x, B.y - A.y
            dist = math.hypot(dx, dy)
            if dist < 1e-6:
                continue
            ux, uy = dx / dist, dy / dist
            rA, rB = _radial_extent(A, ux, uy), _radial_extent(B, ux, uy)
            if dist - rA - rB < 0.8:            # 两柱贴太近, 不架梁
                continue
            # 附着点: 沿连线嵌入对方体内 e 米
            pa = (A.x + (rA - e) * ux, A.y + (rA - e) * uy)
            pb = (B.x - (rB - e) * ux, B.y - (rB - e) * uy)
            L = math.hypot(pb[0] - pa[0], pb[1] - pa[1])
            if L <= 0.5:
                continue
            # 截面: 厚度 t 采样; 宽 w 采样, 不超过两柱横截面较小者的 0.8 倍
            t = rng.uniform(0.25, 0.6)
            crossA = 2 * A.r if isinstance(A, Cylinder) else 2 * min(A.hw, A.hl)
            crossB = 2 * B.r if isinstance(B, Cylinder) else 2 * min(B.hw, B.hl)
            wcap = 0.8 * min(crossA, crossB)
            if wcap < 0.3:
                continue
            w = rng.uniform(0.3, min(1.0, wcap))
            z_lo = p["beam_clear"] + t / 2.0
            z_hi = min(hA, hB) - t / 2.0 - 0.1  # 梁顶不高于较矮一方的柱顶
            if z_lo >= z_hi:
                continue
            if p["mode"] == "beam_same":
                za = zb = rng.uniform(z_lo, z_hi)
            else:                                # beam_tilt
                za = rng.uniform(z_lo, z_hi)
                zb = rng.uniform(z_lo, z_hi)
            cx, cy = (pa[0] + pb[0]) / 2.0, (pa[1] + pb[1]) / 2.0
            box2d = Box(cx, cy, L / 2.0, w / 2.0, math.atan2(uy, ux))
            zmin, zmax = min(za, zb) - t / 2.0, max(za, zb) + t / 2.0
            if conflicted(box2d, zmin, zmax, skip_idx={i, j}):
                continue
            beams.append((box2d, zmin, zmax, t, w))
            obs.append((box2d, ("beam",
                                {"length": round(2 * box2d.hw, 2), "width": round(w, 2)},
                                round(t, 2),
                                {"z": round(zmin, 2),
                                 "pitch_deg": round(math.degrees(math.atan2(zb - za, L)), 1)})))
    return len(beams)


# ---------------- 连通性检查 (粗网格 BFS) ----------------
class ConnGrid:
    def __init__(self, xmin, xmax, ymin, ymax, res):
        self.res = res
        self.nx = int(round((xmax - xmin) / res)) + 1
        self.ny = int(round((ymax - ymin) / res)) + 1
        self.xmin, self.ymin = xmin, ymin
        self.occ = [[False] * self.ny for _ in range(self.nx)]

    def _xy(self, i, j):
        return self.xmin + i * self.res, self.ymin + j * self.res

    def mark_obstacles(self, obs, infl):
        for o in obs:
            x0, y0, x1, y1 = o.bbox(infl)
            i0 = max(0, int((x0 - self.xmin) / self.res))
            i1 = min(self.nx - 1, int(math.ceil((x1 - self.xmin) / self.res)))
            j0 = max(0, int((y0 - self.ymin) / self.res))
            j1 = min(self.ny - 1, int(math.ceil((y1 - self.ymin) / self.res)))
            for i in range(i0, i1 + 1):
                for j in range(j0, j1 + 1):
                    px, py = self._xy(i, j)
                    if o.covers(px, py, infl):
                        self.occ[i][j] = True

    def reachable(self, src, dst):
        si = (int(round((src[0] - self.xmin) / self.res)), int(round((src[1] - self.ymin) / self.res)))
        di = (int(round((dst[0] - self.xmin) / self.res)), int(round((dst[1] - self.ymin) / self.res)))
        si = (min(max(si[0], 0), self.nx - 1), min(max(si[1], 0), self.ny - 1))
        di = (min(max(di[0], 0), self.nx - 1), min(max(di[1], 0), self.ny - 1))
        if self.occ[di[0]][di[1]] or self.occ[si[0]][si[1]]:
            return False
        seen = [[False] * self.ny for _ in range(self.nx)]
        q = deque([si])
        seen[si[0]][si[1]] = True
        while q:
            i, j = q.popleft()
            if (i, j) == di:
                return True
            for ni, nj in ((i + 1, j), (i - 1, j), (i, j + 1), (i, j - 1)):
                if 0 <= ni < self.nx and 0 <= nj < self.ny and not seen[ni][nj] and not self.occ[ni][nj]:
                    seen[ni][nj] = True
                    q.append((ni, nj))
        return False

    def blockers_near_line(self, obs, src, dst, radius):
        """直线上下 radius 内的障碍 (用于连通失败时的移除候选)"""
        ax, ay = src
        bx, by = dst
        L2 = (bx - ax) ** 2 + (by - ay) ** 2
        out = []
        for k, o in enumerate(obs):
            if isinstance(o, Cylinder):
                cx, cy, rr = o.x, o.y, o.r
            else:
                cx, cy = o.x, o.y
                rr = math.hypot(o.hw, o.hl)
            t = ((cx - ax) * (bx - ax) + (cy - ay) * (by - ay)) / L2
            t = min(max(t, 0.0), 1.0)
            px, py = ax + t * (bx - ax), ay + t * (by - ay)
            if math.hypot(px - cx, py - cy) < radius + rr:
                out.append(k)
        return out


# ---------------- 主生成流程 ----------------
DEFAULT_PARAMS = dict(
    seed=42,
    size=(80.0, 80.0),      # 场地长宽 (m)
    height=10.0,            # 场景限高 (m)
    density=10.0,           # 障碍足印面积占比目标 (%)
    cyl_ratio=0.5,          # 圆柱比例 (其余为方体)
    min_gap=1.8,            # 障碍间最小间隙 (m)
    robot_r=ROBOT_R_DEFAULT,
    boundary=2.0,           # 四周无障碍带宽 (m)
    spawn=(0.0, 0.0),       # 出生点 (场地中心)
    spawn_clear=5.0,        # 出生点净空半径 (m)
    goal_clear=3.0,         # 目标点净空半径 (m)
    mode="vertical",        # 场景类型: vertical / beam_same / beam_tilt
    beam_n=2,               # 每障碍采样横梁邻居数上限 (0~5, 实际 k∈[0,beam_n] 随机)
    beam_clear=1.5,         # 横梁底部最低高度 (m, 保证可从下方穿过)
    beam_embed=0.4,         # 梁端嵌入锚柱的深度 (m)
)


def generate_scene(params):
    """按参数生成场景。返回 (obs, stats):
       obs: [(shape2d, (type, size dict, h)), ...]
       stats: 统计信息 dict (障碍数/占比/最小间隙/目标点/连通裕量)"""
    p = dict(DEFAULT_PARAMS)
    p.update(params)
    rng = random.Random(p["seed"])
    sx, sy = p["size"]
    hx, hy = sx / 2.0, sy / 2.0
    spawn = tuple(p["spawn"])
    # 4 个评测目标点: 出生点朝四方向各 0.7 倍半场
    goals = [(spawn[0] + 0.7 * hx * math.cos(a), spawn[1] + 0.7 * hy * math.sin(a))
             for a in (0.0, math.pi / 2, math.pi, -math.pi / 2)]
    clear_zones = [(spawn[0], spawn[1], p["spawn_clear"])] + \
                  [(gx, gy, p["goal_clear"]) for gx, gy in goals]

    # 1. 候选中心: 泊松圆盘 (间距取最小间隙的 0.7 倍: 均匀不聚堆 + 留候选余量)
    margin = p["boundary"]
    xmin, xmax = -hx + margin, hx - margin
    ymin, ymax = -hy + margin, hy - margin
    candidates = poisson_disk(xmin, xmax, ymin, ymax, r_min=max(1.2, p["min_gap"] * 0.7), rng=rng)
    rng.shuffle(candidates)

    # 2. 逐个放置, 直到面积占比达标
    target_area = (p["density"] / 100.0) * sx * sy
    obs = []           # [(shape2d, (type, size dict, h))]
    placed_area = 0.0

    for cx, cy in candidates:
        if placed_area >= target_area:
            break
        # 先掷硬币定类型再重试: 保证数量比逼近 --cyl-ratio; 失败按 10% 递减尺寸重试
        kind = "cylinder" if rng.random() < p["cyl_ratio"] else "cube"
        for attempt in range(8):
            shrink = 1.0 - 0.10 * attempt
            if kind == "cylinder":
                r = rng.uniform(0.35, 1.00) * shrink
                h = rng.uniform(8.0, p["height"]) if rng.random() < 0.3 else rng.uniform(3.0, 7.0)
                shp = Cylinder(0, 0, r)
                info = ("cylinder", {"length": round(2 * r, 2), "width": round(2 * r, 2)}, round(h, 1))
                area = math.pi * r * r
            else:
                w = rng.uniform(0.8, 3.0) * shrink   # 长 (局部 x)
                l = rng.uniform(0.8, 3.0) * shrink   # 宽 (局部 y)
                h = rng.uniform(8.0, p["height"]) if rng.random() < 0.3 else rng.uniform(3.0, 7.0)
                shp = Box(0, 0, w / 2, l / 2, 0.0)
                info = ("cube", {"length": round(w, 2), "width": round(l, 2)}, round(h, 1))
                area = w * l
            # 边界: 足印外接圆不越界
            rad = (shp.r if isinstance(shp, Cylinder) else math.hypot(shp.hw, shp.hl))
            if not (xmin + rad <= cx <= xmax - rad and ymin + rad <= cy <= ymax - rad):
                continue
            # 净空区
            if any(math.hypot(cx - zx, cy - zy) < zr + rad for zx, zy, zr in clear_zones):
                continue
            # 与已有障碍间隙 (+0.02m 安全余量: 抵消 JSON 坐标取整到 0.01m 的收缩)
            test = Cylinder(cx, cy, shp.r) if isinstance(shp, Cylinder) else \
                Box(cx, cy, shp.hw, shp.hl, rng.uniform(0, math.pi))
            if all(test.gap_to(o2[0]) >= p["min_gap"] + 0.02 for o2 in obs):
                if isinstance(test, Box):
                    shp = Box(cx, cy, shp.hw, shp.hl, test.yaw)
                else:
                    shp = Cylinder(cx, cy, shp.r)
                obs.append((shp, info))
                placed_area += area
                break

    # 3. 连通性终检与修复
    conn = ConnGrid(-hx, hx, -hy, hy, res=0.4)
    conn_margin = p["robot_r"] + 0.3

    def rebuild_and_check():
        conn.occ = [[False] * conn.ny for _ in range(conn.nx)]
        conn.mark_obstacles(vertical_only(obs), conn_margin)
        return all(conn.reachable(spawn, g) for g in goals)

    for _repair_round in range(15):
        if rebuild_and_check():
            break
        # 找到第一个不通的目标, 移除其直线上最近的障碍
        bad = [g for g in goals if not conn.reachable(spawn, g)]
        g0 = bad[0]
        cand_idx = conn.blockers_near_line(vertical_only(obs), spawn, g0, radius=1.5)
        if not cand_idx:
            cand_idx = list(range(len(obs)))
        cand_idx.sort(key=lambda k: math.hypot(obs[k][0].x - (spawn[0] + g0[0]) / 2,
                                               obs[k][0].y - (spawn[1] + g0[1]) / 2))
        for k in reversed(cand_idx[:5]):
            obs.pop(k)
    else:
        raise RuntimeError("连通性修复失败: 请减小密度或增大最小间隙后重试")

    # 3.5 横梁: 在竖直障碍之间架梁 (不参与上面 2D 连通性检查)
    n_beam = generate_beams(obs, p, rng)

    # 4. 统计 (间隙/连通只统计竖直障碍)
    verts = vertical_only(obs)
    n_cyl = sum(1 for _, info in obs if info[0] == "cylinder")
    n_box = sum(1 for _, info in obs if info[0] == "cube")
    gap_min, _ = min_gap_obstacles(verts)
    stats = {
        "n_cyl": n_cyl,
        "n_box": n_box,
        "n_beam": n_beam,
        "total": len(obs),
        "gap_min": gap_min,
        "achieved": 100.0 * placed_area / (sx * sy),
        "goals": goals,
        "conn_margin": conn_margin,
    }
    return obs, stats, p
