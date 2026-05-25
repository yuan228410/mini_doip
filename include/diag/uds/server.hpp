#pragma once
// diag/uds/server.hpp —— UDS service dispatcher (ECU side).

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>
#include "diag/core/task.hpp"
#include "diag/doip/server.hpp"
#include "pdu.hpp"
#include "services.hpp"
#include "session.hpp"
#include "security.hpp"

namespace diag::uds {

using RawResponse = std::vector<std::byte>;

// A handler is a coroutine that returns the raw response bytes (0x40|SID first byte,
// or a negative 7F SID NRC tuple). Empty = use default (ServiceNotSupported).
struct Context {
    uint16_t      source_address{};
    uint16_t      target_address{};
    SessionState* session{};
};

using Handler = std::function<core::Task<RawResponse>(Request, Context)>;

struct DidReader   { std::function<std::vector<std::byte>()> read; };
struct DidWriter   { std::function<bool(std::span<const std::byte>)> write; };
struct RoutineImpl {
    std::function<std::vector<std::byte>(RoutineControlType,
                                         std::span<const std::byte>)> run;
};

// Flash programming backend for 0x34/0x36/0x37.
struct FlashBackend {
    std::function<bool(uint32_t addr, uint32_t size)> begin;
    std::function<bool(uint8_t seq, std::span<const std::byte>)> write;
    std::function<bool()> finish;
    uint32_t max_block = 0x0FF0;
};

class UdsServer : public doip::IUdsSink {
public:
    UdsServer();

    void register_sid(uint8_t sid, Handler h);
    void register_did(uint16_t did, DidReader r, DidWriter w = {});
    void register_routine(uint16_t rid, RoutineImpl);
    void set_security_backend(SecurityBackend b);
    void set_flash_backend(FlashBackend b);

    // Built-in default handlers for common SIDs are registered in ctor.

    SessionState& session() noexcept { return session_; }

    // doip::IUdsSink
    core::Task<std::vector<std::byte>>
        handle(uint16_t source, uint16_t target,
               std::span<const std::byte> payload) override;

private:
    // Built-ins.
    core::Task<RawResponse> sv_session_control(Request, Context);
    core::Task<RawResponse> sv_ecu_reset(Request, Context);
    core::Task<RawResponse> sv_tester_present(Request, Context);
    core::Task<RawResponse> sv_read_did(Request, Context);
    core::Task<RawResponse> sv_write_did(Request, Context);
    core::Task<RawResponse> sv_routine_control(Request, Context);
    core::Task<RawResponse> sv_security_access(Request, Context);
    core::Task<RawResponse> sv_clear_dtc(Request, Context);
    core::Task<RawResponse> sv_read_dtc(Request, Context);
    core::Task<RawResponse> sv_comm_control(Request, Context);
    core::Task<RawResponse> sv_ctrl_dtc_setting(Request, Context);
    core::Task<RawResponse> sv_request_download(Request, Context);
    core::Task<RawResponse> sv_transfer_data(Request, Context);
    core::Task<RawResponse> sv_request_transfer_exit(Request, Context);

    std::unordered_map<uint8_t, Handler>     sid_;
    std::unordered_map<uint16_t, DidReader>  did_read_;
    std::unordered_map<uint16_t, DidWriter>  did_write_;
    std::unordered_map<uint16_t, RoutineImpl> routines_;
    SecurityBackend   sec_backend_{};
    FlashBackend      flash_{};
    SessionState      session_;
    uint8_t           failed_sec_attempts_ = 0;

    // Transfer state
    bool     transfer_active_ = false;
    uint8_t  expected_seq_    = 1;
};

} // namespace diag::uds
