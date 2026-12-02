---
name: pre-commit-check
description: BeimingSim 项目的 git 提交流程：先审查工作区改动（重点查死代码与啰嗦注释并清理），编译验证，再按项目约定写中文提交描述并提交。用户说"检查并写 git 描述"、"写一下这次 git 的描述"、"继续检查并写 git 描述"等时使用。
---

# Pre Commit Check

## Overview

对 BeimingSim 项目的待提交改动执行固定三步流程：检查（死代码/啰嗦注释）→ 写描述 → 提交。发现的问题直接修复后再提交；描述风格必须符合项目约定。

## Workflow

### 1. 查看改动

用 `git status --short && git diff` 获取全部改动。diff 较大时逐文件完整读完，不要只看 stat。

### 2. 检查并清理

对每一处改动做两类检查，发现问题直接用编辑工具修复（修复随本次提交一起进）：

- **死代码**：
  - 新增的成员变量/函数/属性是否有读写闭环（只写不读的状态、无调用点的函数/UPROPERTY 都算）。删成员时同步删所有赋值点。
  - 被替换的旧实现是否残留（如"FindSceneFov 改成 FindSceneValues"后旧函数、旧常量、旧注释是否清干净）。
  - 验证声明侧引用是否有效（调用的方法是否真实存在于对应头文件，用 Grep 确认，不要臆断）。
  - 界定为"有意保留的接口"（注释明确标注接口阶段/预留）的不删，但在汇报中说明。
- **啰嗦注释**：
  - 复述代码字面行为的注释（"设置 x 为 3"这类）删除；承载决策理由的（为什么这么做、优先级、失效条件）保留。
  - 与实现已脱节的过时注释同步改写。
  - 临时诊断日志（如 [AtkTrace]）若仍在排障期则保留并在汇报中提示，标注"功能稳定后建议清理"。
- **格式**：检查是否有 `) const{`、`}else` 之类大括号粘行的笔误。

### 3. 编译验证

- 编译命令（必须真实执行并报告结果），统一用 UE 自带的 Build.bat：

```bash
"D:\UE_5.8\Engine\Build\BatchFiles\Build.bat" BeimingSimEditor Win64 Development -project="d:\A_Code\MyProject\BeimingSim\BeimingSim.uproject"
```

- 不要直接调用 MSBuild.exe（含 AirLib.vcxproj）：会被本环境安全策略以 LOLBin 规则拦截。AirLib 源码由 UBT 编进 AirSim 模块，上面的 Build.bat 已覆盖 AirLib 头文件改动，无需单独重编 AirLib。

- 若输出 "Target is up to date"（秒级完成），须核对 `Binaries/Win64/UnrealEditor-BeimingSim.dll` 时间戳晚于全部源文件改动，才能判定"编译已覆盖本次改动"；否则视为未验证。
- 编译成功（非 up-to-date）的标志：日志中出现 `Compile Module.AirSim*.cpp` / `Link UnrealEditor-AirSim.dll` 等实际动作，且末尾 `Result: Succeeded`。
- 遇 "Unable to build while Live Coding is active"：编辑器开着，外部无法编译；如实标注"未编译验证"，并提示用户在编辑器内 Ctrl+Alt+F11 或关闭编辑器后再验证。
- 遇 "conflicting UnrealBuildTool_Mutex"：有另一个 UBT 在跑，等待约 20 秒重试一次。

### 4. 写提交描述并提交

格式约定（务必遵守）：

- 中文，conventional commits 前缀 + 冒号 + 一句话标题：`feat(scope): ...` / `fix(...)` / `refactor(...)` / `chore(...)`。
- 正文空一行后用 `- ` 列要点；**每个要点独立一行，行内不得用回车折行**（即使很长）。
- 要点按重要性排序：新功能/行为变化在前，修复与杂项在后；末条可注明遗留事项或警告。
- scope 常用值：`config`（配置面板/settings.json）、`character`（人物）、`drone`、`imu`、`lidar`、`ui`、`assets`。

提交：

```bash
git add -A <相关路径> && git commit -m "<标题>\n\n- 要点1\n- 要点2"
```

提交后汇报：提交哈希、完整描述、检查结论（发现/修复/保留了什么及理由）、编译验证结果、分支领先 origin/main 的提交数。

## Special Cases

- 用户要求"并到上次的提交"：用 `git commit --amend --no-edit`（或 amend 改描述）。仅当目标提交未推送到远程时安全；若目标不是 HEAD（HEAD~1 及更早），需 `git rebase -i` 并如实告知用户。
- 用户对描述措辞提出修改（如删掉某几个字）：直接 `git commit --amend -m "<新描述>"`。
- 工作区无改动时：告知没有待提交内容，不执行流程。
