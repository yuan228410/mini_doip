#pragma once
// diag/uds/services.hpp —— ISO 14229-1 service identifiers.

#include <cstdint>

namespace diag::uds {

// Positive response SID = request SID + 0x40
// Negative response SID = 0x7F

enum class Sid : uint8_t {
    DiagnosticSessionControl         = 0x10,
    EcuReset                         = 0x11,
    ClearDiagnosticInformation       = 0x14,
    ReadDtcInformation               = 0x19,
    ReadDataByIdentifier             = 0x22,
    ReadMemoryByAddress              = 0x23,
    ReadScalingDataByIdentifier      = 0x24,
    SecurityAccess                   = 0x27,
    CommunicationControl             = 0x28,
    ReadDataByPeriodicIdentifier     = 0x2A,
    DynamicallyDefineDataIdentifier  = 0x2C,
    WriteDataByIdentifier            = 0x2E,
    InputOutputControlByIdentifier   = 0x2F,
    RoutineControl                   = 0x31,
    RequestDownload                  = 0x34,
    RequestUpload                    = 0x35,
    TransferData                     = 0x36,
    RequestTransferExit              = 0x37,
    WriteMemoryByAddress             = 0x3D,
    TesterPresent                    = 0x3E,
    AccessTimingParameter            = 0x83,
    SecuredDataTransmission          = 0x84,
    ControlDtcSetting                = 0x85,
    ResponseOnEvent                  = 0x86,
    LinkControl                      = 0x87,
};

// Session types (0x10 sub-functions)
enum class SessionType : uint8_t {
    Default      = 0x01,
    Programming  = 0x02,
    Extended     = 0x03,
    Safety       = 0x04,
};

// ECU Reset sub-functions
enum class ResetType : uint8_t {
    HardReset                 = 0x01,
    KeyOffOnReset             = 0x02,
    SoftReset                 = 0x03,
    EnableRapidPowerShutDown  = 0x04,
    DisableRapidPowerShutDown = 0x05,
};

// RoutineControl sub-functions
enum class RoutineControlType : uint8_t {
    StartRoutine         = 0x01,
    StopRoutine          = 0x02,
    RequestRoutineResults= 0x03,
};

// CommunicationControl sub-functions
enum class CommCtrlType : uint8_t {
    EnableRxAndTx            = 0x00,
    EnableRxDisableTx        = 0x01,
    DisableRxEnableTx        = 0x02,
    DisableRxAndTx           = 0x03,
};

// ReadDtcInformation sub-functions (selection)
enum class DtcSubFn : uint8_t {
    ReportNumberOfDtcByStatusMask  = 0x01,
    ReportDtcByStatusMask          = 0x02,
    ReportSupportedDtcs            = 0x0A,
    ReportFirstFaultDetected       = 0x0B,
};

} // namespace diag::uds
