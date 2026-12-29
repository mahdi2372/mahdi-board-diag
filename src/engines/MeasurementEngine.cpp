#include "engines/MeasurementEngine.hpp"
#include <fstream>
#include <iomanip>

namespace mahdi::engines {

void MeasurementEngine::PushTelemetry(const core::LiveTelemetryFrame& frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (t0_us_ == 0 && frame.timestamp_us > 0) {
        t0_us_ = frame.timestamp_us;
    }
    const double t_sec = (frame.timestamp_us >= t0_us_)
        ? static_cast<double>(frame.timestamp_us - t0_us_) * 1e-6
        : 0.0;

    latest_ = frame;
    if ((frame.pod_valid || frame.psu_valid) && frame.current_a >= spike_trigger_a_) {
        spike_triggered_ = true;
    }

    TelemetryPoint pt;
    pt.time_s = t_sec;
    pt.voltage_v = frame.vbat_v;
    pt.current_a = frame.current_a;
    pt.power_w = frame.power_w;
    pt.temp_c = frame.board_max_temp_c;
    pt.pod_valid = frame.pod_valid;
    pt.psu_valid = frame.psu_valid;
    pt.thermal_valid = frame.thermal_valid;

    timeline_.push_back(pt);
    while (timeline_.size() > kMaxTimeline) {
        timeline_.pop_front();
    }
}

void MeasurementEngine::PushSingleSample(const core::MeasurementSample& sample) {
    std::lock_guard<std::mutex> lock(mutex_);
    samples_.push_front(sample);
    while (samples_.size() > kMaxSamples) {
        samples_.pop_back();
    }
}

std::vector<TelemetryPoint> MeasurementEngine::SnapshotTimeline(size_t max_points) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (timeline_.size() <= max_points) {
        return {timeline_.begin(), timeline_.end()};
    }
    const auto start = timeline_.end() - static_cast<std::ptrdiff_t>(max_points);
    return {start, timeline_.end()};
}

std::vector<core::MeasurementSample> MeasurementEngine::SnapshotRecentSamples(size_t max_count) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (samples_.size() <= max_count) {
        return {samples_.begin(), samples_.end()};
    }
    return {samples_.begin(), samples_.begin() + static_cast<std::ptrdiff_t>(max_count)};
}

core::LiveTelemetryFrame MeasurementEngine::LatestFrame() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return latest_;
}

void MeasurementEngine::SetSpikeTriggerCurrentA(double threshold_a) {
    std::lock_guard<std::mutex> lock(mutex_);
    spike_trigger_a_ = threshold_a;
}

double MeasurementEngine::SpikeTriggerCurrentA() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return spike_trigger_a_;
}

bool MeasurementEngine::SpikeTriggeredRecently() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return spike_triggered_;
}

void MeasurementEngine::AcknowledgeTrigger() {
    std::lock_guard<std::mutex> lock(mutex_);
    spike_triggered_ = false;
}

void MeasurementEngine::ClearHistory() {
    std::lock_guard<std::mutex> lock(mutex_);
    timeline_.clear();
    samples_.clear();
    t0_us_ = 0;
    spike_triggered_ = false;
}

bool MeasurementEngine::ExportTimelineCsv(const std::filesystem::path& csv_path) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ofstream out(csv_path, std::ios::trunc);
    if (!out.is_open()) return false;
    out << "time_s,voltage_v,current_a,power_w,board_max_temp_c,pod_valid,psu_valid,thermal_valid\n";
    out << std::fixed << std::setprecision(6);
    for (const auto& pt : timeline_) {
        out << pt.time_s << ','
            << pt.voltage_v << ','
            << pt.current_a << ','
            << pt.power_w << ','
            << pt.temp_c << ','
            << (pt.pod_valid ? 1 : 0) << ','
            << (pt.psu_valid ? 1 : 0) << ','
            << (pt.thermal_valid ? 1 : 0) << '\n';
    }
    return out.good();
}

} // namespace mahdi::engines
