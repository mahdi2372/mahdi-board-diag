#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mahdi::core {

enum class EpistemicTier : uint8_t {
    Measured = 0, // Direct hardware reading from calibrated instrument
    Verified = 1, // Verified OEM schematic / boardview / golden baseline
    Inferred = 2, // AI vision or probabilistic fault hypothesis
    Unknown  = 3  // Unmeasured or undocumented node
};

inline const char* EpistemicLabel(EpistemicTier tier) noexcept {
    switch (tier) {
    case EpistemicTier::Measured: return "MEASURED";
    case EpistemicTier::Verified: return "VERIFIED";
    case EpistemicTier::Inferred: return "INFERRED";
    case EpistemicTier::Unknown:  return "UNKNOWN";
    }
    return "UNKNOWN";
}

enum class QuantityType : uint8_t {
    DcVoltage = 0,
    DcCurrent = 1,
    PowerWatts = 2,
    Resistance4W = 3,
    DiodeVf = 4,
    Capacitance = 5,
    Inductance = 6,
    EsrOhm = 7,
    TemperatureC = 8
};

inline const char* QuantityUnit(QuantityType q) noexcept {
    switch (q) {
    case QuantityType::DcVoltage:    return "V";
    case QuantityType::DcCurrent:    return "A";
    case QuantityType::PowerWatts:   return "W";
    case QuantityType::Resistance4W: return "Ohm";
    case QuantityType::DiodeVf:      return "V";
    case QuantityType::Capacitance:  return "F";
    case QuantityType::Inductance:   return "H";
    case QuantityType::EsrOhm:       return "Ohm";
    case QuantityType::TemperatureC: return "C";
    }
    return "";
}

inline const char* QuantityCode(QuantityType q) noexcept {
    switch (q) {
    case QuantityType::DcVoltage:    return "VOLT_DC";
    case QuantityType::DcCurrent:    return "CURR_DC";
    case QuantityType::PowerWatts:   return "PWR_W";
    case QuantityType::Resistance4W: return "OHM_4W";
    case QuantityType::DiodeVf:      return "DIODE_VF";
    case QuantityType::Capacitance:  return "CAP_F";
    case QuantityType::Inductance:   return "IND_H";
    case QuantityType::EsrOhm:       return "ESR_OHM";
    case QuantityType::TemperatureC: return "TEMP_C";
    }
    return "UNKNOWN";
}

enum class SafetyState : uint8_t {
    Disconnected = 0,
    LockedSafe   = 1,
    ColdTestOnly = 2,
    HotArmed     = 3,
    TrippedFault = 4
};

inline const char* SafetyStateLabel(SafetyState state) noexcept {
    switch (state) {
    case SafetyState::Disconnected: return "DISCONNECTED";
    case SafetyState::LockedSafe:   return "LOCKED SAFE";
    case SafetyState::ColdTestOnly: return "COLD TEST ONLY";
    case SafetyState::HotArmed:     return "HOT ARMED";
    case SafetyState::TrippedFault: return "TRIPPED FAULT";
    }
    return "DISCONNECTED";
}

enum class ComponentKind : uint8_t {
    Capacitor = 0,
    Resistor,
    Diode,
    Inductor,
    Mosfet,
    Transistor,
    Fuse,
    Connector,
    IcPmic,
    CpuRamPower,
    IcOther,
    TestPoint,
    Unknown
};

inline const char* ComponentKindLabel(ComponentKind k) noexcept {
    switch (k) {
    case ComponentKind::Capacitor:   return "CAPACITOR";
    case ComponentKind::Resistor:    return "RESISTOR";
    case ComponentKind::Diode:       return "DIODE";
    case ComponentKind::Inductor:    return "INDUCTOR";
    case ComponentKind::Mosfet:      return "MOSFET";
    case ComponentKind::Transistor:  return "TRANSISTOR";
    case ComponentKind::Fuse:        return "FUSE";
    case ComponentKind::Connector:   return "CONNECTOR";
    case ComponentKind::IcPmic:      return "IC_PMIC";
    case ComponentKind::CpuRamPower: return "IC_CPU_RAM";
    case ComponentKind::IcOther:     return "IC_OTHER";
    case ComponentKind::TestPoint:   return "TEST_POINT";
    case ComponentKind::Unknown:     return "UNKNOWN";
    }
    return "UNKNOWN";
}

struct MeasurementSample {
    uint64_t timestamp_us = 0;
    uint16_t channel_id = 0;
    QuantityType quantity = QuantityType::DcVoltage;
    double value = 0.0;
    double uncertainty_abs = 0.0;
    uint8_t range_index = 0;
    bool calibration_valid = false;
    bool is_open_limit = false; // True when meter reads OL
    std::string instrument_uid;
    std::string range_label;
};

struct LiveTelemetryFrame {
    uint64_t timestamp_us = 0;
    bool pod_valid = false;
    bool psu_valid = false;
    bool thermal_valid = false;
    double vbat_v = 0.0;
    double current_a = 0.0;
    double power_w = 0.0;
    double vbus_v = 0.0;
    double probe_ohms = 0.0;
    double diode_vf = 0.0;
    double board_max_temp_c = 0.0;
    double ambient_temp_c = 25.0;
    bool calibration_valid = false;
};

enum class FindingClass : uint8_t {
    ConfirmedAbnormality = 0, // Strictly factual deviation of MEASURED vs VERIFIED
    SuspectedFault       = 1  // Ranked hypothesis (INFERRED) requiring confirmation
};

enum class FindingSeverity : uint8_t {
    Critical = 0,
    High     = 1,
    Medium   = 2,
    Low      = 3
};

struct DiagnosticFinding {
    int64_t db_id = 0;
    FindingClass finding_class = FindingClass::SuspectedFault;
    EpistemicTier tier = EpistemicTier::Inferred;
    FindingSeverity severity = FindingSeverity::Medium;
    std::string rail_name;
    std::string component_designator;
    std::string title;
    std::string evidence_summary;
    double confidence_pct = 0.0; // 100.0 only for factual measurement delta; <=95 for inferred
    std::vector<std::string> confirmation_steps;
    std::string resolved_state = "OPEN";
};

} // namespace mahdi::core
