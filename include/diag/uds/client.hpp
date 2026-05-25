#pragma once
// diag/uds/client.hpp —— UDS Tester client over a DoIP transport.

#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "diag/core/task.hpp"
#include "diag/core/result.hpp"
#include "diag/doip/client.hpp"
#include "services.hpp"
#include "pdu.hpp"

namespace diag::uds {

struct ClientTimings {
    std::chrono::milliseconds p2_client{200};    // initial response timeout
    std::chrono::milliseconds p2_star_client{5000}; // after 0x78 Pending
    std::chrono::milliseconds s3_client{2000};   // tester-present period
};

// Key derivation callback for SecurityAccess.
using KeyDeriver = std::function<std::vector<std::byte>(std::span<const std::byte> seed)>;

class UdsClient {
public:
    UdsClient(doip::DoipClient& doip, ClientTimings t = {});

    ClientTimings& timings() { return t_; }

    // Low-level request with automatic 0x78 Pending handling.
    core::Task<core::Result<Response>>
        send(Request req);

    // ---- Convenience wrappers (ISO 14229-1) ----
    core::Task<core::Result<Response>> diagnostic_session_control(SessionType s);
    core::Task<core::Result<Response>> ecu_reset(ResetType r);
    core::Task<core::Result<Response>> tester_present(bool suppress_resp = false);
    core::Task<core::Result<Response>> read_data_by_identifier(uint16_t did);
    core::Task<core::Result<Response>> read_data_by_identifier(std::span<const uint16_t> dids);
    core::Task<core::Result<Response>> write_data_by_identifier(uint16_t did,
                                                                std::span<const std::byte> data);
    core::Task<core::Result<Response>> clear_diagnostic_information(uint32_t group);
    core::Task<core::Result<Response>> read_dtc_information_by_status_mask(uint8_t mask);
    core::Task<core::Result<Response>> routine_control(RoutineControlType op, uint16_t rid,
                                                       std::span<const std::byte> data = {});
    core::Task<core::Result<Response>> security_access(uint8_t level, KeyDeriver kd);
    core::Task<core::Result<Response>> communication_control(CommCtrlType op, uint8_t comm_type);
    core::Task<core::Result<Response>> control_dtc_setting(bool on);
    core::Task<core::Result<Response>> request_download(uint8_t data_format,
                                                        uint8_t addr_and_len_fmt,
                                                        std::span<const std::byte> address,
                                                        std::span<const std::byte> size);
    core::Task<core::Result<Response>> transfer_data(uint8_t block_seq,
                                                     std::span<const std::byte> data);
    core::Task<core::Result<Response>> request_transfer_exit();

    // Full download helper: performs 34/36/37 using server-advertised block size.
    core::Task<core::Result<void>> download(std::span<const std::byte> image,
                                            uint32_t memory_address,
                                            uint32_t memory_size);

private:
    doip::DoipClient& doip_;
    ClientTimings     t_;
};

} // namespace diag::uds
