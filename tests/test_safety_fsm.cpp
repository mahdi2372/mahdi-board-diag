#include <catch2/catch_test_macros.hpp>
#include "core/SafetyStateMachine.hpp"

using namespace mahdi::core;

TEST_CASE("SafetyStateMachine enforces cold-before-hot and hard limits", "[safety]") {
    SafetyStateMachine fsm;
    REQUIRE(fsm.State() == SafetyState::Disconnected);
    REQUIRE_FALSE(fsm.CanInjectPower());

    auto conn = fsm.OnHardwareConnected(true, true);
    REQUIRE(conn.allowed);
    REQUIRE(fsm.State() == SafetyState::LockedSafe);

    SafetyInterlockInput in;
    in.hardware_connected = true;
    in.board_mounted = true;
    in.fixture_verified = true;
    in.requested_voltage_v = 3.85;
    in.requested_current_limit_a = 1.50;
    in.cold_short_check_passed = true;

    // Cannot jump straight from LockedSafe to HotArmed without ColdTest
    auto illegal_hot = fsm.RequestHotArm(in);
    REQUIRE_FALSE(illegal_hot.allowed);
    REQUIRE(fsm.State() == SafetyState::LockedSafe);

    // Enter ColdTestOnly
    auto cold = fsm.EnterColdTest(in);
    REQUIRE(cold.allowed);
    REQUIRE(fsm.State() == SafetyState::ColdTestOnly);
    REQUIRE(fsm.CanRunColdStimulus());
    REQUIRE_FALSE(fsm.CanInjectPower());

    // Refuse HotArm if cold short failed and no thermal-tracer override
    in.cold_short_check_passed = false;
    auto blocked = fsm.RequestHotArm(in);
    REQUIRE_FALSE(blocked.allowed);

    // Thermal-tracer override refuses high voltage (>1.0V)
    in.thermal_tracer_override_acknowledged = true;
    auto ov_blocked = fsm.RequestHotArm(in);
    REQUIRE_FALSE(ov_blocked.allowed);

    // Clamped thermal-tracer <=1.0V succeeds
    in.requested_voltage_v = 0.90;
    in.requested_current_limit_a = 1.50;
    auto tracer_ok = fsm.RequestHotArm(in);
    REQUIRE(tracer_ok.allowed);
    REQUIRE(fsm.State() == SafetyState::HotArmed);
    REQUIRE(fsm.CanInjectPower());

    // Trip fault locks out all power until explicit clear
    fsm.TripFault("OCP TRIP");
    REQUIRE(fsm.State() == SafetyState::TrippedFault);
    REQUIRE_FALSE(fsm.CanInjectPower());
    REQUIRE_FALSE(fsm.ClearFaultAndLockSafe(true, false).allowed);
    REQUIRE(fsm.ClearFaultAndLockSafe(true, true).allowed);
    REQUIRE(fsm.State() == SafetyState::LockedSafe);
}
