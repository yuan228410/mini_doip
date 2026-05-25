#pragma once
// diag/uds/security.hpp —— security access backend interface.

#include <functional>
#include <vector>
#include <cstddef>
#include <span>
#include <optional>

namespace diag::uds {

// Backend provided by the ECU integrator.
struct SecurityBackend {
    // Return a seed for the given level (odd subfunction). Empty = deny.
    std::function<std::vector<std::byte>(uint8_t level)> seed;
    // Check key for level-1 (even subfunction). true -> unlock.
    std::function<bool(uint8_t level_key_sub, std::span<const std::byte> key)> verify;
    // Attempt counter — may enforce delay timer after failures.
    uint8_t max_failed = 3;
};

} // namespace diag::uds
