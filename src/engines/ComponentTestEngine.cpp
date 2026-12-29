#include "engines/ComponentTestEngine.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace mahdi::engines {

const std::vector<ComponentModuleProfile>& ComponentTestEngine::AllProfiles() {
    static const std::vector<ComponentModuleProfile> profiles = {
        {
            ComponentTestModule::Capacitor,
            "1. Capacitor (MLCC / Tantalum / Polymer)",
            "Pod LCR Analyzer (1kHz/100kHz) + 4-Wire Dry-Circuit Ohms + Optional Thermal Camera",
            "Step 1: Cold DC resistance (<=0.45V) for dead short. Step 2: AC impedance |Z|, Cs, and ESR.",
            "C: 10 pF - 10 mF | ESR: 1 mOhm - 100 Ohm | R_dc: 0.01 Ohm - 10 MOhm",
            "Open/Short Kelvin tweezer compensation (<2 pF stray, <1 mOhm residual) before testing.",
            "Parallel rail decoupling caps sum together (C_total = sum Ci); semiconductor ESD clamps limit AC drive.",
            "Desolder one pad or place on SMD Kelvin fixture for true single-cap capacitance, dissipation, and leakage."
        },
        {
            ComponentTestModule::Resistor,
            "2. Resistor (Chip SMD / Shunt / Pull-Up)",
            "4-Wire Kelvin Ohmmeter (Dry-Circuit <=0.45V, polarity reversal)",
            "Measure 4-wire resistance in forward and reverse polarity to detect parallel semiconductor shunting.",
            "0.005 Ohm - 10 MOhm (1 mOhm resolution on shunt range)",
            "4-wire short zeroing + 0.05% decade reference verification.",
            "Parallel paths can only LOWER resistance; readings > nominal are always defective, but < nominal may be parallel shunt.",
            "Lift one terminal whenever R_meas < nominal or forward/reverse asymmetry exceeds 2%."
        },
        {
            ComponentTestModule::Diode,
            "3. Diode (Schottky / Zener / TVS / ESD)",
            "Constant-Current Diode Tester (0.5 mA / 1.0 mA, <=3.3V clamp)",
            "Forward bias Vf and reverse bias Vf check (OL expected above clamp for unidirectional diode).",
            "Vf: 0.000 V - 3.300 V (OL above clamp)",
            "1.0 mA current-source check & 1.000V/2.500V reference verification.",
            "Parallel power coils or clamping networks mimic low Vf in-circuit; HV Zener breakdown cannot be tested on-board.",
            "Remove diode for Zener/TVS reverse breakdown and uA leakage verification."
        },
        {
            ComponentTestModule::Inductor,
            "4. Inductor & Power Coil (Buck Choke / Ferrite)",
            "4-Wire Milliohmmeter + LCR Meter (10 kHz / 100 kHz)",
            "Measure DC Resistance (DCR) and AC Inductance L + Quality Factor Q.",
            "DCR: 0.005 - 100 Ohm | L: 0.1 uH - 10 mH",
            "Kelvin short zero (<0.5 mOhm) + known 10 uH reference inductor check.",
            "Buck coils connect directly to PMIC SW nodes and cap banks; turns-shorted coils mask easily in-circuit.",
            "Desolder coil to measure true L and Q (turns-shorted chokes collapse L/Q by >40% while DCR stays low)."
        },
        {
            ComponentTestModule::Mosfet,
            "5. MOSFET (Load Switch / OVP FET)",
            "Diode Tester + 4-Wire Resistance + Gate Bias Fixture (out-of-circuit)",
            "Body-diode Vf, D-S short check, Gate insulation, and Gate charge latching test (out-of-circuit).",
            "Vf: 0 - 3.3V | R_ds: 5 mOhm - 10 MOhm | Vgs bias: 0 - 5V",
            "Kelvin short zero + constant-current diode verification.",
            "Gate pull-downs and driver IC internals mask partial Gate leakage in-circuit.",
            "Remove MOSFET to test Gate oxide insulation (>10 MOhm) and Vgs switching latch/cutoff."
        },
        {
            ComponentTestModule::Transistor,
            "6. Transistor (BJT NPN/PNP / Digital Pre-Biased)",
            "Constant-Current Diode Tester (0.5 mA) + Dual-Ch hFE/Bias Fixture",
            "Verify B-E and B-C diode junctions, C-E open insulation, and internal R1/R2 ratios.",
            "Vf: 0 - 3.3V | R_bias: 1 kOhm - 100 kOhm",
            "Diode current accuracy +/-0.5% + resistance calibration.",
            "Base pull-up/down networks distort B-E/B-C drops and prevent true hFE testing on-board.",
            "Desolder transistor for C-E leakage and hFE gain verification."
        },
        {
            ComponentTestModule::Fuse,
            "7. Fuse & Resettable Polyfuse (PTC)",
            "4-Wire Milliohmmeter + Under-Load Differential mV Drop",
            "Cold 4-wire DCR across terminals; live differential voltage drop under rail load.",
            "1 mOhm - 100 Ohm (4-wire) | V_drop: 0 - 2 V",
            "4-wire Kelvin short zeroing (<0.5 mOhm).",
            "Downstream circuit paths can show misleading >50 Ohm continuity across an open fuse on 2-wire meters.",
            "Only needed if verifying thermal hysteresis recovery of a tripped PTC."
        },
        {
            ComponentTestModule::Connector,
            "8. Connector (FPC / Battery B2B / Display / USB-C)",
            "Diode-Mode Probe + 4-Wire Contact Resistance + Optical Microscope",
            "Pin-by-pin diode drop (Red on GND, Black on signal/power pad) vs verified board baseline + visual inspection.",
            "Vf: 0.000 - 3.300 V | Contact R: 5 mOhm - 10 Ohm",
            "1.0 mA diode cal + breakout adapter continuity check (<50 mOhm).",
            "Diode check only tests trace continuity to first IC ESD diode; AC-coupled MIPI/PCIe pads normally read OL.",
            "Replace housing if spring contacts are crushed, oxidized, or thermally deformed."
        },
        {
            ComponentTestModule::IcPmic,
            "9. IC / PMIC Diagnostic Assistance",
            "Multi-Channel Volt/Current Profiler + Diode Matrix + LWIR Thermal Camera",
            "Cold buck/LDO rail resistance sweep, controlled VPH_PWR current signature, sequencing & thermal capture.",
            "R: 0.01 Ohm - 10 MOhm | V: 0 - 5.5V | I: 10 uA - 5A | Temp: -20..250C",
            "Full ADC, 3-range shunt, and thermal emissivity calibration.",
            "CRITICAL: A hot PMIC may be dissipating heat into a shorted downstream load! Lift output coil before condemning PMIC.",
            "Reball/lift PMIC and probe empty BGA pads to separate IC internal short from PCB/SoC load short."
        },
        {
            ComponentTestModule::CpuRamPower,
            "10. CPU / SoC & RAM Power Diagnostics",
            "4-Wire Milliohmmeter + High-Speed Current Profiler + Thermal + USB Enum",
            "4-wire baseline check on VDD_CPU/GPU/MEM rails + power-button boot current curve analysis.",
            "R: 0.005 - 100 Ohm (1 mOhm res!) | I: 1 mA - 5 A",
            "Mandatory 4-wire Kelvin zeroing (normal 3nm/4nm SoC rails read 0.4 - 3.0 Ohms!).",
            "Low resistance (<3 Ohm) can be 100% normal on flagship SoCs; never call short without model reference floor.",
            "PoP RAM separation or SoC reball required to confirm internal silicon vs solder-joint faults."
        }
    };
    return profiles;
}

const ComponentModuleProfile& ComponentTestEngine::ProfileFor(ComponentTestModule mod) {
    const auto& all = AllProfiles();
    const size_t idx = static_cast<size_t>(mod);
    return (idx < all.size()) ? all[idx] : all.front();
}

ComponentTestResult ComponentTestEngine::RunModuleTest(
    hal::IMeasurementPod* pod,
    ComponentTestModule module,
    bool in_circuit,
    uint16_t channel,
    double nominal_expected,
    double tolerance_pct,
    bool has_verified_reference,
    double diode_current_ma,
    double lcr_freq_hz) {

    ComponentTestResult res;
    res.in_circuit = in_circuit;

    if (!pod || !pod->IsConnected()) {
        res.verdict = ComponentVerdict::IncompleteNoHardware;
        res.epistemic_tier = core::EpistemicTier::Unknown;
        res.summary = "Measurement Pod disconnected. Connect calibrated hardware to test.";
        res.confirmation_note = ProfileFor(module).required_instrument;
        return res;
    }

    core::MeasurementSample primary{};
    core::MeasurementSample secondary{};
    bool has_secondary = false;
    hal::LcrReading lcr{};
    bool has_lcr = false;

    switch (module) {
    case ComponentTestModule::Capacitor:
        pod->SetMeasurementMode(hal::PodMode::ColdResistance4W);
        if (!pod->ReadResistance4W(channel, primary)) {
            res.summary = "Pod resistance read failed: " + pod->LastError();
            return res;
        }
        res.samples.push_back(primary);
        if (pod->SetMeasurementMode(hal::PodMode::LcrAc, lcr_freq_hz) && pod->ReadLcr(lcr_freq_hz, lcr)) {
            has_lcr = true;
            res.lcr = lcr;
        }
        break;

    case ComponentTestModule::Resistor:
    case ComponentTestModule::Fuse:
        pod->SetMeasurementMode(hal::PodMode::ColdResistance4W);
        if (!pod->ReadResistance4W(channel, primary)) {
            res.summary = "Pod 4-wire resistance read failed: " + pod->LastError();
            return res;
        }
        res.samples.push_back(primary);
        break;

    case ComponentTestModule::Diode:
    case ComponentTestModule::Connector:
    case ComponentTestModule::Mosfet:
    case ComponentTestModule::Transistor:
        pod->SetMeasurementMode(hal::PodMode::DiodeSweep, diode_current_ma);
        if (!pod->ReadDiodeDrop(channel, diode_current_ma, primary)) {
            res.summary = "Pod diode-mode read failed: " + pod->LastError();
            return res;
        }
        res.samples.push_back(primary);
        if (module == ComponentTestModule::Mosfet || module == ComponentTestModule::Diode) {
            pod->SetMeasurementMode(hal::PodMode::ColdResistance4W);
            if (pod->ReadResistance4W(channel, secondary)) {
                has_secondary = true;
                res.samples.push_back(secondary);
            }
        }
        break;

    case ComponentTestModule::Inductor:
        pod->SetMeasurementMode(hal::PodMode::ColdResistance4W);
        if (!pod->ReadResistance4W(channel, primary)) {
            res.summary = "Pod DCR read failed: " + pod->LastError();
            return res;
        }
        res.samples.push_back(primary);
        if (pod->SetMeasurementMode(hal::PodMode::LcrAc, lcr_freq_hz) && pod->ReadLcr(lcr_freq_hz, lcr)) {
            has_lcr = true;
            res.lcr = lcr;
        }
        break;

    case ComponentTestModule::IcPmic:
    case ComponentTestModule::CpuRamPower:
        pod->SetMeasurementMode(hal::PodMode::ColdResistance4W);
        if (!pod->ReadResistance4W(channel, primary)) {
            res.summary = "Pod rail impedance read failed: " + pod->LastError();
            return res;
        }
        res.samples.push_back(primary);
        pod->SetMeasurementMode(hal::PodMode::DiodeSweep, diode_current_ma);
        if (pod->ReadDiodeDrop(channel, diode_current_ma, secondary)) {
            has_secondary = true;
            res.samples.push_back(secondary);
        }
        break;
    }

    auto evaluated = EvaluateReadings(
        module, in_circuit, primary,
        has_secondary ? &secondary : nullptr,
        has_lcr ? &lcr : nullptr,
        nominal_expected, tolerance_pct, has_verified_reference);
    evaluated.samples = std::move(res.samples);
    evaluated.lcr = res.lcr;
    return evaluated;
}

ComponentTestResult ComponentTestEngine::EvaluateReadings(
    ComponentTestModule module,
    bool in_circuit,
    const core::MeasurementSample& primary_dc,
    const core::MeasurementSample* secondary_dc,
    const hal::LcrReading* lcr,
    double nominal_expected,
    double tolerance_pct,
    bool has_verified_reference) {

    ComponentTestResult r;
    r.in_circuit = in_circuit;
    r.epistemic_tier = core::EpistemicTier::Measured;
    const double tol_frac = std::max(0.01, tolerance_pct / 100.0);

    std::ostringstream oss;

    switch (module) {
    case ComponentTestModule::Capacitor:
        if (!primary_dc.is_open_limit && primary_dc.value < 2.0) {
            r.verdict = in_circuit ? ComponentVerdict::SuspectAmbiguous : ComponentVerdict::FailFaulty;
            r.epistemic_tier = in_circuit ? core::EpistemicTier::Inferred : core::EpistemicTier::Measured;
            r.confidence_pct = in_circuit ? 55.0 : 98.0;
            oss << "Low DC resistance (" << primary_dc.value << " Ohm). "
                << (in_circuit ? "Rail short detected; individual cap NOT confirmed until lifted or thermally isolated."
                               : "Out-of-circuit capacitor dead short confirmed.");
            r.confirmation_note = in_circuit
                ? "Use Thermal-Tracer <=1.0V or lift candidate capacitor to confirm out-of-circuit."
                : "Replace shorted capacitor.";
        } else if (lcr && lcr->valid && has_verified_reference && nominal_expected > 0.0) {
            const double rel_err = std::abs(lcr->capacitance_f - nominal_expected) / nominal_expected;
            if (!in_circuit && rel_err <= tol_frac && lcr->esr_ohm < 5.0) {
                r.verdict = ComponentVerdict::Pass;
                r.confidence_pct = 97.0;
                oss << "Out-of-circuit capacitance within tolerance.";
            } else if (in_circuit) {
                r.verdict = ComponentVerdict::SuspectAmbiguous;
                r.epistemic_tier = core::EpistemicTier::Inferred;
                r.confidence_pct = 50.0;
                oss << "In-circuit LCR reflects parallel bank capacitance; lift one pad for exact value.";
                r.confirmation_note = "Lift one pad to isolate parallel decoupling network.";
            } else {
                r.verdict = ComponentVerdict::FailFaulty;
                r.confidence_pct = 96.0;
                oss << "Capacitance/ESR out of specification out-of-circuit.";
            }
        } else {
            r.verdict = has_verified_reference ? ComponentVerdict::Pass : ComponentVerdict::UnknownNoReference;
            r.confidence_pct = has_verified_reference ? 80.0 : 0.0;
            oss << (has_verified_reference ? "No DC short detected." : "No DC short; missing reference capacitance spec.");
        }
        break;

    case ComponentTestModule::Resistor:
        if (primary_dc.is_open_limit) {
            r.verdict = ComponentVerdict::FailFaulty;
            r.confidence_pct = 97.0;
            oss << "Open circuit (OL) across resistor terminals.";
            r.confirmation_note = "Inspect solder joints and replace open resistor.";
        } else if (!has_verified_reference || nominal_expected <= 0.0) {
            r.verdict = ComponentVerdict::UnknownNoReference;
            r.confidence_pct = 0.0;
            oss << "Measured " << primary_dc.value << " Ohm; enter verified nominal value to evaluate.";
        } else if (primary_dc.value > nominal_expected * (1.0 + tol_frac + 0.03)) {
            r.verdict = ComponentVerdict::FailFaulty;
            r.confidence_pct = 96.0;
            oss << "Measured " << primary_dc.value << " Ohm exceeds nominal " << nominal_expected << " Ohm (parallel paths cannot raise R).";
        } else if (primary_dc.value < nominal_expected * (1.0 - tol_frac - 0.03)) {
            r.verdict = in_circuit ? ComponentVerdict::SuspectAmbiguous : ComponentVerdict::FailFaulty;
            r.epistemic_tier = in_circuit ? core::EpistemicTier::Inferred : core::EpistemicTier::Measured;
            r.confidence_pct = in_circuit ? 45.0 : 98.0;
            oss << "Measured " << primary_dc.value << " Ohm below nominal " << nominal_expected << " Ohm.";
            r.confirmation_note = in_circuit ? "Parallel circuit path likely shunting resistor; lift one pad to confirm." : "Out-of-circuit low resistance fault.";
        } else {
            r.verdict = ComponentVerdict::Pass;
            r.confidence_pct = 96.0;
            oss << "Resistance within tolerance (" << primary_dc.value << " Ohm).";
        }
        break;

    case ComponentTestModule::Fuse:
        if (primary_dc.is_open_limit || primary_dc.value > 5.0) {
            r.verdict = ComponentVerdict::FailFaulty;
            r.confidence_pct = 98.0;
            oss << "Blown or high-resistance fuse (" << (primary_dc.is_open_limit ? "OL" : std::to_string(primary_dc.value) + " Ohm") << ").";
            r.confirmation_note = "Check downstream rail for shorts before replacing fuse.";
        } else {
            r.verdict = ComponentVerdict::Pass;
            r.confidence_pct = 97.0;
            oss << "Fuse continuity intact (" << primary_dc.value << " Ohm).";
        }
        break;

    case ComponentTestModule::Inductor:
        if (primary_dc.is_open_limit || primary_dc.value > 20.0) {
            r.verdict = ComponentVerdict::FailFaulty;
            r.confidence_pct = 97.0;
            oss << "Open or cracked inductor winding (DCR abnormal).";
        } else if (lcr && lcr->valid && !in_circuit && has_verified_reference && nominal_expected > 0.0) {
            if (lcr->inductance_h < nominal_expected * 0.6) {
                r.verdict = ComponentVerdict::FailFaulty;
                r.confidence_pct = 95.0;
                oss << "Out-of-circuit inductance collapsed (>40% drop -> shorted turns).";
            } else {
                r.verdict = ComponentVerdict::Pass;
                r.confidence_pct = 95.0;
                oss << "DCR and out-of-circuit inductance within limits.";
            }
        } else {
            r.verdict = in_circuit ? ComponentVerdict::SuspectAmbiguous : ComponentVerdict::Pass;
            r.confidence_pct = in_circuit ? 60.0 : 90.0;
            oss << "DCR = " << primary_dc.value << " Ohm."
                << (in_circuit ? " Lift coil to test true inductance/shorted turns." : "");
        }
        break;

    case ComponentTestModule::Diode:
    case ComponentTestModule::Mosfet:
    case ComponentTestModule::Transistor:
    case ComponentTestModule::Connector:
        if (primary_dc.is_open_limit) {
            r.verdict = has_verified_reference ? ComponentVerdict::FailFaulty : ComponentVerdict::SuspectAmbiguous;
            r.confidence_pct = has_verified_reference ? 90.0 : 60.0;
            oss << "Diode probe reads OL (Open Line). Note: normal on AC-coupled MIPI/PCIe pads.";
            r.confirmation_note = "Verify pad net against schematic/pinout table.";
        } else if (primary_dc.value < 0.03) {
            r.verdict = in_circuit ? ComponentVerdict::SuspectAmbiguous : ComponentVerdict::FailFaulty;
            r.confidence_pct = in_circuit ? 75.0 : 98.0;
            oss << "Near-zero diode drop (" << primary_dc.value << " V) indicates dead short or low-ohm coil path.";
            r.confirmation_note = in_circuit ? "Check schematic if node is a low-ohm buck rail or GND." : "Confirm short out-of-circuit.";
        } else if (has_verified_reference && nominal_expected > 0.0) {
            const double diff = std::abs(primary_dc.value - nominal_expected);
            if (diff <= std::max(0.05, nominal_expected * tol_frac)) {
                r.verdict = ComponentVerdict::Pass;
                r.confidence_pct = 92.0;
                oss << "Diode Vf = " << primary_dc.value << " V matches verified baseline.";
            } else {
                r.verdict = ComponentVerdict::SuspectAmbiguous;
                r.epistemic_tier = core::EpistemicTier::Inferred;
                r.confidence_pct = 75.0;
                oss << "Diode Vf = " << primary_dc.value << " V deviates from reference " << nominal_expected << " V.";
                r.confirmation_note = "Verify probe polarity (Red on GND) and inspect IC/ESD path.";
            }
        } else {
            r.verdict = ComponentVerdict::UnknownNoReference;
            r.confidence_pct = 0.0;
            oss << "Measured Vf = " << primary_dc.value << " V (no reference diode range stored).";
        }
        (void)secondary_dc;
        break;

    case ComponentTestModule::IcPmic:
    case ComponentTestModule::CpuRamPower:
        if (!has_verified_reference) {
            r.verdict = ComponentVerdict::UnknownNoReference;
            r.confidence_pct = 0.0;
            oss << "Measured R = " << primary_dc.value << " Ohm. Model-specific rail floor required before judging CPU/PMIC rails!";
            r.confirmation_note = "Import/capture golden-board rail baseline (healthy SoC cores often read 0.4 - 3.0 Ohm).";
        } else if (!primary_dc.is_open_limit && primary_dc.value < nominal_expected) {
            r.verdict = ComponentVerdict::SuspectAmbiguous;
            r.epistemic_tier = core::EpistemicTier::Inferred;
            r.confidence_pct = 70.0;
            oss << "Measured R (" << primary_dc.value << " Ohm) below verified minimum floor (" << nominal_expected << " Ohm).";
            r.confirmation_note = "Isolate buck inductor or use thermal camera at <=1.0V to separate PMIC vs SoC vs capacitor short.";
        } else {
            r.verdict = ComponentVerdict::Pass;
            r.confidence_pct = 90.0;
            oss << "Rail cold resistance (" << primary_dc.value << " Ohm) above verified safe floor.";
        }
        break;
    }

    r.summary = oss.str();
    return r;
}

} // namespace mahdi::engines
