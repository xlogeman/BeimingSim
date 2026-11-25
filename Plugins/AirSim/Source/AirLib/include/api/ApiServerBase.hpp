// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

#ifndef air_ApiServerBase_hpp
#define air_ApiServerBase_hpp

#include <functional>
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
        // 默认实现不做任何事（仅 RpcLib 服务端需要，见 RpcLibServerBase.cpp）
        virtual void stopAndDestroyAsync() {}

        virtual ~ApiServerBase() = default;
    };
}
} //namespace
#endif
