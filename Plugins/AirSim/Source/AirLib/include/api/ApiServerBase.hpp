// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

#ifndef air_ApiServerBase_hpp
#define air_ApiServerBase_hpp

#include <functional>
#include <future>
#include "common/Common.hpp"

namespace msr
{
namespace airlib
{

    class ApiServerBase
    {
    public:
        virtual void start(bool block, std::size_t thread_count) = 0;
        virtual void stop() = 0;

        // BEIMING patch: 异步安全关停并销毁。实现方把整个对象（含自身）移交
        // 辅助线程关停与销毁；调用方随后必须放弃所有权（release 而非 delete）。
        // deferred_cleanup（可选）在 server 完全停机（join 全部 worker，在途
        // handler 必然结束）之后于辅助线程执行，用于移交只能在途 handler 全部
        // 结束后才能释放的对象（如 ApiProvider，见 SimModeBase::stopApiServer）。
        // 返回的 future 在关停完成后置就绪（不等待 deferred_cleanup），调用方
        // 可据此在游戏线程边泵任务边等待 quiesce（见 SimModeBase::stopApiServer）。
        // 默认实现不做任何事（仅 RpcLib 服务端需要，见 RpcLibServerBase.cpp）
        virtual std::shared_future<void> stopAndDestroyAsync(std::function<void()> deferred_cleanup = nullptr)
        {
            return std::shared_future<void>();
        }

        virtual ~ApiServerBase() = default;
    };
}
} //namespace
#endif
