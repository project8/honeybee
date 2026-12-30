/*
 * calibration_history.cc
 */

#include "calibration_history.hh"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace honeybee {

// Divide the requested range at validity boundaries and select the newest valid record
// for each period; periods without a valid record represent gaps.
std::vector<calibration_period> resolve_calibration_history(
    const std::vector<calibration_record>& a_records, double a_from, double a_to)
{
    // Validate the requested time range
    if (!std::isfinite(a_from) || !std::isfinite(a_to) || a_from >= a_to) {
        throw std::invalid_argument("calibration history: invalid requested range");
    }

    // Collect validity boundaries within the request
    std::vector<double> t_boundaries{a_from, a_to};
    for (const auto& t_record: a_records) {
        if (t_record.entity_key != a_records.front().entity_key) {
            throw std::invalid_argument("calibration history: records contain multiple entity keys");
        }
        if (std::isnan(t_record.valid_from) || std::isnan(t_record.valid_to)
            || t_record.valid_from > t_record.valid_to
            || !std::isfinite(t_record.change_made) || !std::isfinite(t_record.entry_made)) {
            throw std::invalid_argument("calibration history: invalid record timestamps");
        }
        if (t_record.valid_from > a_from && t_record.valid_from < a_to) {
            t_boundaries.push_back(t_record.valid_from);
        }
        if (t_record.valid_to > a_from && t_record.valid_to < a_to) {
            t_boundaries.push_back(t_record.valid_to);
        }
    }
    // Sort boundaries and remove duplicates
    std::sort(t_boundaries.begin(), t_boundaries.end());
    t_boundaries.erase(std::unique(t_boundaries.begin(), t_boundaries.end()), t_boundaries.end());

    // Select the newest valid record for each period
    std::vector<calibration_period> t_periods;
    for (size_t i = 0; i + 1 < t_boundaries.size(); ++i) {
        const auto t_from = t_boundaries[i];
        const calibration_record* t_winner = nullptr;
        for (const auto& t_record: a_records) {
            if (t_record.valid_from > t_from || t_record.valid_to <= t_from) {
                continue;
            }
            if (!t_winner || t_record.change_made > t_winner->change_made
                || (t_record.change_made == t_winner->change_made
                    && t_record.entry_made > t_winner->entry_made)) {
                t_winner = &t_record;
            }
            else if (t_record.change_made == t_winner->change_made
                     && t_record.entry_made == t_winner->entry_made) {
                if (t_record.event_id > t_winner->event_id) {
                    t_winner = &t_record;
                }
            }
        }
        // Extend adjacent periods with the same winner or gap
        if (!t_periods.empty()
            && t_periods.back().has_record == (t_winner != nullptr)
            && (!t_winner || t_periods.back().record.event_id == t_winner->event_id)) {
            t_periods.back().to = t_boundaries[i + 1];
        }
        else {
            t_periods.push_back({t_from, t_boundaries[i + 1], t_winner != nullptr,
                                 t_winner ? *t_winner : calibration_record{}});
        }
    }
    return t_periods;
}

// Find boundaries where the selected input or lambda changes, including gaps and null lambdas.
std::vector<double> effective_calibration_changes(const std::vector<calibration_period>& a_periods)
{
    std::vector<double> t_changes;
    for (size_t i = 1; i < a_periods.size(); ++i) {
        const auto* t_previous = a_periods[i - 1].has_record ? &a_periods[i - 1].record : nullptr;
        const auto* t_current = a_periods[i].has_record ? &a_periods[i].record : nullptr;
        const bool t_same = (!t_previous && !t_current)
            || (t_previous && t_current
                && t_previous->input_source == t_current->input_source
                && t_previous->additional_input_sources == t_current->additional_input_sources
                && t_previous->has_lambda == t_current->has_lambda
                && t_previous->lambda == t_current->lambda);
        if (!t_same) {
            t_changes.push_back(a_periods[i].from);
        }
    }
    return t_changes;
}

}
