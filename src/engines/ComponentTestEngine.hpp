#pragma once

#include "core/EpistemicTypes.hpp"
#include "hal/IMeasurementPod.hpp"
#include <string>
#include <vector>

namespace mahdi::engines {

enum class ComponentTestModule : int {
    Capacitor = 0,
    Resistor,
    Diode,
    Inductor,
    Mosfet,
    Transistor,
    Fuse,
    Connector,
    IcPmic,
    CpuRamPower
};

struct ComponentModuleProfile {
    ComponentTestModule module = ComponentTestModule::Capacitor;
    const char* name = "";
    const char* required_instrument = "";
    const char* testing_method = "";
    const char* measurement_range = "";
    const char* calibration_reqs = "";
    const char* in_circuit_limitations = "";
    const char* out_of_circuit_reqs = "";
};

enum class ComponentVerdict {
    Pass = 0,
    SuspectAmbiguous, // In-circuit ambiguity or thermal/parallel path warning
    FailFaulty,
    IncompleteNoHardware,
    UnknownNoReference
};

struct ComponentTestResult {
    ComponentVerdict verdict = ComponentVerdict::IncompleteNoHardware;
    core::EpistemicTier epistemic_tier = core::EpistemicTier::Unknown;
    double confidence_pct = 0.0;
    bool in_circuit = true;
    std::string summary;
    std::string confirmation_note;
    std::vector<core::MeasurementSample> samples;
    hal::LcrReading lcr{};
};

class ComponentTestEngine {
public:
    static const std::vector<ComponentModuleProfile>& AllProfiles();
    static const ComponentModuleProfile& ProfileFor(ComponentTestModule mod);

    // Executes test against live hardware pod. Never fabricates data if disconnected.
    ComponentTestResult RunModuleTest(
        hal::IMeasurementPod* pod,
        ComponentTestModule module,
        bool in_circuit,
        uint16_t channel,
        double nominal_expected,
        double tolerance_pct,
        bool has_verified_reference,
        double diode_current_ma = 1.0,
        double lcr_freq_hz = 1000.0);

    // Pure evaluation function for deterministic unit testing and bench verification
    static ComponentTestResult EvaluateReadings(
        ComponentTestModule module,
        bool in_circuit,
        const core::MeasurementSample& primary_dc,
        const core::MeasurementSample* secondary_dc,
        const hal::LcrReading* lcr,
        double nominal_expected,
        double tolerance_pct,
        bool has_verified_reference);
};

} // namespace mahdi::engines
