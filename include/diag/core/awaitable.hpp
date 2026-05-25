#pragma once
// diag/core/awaitable.hpp —— helpers that bridge IReactor events to C++20 coroutines.

#include <coroutine>
#include <chrono>
#include <cstddef>
#include <span>
#include "result.hpp"

namespace diag::core {

// Forward decl; concrete definitions live under diag::net.
struct IoResult {
    std::size_t bytes = 0;
    Error       err{};
    bool ok() const noexcept { return err.category == ErrorCategory::Ok; }
};

} // namespace diag::core
