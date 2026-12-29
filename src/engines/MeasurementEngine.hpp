#pragma once

#include "core/EpistemicTypes.hpp"
#include "core/RingBuffer.hpp"
#include <deque>
#include <filesystem>
#include <mutex>
#include <vector>

namespace mahdi::engines {

struct TelemetryPoint {
    double time_s = 0.0;
    double voltage_v = 0.0;
    double current_a = 0.0;
    double power_w = 0.0;
    double temp_c = 0.0;
    bool pod_valid = false;
    bool psu_valid = false;
    bool thermal_valid = false;
};

class MeasurementEngine {
public:
    void PushTelemetry(const core::LiveTelemetryFrame& frame);
    void PushSingleSample(const core::MeasurementSample& sample);

    std::vector<TelemetryPoint> SnapshotTimeline(size_t max_points = 3600) const;
    std::vector<core::MeasurementSample> SnapshotRecentSamples(size_t max_count = 200) const;
    core::LiveTelemetryFrame LatestFrame() const;

    void SetSpikeTriggerCurrentA(double threshold_a);
    double SpikeTriggerCurrentA() const;
    bool SpikeTriggeredRecently() const;
    void AcknowledgeTrigger();

    void ClearHistory();
    bool ExportTimelineCsv(const std::filesystem::path& csv_path) const;

private:
    mutable std::mutex mutex_;
    uint64_t t0_us_ = 0;
    std::deque<TelemetryPoint> timeline_;
    std::deque<core::MeasurementSample> samples_;
    core::LiveTelemetryFrame latest_{};
    double spike_trigger_a_ = 2.0;
    bool spike_triggered_ = false;
    static constexpr size_t kMaxTimeline = 18000; // ~5-15 mins @ 20-60 Hz
    static constexpr size_t kMaxSamples = 1000;
};

} // namespace mahdi::engines
