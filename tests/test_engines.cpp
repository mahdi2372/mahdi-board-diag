#include <catch2/catch_test_macros.hpp>
#include "engines/ComponentTestEngine.hpp"
#include "engines/FaultDetectionEngine.hpp"
#include "engines/PowerFlowEngine.hpp"

using namespace mahdi::engines;
using namespace mahdi::core;
using namespace mahdi::db;

TEST_CASE("ComponentTestEngine enforces in-circuit limitations and never fakes disconnected tests", "[engines]") {
    ComponentTestEngine eng;
    auto disconnected = eng.RunModuleTest(nullptr, ComponentTestModule::Capacitor, true, 0, 1e-5, 10.0, true);
    REQUIRE(disconnected.verdict == ComponentVerdict::IncompleteNoHardware);

    // In-circuit shorted capacitor rail reading must be SuspectAmbiguous, NOT definite single-cap FailFaulty
    MeasurementSample s{};
    s.quantity = QuantityType::Resistance4W;
    s.value = 0.4;
    s.uncertainty_abs = 0.01;
    s.calibration_valid = true;
    auto cap_in = ComponentTestEngine::EvaluateReadings(
        ComponentTestModule::Capacitor, true, s, nullptr, nullptr, 1e-5, 10.0, true);
    REQUIRE(cap_in.verdict == ComponentVerdict::SuspectAmbiguous);
    REQUIRE(cap_in.epistemic_tier == EpistemicTier::Inferred);

    // Out-of-circuit shorted capacitor reading is confirmed FailFaulty
    auto cap_out = ComponentTestEngine::EvaluateReadings(
        ComponentTestModule::Capacitor, false, s, nullptr, nullptr, 1e-5, 10.0, true);
    REQUIRE(cap_out.verdict == ComponentVerdict::FailFaulty);
    REQUIRE(cap_out.epistemic_tier == EpistemicTier::Measured);

    // CPU rail measuring 0.8 Ohm without verified reference returns UnknownNoReference (does NOT falsely cry short!)
    s.value = 0.8;
    auto cpu_noref = ComponentTestEngine::EvaluateReadings(
        ComponentTestModule::CpuRamPower, true, s, nullptr, nullptr, 0.0, 10.0, false);
    REQUIRE(cpu_noref.verdict == ComponentVerdict::UnknownNoReference);
}

TEST_CASE("FaultDetectionEngine segregates Confirmed Abnormalities from Suspected Hypotheses", "[engines]") {
    FaultAnalysisInput in;
    PowerRailRecord r;
    r.id = 10;
    r.rail_name = "VPH_PWR";
    in.rails.push_back(r);

    ReferenceMeasurementRecord ref;
    ref.power_rail_id = 10;
    ref.quantity_type = "OHM_4W";
    ref.normal_min = 150.0;
    ref.normal_max = 1000000.0;
    ref.unit = "Ohm";
    ref.epistemic_tier = EpistemicTier::Verified;
    ref.source_doc_ref = "GOLDEN_REF";
    in.references.push_back(ref);

    MeasuredSampleDbRecord ms;
    ms.power_rail_id = 10;
    ms.quantity_type = "OHM_4W";
    ms.measured_value = 0.25;
    ms.uncertainty_abs = 0.02;
    ms.unit = "Ohm";
    ms.range_used = "R0";
    ms.instrument_uid = "POD1";
    ms.cal_valid = true;
    in.measured_samples.push_back(ms);

    const auto findings = FaultDetectionEngine::Analyze(in);
    REQUIRE(findings.size() >= 2);
    REQUIRE(findings[0].finding_class == FindingClass::ConfirmedAbnormality);
    REQUIRE(findings[0].tier == EpistemicTier::Measured);
    REQUIRE(findings[0].confidence_pct == 100.0);

    REQUIRE(findings[1].finding_class == FindingClass::SuspectedFault);
    REQUIRE(findings[1].tier == EpistemicTier::Inferred);
    REQUIRE(findings[1].confidence_pct < 96.0);
    REQUIRE_FALSE(findings[1].confirmation_steps.empty());
}
