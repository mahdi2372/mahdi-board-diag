#include "core/SafetyStateMachine.hpp"
#include "core/Logger.hpp"

namespace mahdi::core {

SafetyState SafetyStateMachine::State() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

std::string SafetyStateMachine::LastTripReason() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_trip_reason_;
}

TransitionResult SafetyStateMachine::OnHardwareConnected(bool handshake_ok, bool cal_ok) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!handshake_ok) {
        state_ = SafetyState::Disconnected;
        return {false, state_, "Hardware identity handshake failed."};
    }
    if (state_ == SafetyState::TrippedFault) {
        return {false, state_, "Safety latch active; explicit fault clear required."};
    }
    state_ = SafetyState::LockedSafe;
    if (!cal_ok) {
        Logger::Instance().Log(LogLevel::Warn, "Safety",
            "Hardware connected with expired or invalid calibration; measurements flagged CAL_INVALID.");
        return {true, state_, "Connected in LOCKED SAFE (Calibration verification required)."};
    }
    Logger::Instance().Log(LogLevel::Info, "Safety", "Hardware verified; entered LOCKED SAFE.");
    return {true, state_, "Hardware verified in LOCKED SAFE."};
}

void SafetyStateMachine::OnHardwareDisconnected() {
    std::lock_guard<std::mutex> lock(mutex_);
    state_ = SafetyState::Disconnected;
    Logger::Instance().Log(LogLevel::Info, "Safety", "Hardware disconnected -> DISCONNECTED.");
}

TransitionResult SafetyStateMachine::EnterColdTest(const SafetyInterlockInput& input) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ == SafetyState::Disconnected) {
        return {false, state_, "No measurement hardware connected."};
    }
    if (state_ == SafetyState::TrippedFault) {
        return {false, state_, "Cannot run cold tests while fault latch is tripped."};
    }
    if (!input.hardware_connected) {
        state_ = SafetyState::Disconnected;
        return {false, state_, "Hardware disconnected."};
    }
    if (!input.board_mounted) {
        return {false, state_, "Confirm motherboard is mounted on ESD mat/fixture before probing."};
    }
    state_ = SafetyState::ColdTestOnly;
    Logger::Instance().Log(LogLevel::Info, "Safety", "Entered COLD TEST ONLY (dry-circuit <=0.45V / <=1mA).");
    return {true, state_, "Cold test mode active."};
}

TransitionResult SafetyStateMachine::RequestHotArm(const SafetyInterlockInput& input) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ == SafetyState::Disconnected || !input.hardware_connected) {
        return {false, state_, "No power-capable diagnostic hardware connected."};
    }
    if (state_ == SafetyState::TrippedFault) {
        return {false, state_, "Fault latch active; clear fault before arming power."};
    }
    if (state_ != SafetyState::ColdTestOnly && state_ != SafetyState::HotArmed) {
        return {false, state_, "Cold impedance check must be initiated before arming hot power."};
    }
    if (!input.board_mounted || !input.fixture_verified) {
        return {false, state_, "Motherboard mounting & keyed fixture check must be confirmed."};
    }
    if (input.requested_voltage_v <= 0.0 || input.requested_current_limit_a <= 0.0) {
        return {false, state_, "Voltage and current ceiling must both be strictly positive."};
    }

    if (!input.cold_short_check_passed) {
        if (!input.thermal_tracer_override_acknowledged) {
            return {false, state_, "Primary rail short check failed/not run. Thermal-Tracer Override required."};
        }
        if (input.requested_voltage_v > input.thermal_tracer_max_v ||
            input.requested_current_limit_a > input.thermal_tracer_max_a) {
            return {false, state_, "Thermal-Tracer Override clamps voltage <=1.0V and current <=2.0A."};
        }
        state_ = SafetyState::HotArmed;
        Logger::Instance().Log(LogLevel::Safety, "Safety",
            "HOT ARMED under Thermal-Tracer Short Override (clamped V/I).");
        return {true, state_, "Hot power armed in clamped Thermal-Tracer mode."};
    }

    if (input.requested_voltage_v > input.max_safe_vbat_v) {
        return {false, state_, "Requested voltage exceeds safe VBAT ceiling."};
    }

    state_ = SafetyState::HotArmed;
    Logger::Instance().Log(LogLevel::Safety, "Safety", "Entered HOT ARMED state.");
    return {true, state_, "Hot power armed within CC/OVP bounds."};
}

TransitionResult SafetyStateMachine::DisarmToCold() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ == SafetyState::HotArmed) {
        state_ = SafetyState::ColdTestOnly;
        Logger::Instance().Log(LogLevel::Info, "Safety", "Power disarmed -> COLD TEST ONLY.");
        return {true, state_, "Power output disarmed."};
    }
    return {false, state_, "Not in HOT ARMED state."};
}

TransitionResult SafetyStateMachine::DisarmToSafe() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != SafetyState::Disconnected && state_ != SafetyState::TrippedFault) {
        state_ = SafetyState::LockedSafe;
        Logger::Instance().Log(LogLevel::Info, "Safety", "Returned to LOCKED SAFE.");
        return {true, state_, "System locked safe."};
    }
    return {false, state_, "Cannot lock safe from current state."};
}

void SafetyStateMachine::TripFault(const std::string& reason) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_ = SafetyState::TrippedFault;
    last_trip_reason_ = reason;
    Logger::Instance().Log(LogLevel::Safety, "Safety", "SAFETY TRIP LATCHED: " + reason);
}

TransitionResult SafetyStateMachine::ClearFaultAndLockSafe(bool hardware_connected, bool fault_physically_cleared) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != SafetyState::TrippedFault) {
        return {false, state_, "No active fault latch to clear."};
    }
    if (!fault_physically_cleared) {
        return {false, state_, "Confirm physical E-Stop/short condition is cleared first."};
    }
    last_trip_reason_.clear();
    state_ = hardware_connected ? SafetyState::LockedSafe : SafetyState::Disconnected;
    Logger::Instance().Log(LogLevel::Info, "Safety", "Fault latch cleared by technician.");
    return {true, state_, "Fault latch cleared."};
}

bool SafetyStateMachine::CanInjectPower() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_ == SafetyState::HotArmed;
}

bool SafetyStateMachine::CanRunColdStimulus() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_ == SafetyState::ColdTestOnly || state_ == SafetyState::HotArmed;
}

} // namespace mahdi::core
