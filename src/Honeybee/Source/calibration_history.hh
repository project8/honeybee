/*
 * calibration_history.hh
 */

#ifndef HONEYBEE_CALIBRATION_HISTORY_HH_
#define HONEYBEE_CALIBRATION_HISTORY_HH_ 1

#include <cstdint>
#include <string>
#include <vector>

namespace honeybee {
    struct calibration_record {
        std::string entity_key;
        std::string input_source;
        std::string additional_input_sources;
        std::string lambda;
        bool has_lambda;
        double valid_from;
        double valid_to;
        double change_made;
        double entry_made;
        std::int64_t event_id;
    };

    struct calibration_period {
        double from;
        double to;
        bool has_record;
        calibration_record record;
    };

    std::vector<calibration_period> resolve_calibration_history(
        const std::vector<calibration_record>& a_records, double a_from, double a_to);
    std::vector<double> effective_calibration_changes(
        const std::vector<calibration_period>& a_periods);
}

#endif
