#pragma once

#include <algorithm>
#include <cassert>
#include <cctype>
#include <cstdarg>
#include <cstdint>
#include <functional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#define ENGINE_ASSERT(x) assert(x)
#define ENGINE_UNREACHABLE_CODE() assert(false)
#define LOG_ERROR(category, message) ((void)0)

namespace SE::BuildTool
{
    using Char = char;
    using uint8 = uint8_t;
    using int32 = int32_t;
    using uint32 = uint32_t;
    using int64 = int64_t;
    using uint64 = uint64_t;

    constexpr int INVALID_INDEX = -1;

    template<typename T>
    using Function = std::function<T>;


}
