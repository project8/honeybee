/*
 * calibration_coordinator.cc
 */

#include "calibration_coordinator.hh"
#include "data_source.hh"
#include "db_calibration.hh"
#include "error_logger.hh"
#include "sensor_table.hh"

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <sstream>
#include <stdexcept>

namespace honeybee {

calibration_coordinator::calibration_coordinator(const sensor_table& a_sensor_table,
                                                 data_source& a_data_source)
    : f_sensor_table(a_sensor_table), f_data_source(a_data_source) {}

// Find changes in the requested sensors and their calibration input chains
std::vector<calibration_coordinator::change> calibration_coordinator::find_changes(
    const std::vector<int>& a_sensors, double a_from, double a_to)
{
    if (!std::isfinite(a_from) || !std::isfinite(a_to) || a_from >= a_to) {
        throw std::invalid_argument("calibration_coordinator: invalid requested range");
    }

    std::vector<change> t_changes;
    std::set<int> t_chain;
    std::function<void(int, double, double)> t_find;
    t_find = [&](int a_sensor, double a_start, double a_stop) {
        if (a_sensor == 0) {
            return;
        }
        const auto& t_sensor = f_sensor_table[a_sensor];
        if (!t_sensor) {
            throw std::runtime_error("calibration_coordinator: unknown sensor " + std::to_string(a_sensor));
        }
        auto t_calibration = t_sensor.get_calibration_object();
        if (!t_calibration) {
            return;
        }
        if (!t_chain.insert(a_sensor).second) {
            throw std::runtime_error("calibration_coordinator: circular calibration input for sensor "
                                     + std::to_string(a_sensor));
        }

        auto t_db_calibration = std::dynamic_pointer_cast<db_calibration>(t_calibration);
        if (t_db_calibration) {
            auto t_records = t_db_calibration->get_history(a_start, a_stop); ///
            auto t_periods = resolve_calibration_history(t_records, a_start, a_stop); ///
            for (double t_time: effective_calibration_changes(t_periods)) { ///
                t_changes.push_back({a_sensor, t_db_calibration->get_entity_key(), t_time});
            }
            for (const auto& t_period: t_periods) {
                if (!t_period.has_record || !t_period.record.has_lambda) {
                    continue;
                }
                if (!t_period.record.additional_input_sources.empty()) {
                    throw std::runtime_error("calibration_coordinator: multiple inputs are not supported for "
                                             + t_db_calibration->get_entity_key());
                }
                const auto& t_input = t_period.record.input_source;
                auto t_matches = f_sensor_table.find_like(name_chain(t_input, "./-_"));
                if (t_input.empty() || t_matches.size() != 1) {
                    error_logger::instance().error(
                        "calibration_coordinator", "invalid_input",
                        "sensor " + std::to_string(a_sensor) + ": unable to resolve calibration input: " + t_input);
                    continue;
                }
                t_find(t_matches.front(), t_period.from, t_period.to);
            }
        }
        else {
            t_find(t_calibration->get_input_sensor(), a_start, a_stop);
        }
        t_chain.erase(a_sensor);
    };

    for (int t_sensor: a_sensors) {
        t_find(t_sensor, a_from, a_to);
    }
    std::sort(t_changes.begin(), t_changes.end(), [](const change& a_left, const change& a_right) {
        if (a_left.timestamp != a_right.timestamp) return a_left.timestamp < a_right.timestamp;
        if (a_left.sensor != a_right.sensor) return a_left.sensor < a_right.sensor;
        return a_left.entity_key < a_right.entity_key;
    });
    t_changes.erase(std::unique(t_changes.begin(), t_changes.end(), [](const change& a_left, const change& a_right) {
        return a_left.timestamp == a_right.timestamp && a_left.sensor == a_right.sensor
            && a_left.entity_key == a_right.entity_key;
    }), t_changes.end());
    return t_changes;
}

// Divide the requested range at the effective change times
std::vector<calibration_coordinator::window> calibration_coordinator::plan_windows(
    double a_from, double a_to, const std::vector<change>& a_changes)
{
    if (!std::isfinite(a_from) || !std::isfinite(a_to) || a_from >= a_to) {
        throw std::invalid_argument("calibration_coordinator: invalid requested range");
    }
    std::vector<double> t_boundaries{a_from, a_to};
    for (const auto& t_change: a_changes) {
        if (!std::isfinite(t_change.timestamp)) {
            throw std::invalid_argument("calibration_coordinator: invalid change timestamp");
        }
        if (t_change.timestamp > a_from && t_change.timestamp < a_to) {
            t_boundaries.push_back(t_change.timestamp);
        }
    }
    std::sort(t_boundaries.begin(), t_boundaries.end());
    t_boundaries.erase(std::unique(t_boundaries.begin(), t_boundaries.end()), t_boundaries.end());
    std::vector<window> t_windows;
    for (size_t i = 0; i + 1 < t_boundaries.size(); ++i) {
        t_windows.push_back({t_boundaries[i], t_boundaries[i + 1]});
    }
    return t_windows;
}

// Stop with a message describing the changes; return normally when there are none
void calibration_coordinator::warn_and_stop(const std::vector<change>& a_changes)
{
    if (a_changes.empty()) {
        return;
    }
    std::ostringstream t_message;
    t_message << "calibration changes detected:";
    for (const auto& t_change: a_changes) {
        t_message << " sensor " << t_change.sensor << " (" << t_change.entity_key
                  << ") at " << t_change.timestamp << ";";
    }
    throw std::runtime_error(t_message.str());
}

// Run the existing data-source read once per window
std::vector<std::vector<series>> calibration_coordinator::read_windows(
    const std::vector<int>& a_sensors, const std::string& a_value_column,
    const std::vector<window>& a_windows, double a_resampling_interval,
    const std::string& a_reducer)
{
    if (a_windows.empty()) {
        throw std::invalid_argument("calibration_coordinator: no windows to read");
    }
    std::vector<std::vector<series>> t_results;
    for (size_t i = 0; i < a_windows.size(); ++i) {
        const auto& t_window = a_windows[i];
        if (!std::isfinite(t_window.from) || !std::isfinite(t_window.to)
            || t_window.from >= t_window.to
            || (i > 0 && a_windows[i - 1].to != t_window.from)) {
            throw std::invalid_argument("calibration_coordinator: invalid or noncontiguous windows");
        }
        auto t_series = f_data_source.read(a_sensors, a_value_column, t_window.from, t_window.to,
                                           a_resampling_interval, a_reducer);
        if (t_series.size() != a_sensors.size()) {
            throw std::runtime_error("calibration_coordinator: unexpected sensor count");
        }
        for (const auto& t_sensor_series: t_series) {
            for (double t_time: t_sensor_series.t()) {
                if (!std::isfinite(t_time) || t_time < t_window.from || t_time >= t_window.to) {
                    throw std::runtime_error("calibration_coordinator: data outside its window");
                }
            }
        }
        t_results.push_back(std::move(t_series));
    }
    return t_results;
}

// Combine window results by sensor
std::vector<series> calibration_coordinator::merge_windows(
    const std::vector<std::vector<series>>& a_results, double a_from, double a_to)
{
    if (!std::isfinite(a_from) || !std::isfinite(a_to) || a_from >= a_to) {
        throw std::invalid_argument("calibration_coordinator: invalid requested range");
    }
    if (a_results.empty()) {
        throw std::invalid_argument("calibration_coordinator: no window results to merge");
    }
    std::vector<series> t_merged;
    for (size_t i = 0; i < a_results.front().size(); ++i) {
        t_merged.emplace_back(a_from, a_to);
    }
    for (const auto& t_window: a_results) {
        if (t_window.size() != t_merged.size()) {
            throw std::invalid_argument("calibration_coordinator: inconsistent sensor counts");
        }
        for (size_t i = 0; i < t_window.size(); ++i) {
            const auto& t_series = t_window[i];
            if (t_series.t().size() != t_series.x().size()) {
                throw std::invalid_argument("calibration_coordinator: mismatched series data");
            }
            for (size_t j = 0; j < t_series.t().size(); ++j) {
                t_merged[i].emplace_back(t_series.t()[j], t_series.x()[j]);
            }
        }
    }
    return t_merged;
}

}
