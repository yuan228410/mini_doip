// diag/uds/pdu.cpp
#include "diag/uds/pdu.hpp"
#include "diag/uds/nrc.hpp"

namespace diag::uds {

const char* to_string(Nrc n) noexcept {
    switch (n) {
#define X(v) case Nrc::v: return #v;
        X(PositiveResponse) X(GeneralReject) X(ServiceNotSupported)
        X(SubFunctionNotSupported) X(IncorrectMessageLengthOrInvalidFormat)
        X(ResponseTooLong) X(BusyRepeatRequest) X(ConditionsNotCorrect)
        X(RequestSequenceError) X(NoResponseFromSubnetComponent)
        X(FailurePreventsExecutionOfRequestedAction) X(RequestOutOfRange)
        X(SecurityAccessDenied) X(InvalidKey) X(ExceedNumberOfAttempts)
        X(RequiredTimeDelayNotExpired) X(UploadDownloadNotAccepted)
        X(TransferDataSuspended) X(GeneralProgrammingFailure)
        X(WrongBlockSequenceCounter) X(RequestCorrectlyReceivedResponsePending)
        X(SubFunctionNotSupportedInActiveSession) X(ServiceNotSupportedInActiveSession)
#undef X
    }
    return "?";
}

std::vector<std::byte> encode_request(const Request& r) {
    std::vector<std::byte> v;
    v.reserve(1 + r.data.size());
    v.push_back(std::byte{r.sid});
    v.insert(v.end(), r.data.begin(), r.data.end());
    return v;
}

Response decode_response(std::span<const std::byte> bytes) {
    Response r;
    if (bytes.empty()) return r;
    auto s = static_cast<uint8_t>(bytes[0]);
    if (s == 0x7F) {
        r.negative = true;
        r.sid      = 0x7F;
        if (bytes.size() >= 3) {
            r.orig_sid = static_cast<uint8_t>(bytes[1]);
            r.nrc      = static_cast<Nrc>(static_cast<uint8_t>(bytes[2]));
        }
        return r;
    }
    r.sid = s;
    r.orig_sid = static_cast<uint8_t>(s - 0x40);
    r.data.assign(bytes.begin() + 1, bytes.end());
    return r;
}

std::vector<std::byte> build_negative(uint8_t orig_sid, Nrc nrc) {
    return { std::byte{0x7F}, std::byte{orig_sid}, std::byte{static_cast<uint8_t>(nrc)} };
}

std::vector<std::byte> build_positive(uint8_t orig_sid, std::span<const std::byte> data) {
    std::vector<std::byte> v;
    v.reserve(1 + data.size());
    v.push_back(std::byte{static_cast<uint8_t>(orig_sid + 0x40)});
    v.insert(v.end(), data.begin(), data.end());
    return v;
}

} // namespace diag::uds
