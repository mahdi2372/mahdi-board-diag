#pragma once

#include "core/EpistemicTypes.hpp"
#include <mutex>
#include <string>

namespace mahdi::core {

struct SafetyInterlockInput {
    bool hardware_connected = false;
    bool calibration_valid = false;
    bool board_mounted = false;
    bool fixture_verified = false;
    bool cold_short_check_passed = false;
    bool thermal_tracer_override_acknowledged = false;
    double requested_voltage_v = 0.0;
    double requested_current_limit_a = 0.0;
    double max_safe_vbat_v = 4.55;
    double thermal_tracer_max_v = 1.00;
    double thermal_tracer_max_a = 2.00;
};

struct TransitionResult {
    bool allowed = false;
    SafetyState new_state = SafetyState::Disconnected;
    std::string reason;
};

// Deterministic state machine enforcing Cold-Before-Hot safety rules.
class SafetyStateMachine {
public:
    SafetyState State() const;
    std::string LastTripReason() const;

    TransitionResult OnHardwareConnected(bool handshake_ok, bool cal_ok);
    void OnHardwareDisconnected();

    TransitionResult EnterColdTest(const SafetyInterlockInput& input);
    TransitionResult RequestHotArm(const SafetyInterlockInput& input);
    TransitionResult DisarmToCold();
    TransitionResult DisarmToSafe();

    void TripFault(const std::string& reason);
    TransitionResult ClearFaultAndLockSafe(bool hardware_connected, bool fault_physically_cleared);

    bool CanInjectPower() const;
    bool CanRunColdStimulus() const;

private:
    mutable std::mutex mutex_;
    SafetyState state_ = SafetyState::Disconnected;
    std::string last_trip_reason_;
};

} // namespace mahdi::core
