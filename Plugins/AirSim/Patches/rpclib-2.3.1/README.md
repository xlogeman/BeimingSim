# rpclib 2.3.1 补丁（BEIMING patch：RPC 客户端断连防崩溃）

## 背景

地面站（flylab_gcs）持有 AirSim RPC 客户端（camera_grabber / gimbal_controller /
vehicle_control，连接 UE 侧 41451 端口）。当用户在飞行控制过程中 Ctrl+C 强杀地面站
时，TCP 连接被强制断开，UE 内嵌的 msgpack-rpc 服务端（rpclib 2.3.1，预编译于
`AirLib/deps/rpclib/lib/x64/*/rpc.lib`）在写完成回调中对已断开的 socket 继续工作：
响应发送队列 `write_queue_`（`std::deque<msgpack::sbuffer>`）无限增长抛出
`std::length_error`，异常从 asio 完成回调逃逸出 `io_service::run()` ->
`std::terminate` -> 整个 UE 进程 abort。

`RpcLibServerBase.cpp` 的 `suppress_exceptions(true)` 只包住 handler 分发，覆盖不到
asio 完成回调，因此必须在 rpclib 源码层面修复。

## 补丁内容（三个文件，均有 `BEIMING patch` 注释标记）

1. `include/rpc/detail/async_writer.h`（写路径）：
   - `close()` 的 `socket_.close()` 改为无异常重载；
   - `do_write()`：发起 `async_write` 前检查 `socket_.is_open()`（未打开直接丢弃
     队列并记日志）；发起与完成回调均 try/catch，出错时清空发送队列。
2. `lib/rpc/detail/server_session.cc`（读/分发路径）：
   - 读完成回调、dispatch lambda、响应写入 strand lambda 全部 try/catch 包裹。
3. `lib/rpc/server.cc`（兜底）：
   - worker 线程的 `io_service::run()` 改为带异常守卫的循环
     `run_io_service_guarded()`——任何漏网异常只记日志并重入，绝不 terminate。

## 何时需要重编

`AirLib.vcxproj` 的 `<Lib><AdditionalDependencies>rpc.lib</AdditionalDependencies>`
会把 `AirLib/deps/rpclib/lib/x64/{Release,Debug}/rpc.lib` **合并进 AirLib.lib**。
改了本目录源码后必须按下面流程重编，否则链接时仍然使用旧代码（AirLib.lib 优先
命中符号）。

## 重编流程（Windows，需 MSVC 14.50.35717 与 Windows SDK）

```bat
cd Plugins\AirSim\Patches\rpclib-2.3.1\build
build_release.bat          :: 产出 build 外的 Tools 等价物: 依赖本目录源码
build_debug.bat
build_airlib.bat Release   :: 重编 AirLib.lib（合并新 rpc.lib，注意脚本内路径指向 Tools 目录）
build_airlib.bat Debug
```

> 注意：`build_airlib.bat` 当前指向 `Tools\rpclib-2.3.1\build_win`，如源码已迁移至
> 本目录请相应调整脚本内的路径，或直接用 MSBuild：
> `MSBuild Plugins\AirSim\Source\AirLib\AirLib.vcxproj /p:Configuration=Release /p:Platform=x64`

之后用 UBT 重链项目：`Build.bat BeimingSim Win64 Development -project=...`，再重新打包。

## 编译要点（与 UE 工具链保持一致）

- MSVC：`vcvarsall.bat x64 -vcvars_ver=14.50.35717`（UE 5.8 实际使用的版本）
- `/std:c++17`、Release `/MD`、Debug `/MDd /Z7`
- 必备宏：`/DASIO_STANDALONE /DRPCLIB_ASIO=clmdep_asio /DRPCLIB_FMT=clmdep_fmt
  /DRPCLIB_MSGPACK=clmdep_msgpack /D_WIN32_WINNT=0x0A00`
- 不要定义 `RPCLIB_ENABLE_LOGGING`（与原库一致，日志关闭）
- 源文件清单 = `lib/rpc/*.cc` + `lib/rpc/detail/*.cc` + `lib/rpc/nonstd/optional.cc`
  + `dependencies/src/format.cc` + `dependencies/src/posix.cc`
  （漏掉 format.cc/posix.cc 会在链接时报 `clmdep_fmt` 符号缺失）

## 备份与回滚

- `AirLib/deps/rpclib/lib/x64/{Release,Debug}/rpc.lib.bak`、
  `AirLib/lib/x64/{Release,Debug}/AirLib.lib.bak` 为修复前的原库，可随时还原。

## 相关位置

- WSL 侧（Linux 版 AirSim/airsim_node）同一补丁已提交：
  flylab 仓库 `fc49fae9`，路径
  `Cosys-AirSim/external/rpclib/rpclib-2.3.1/`（上游 `.gitignore` 忽略 `external/`，
  是用 `git add -f` 强制追踪的）。
