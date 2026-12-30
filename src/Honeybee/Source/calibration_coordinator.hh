/*
 * calibration_coordinator.hh
 */

#ifndef HONEYBEE_CALIBRATION_COORDINATOR_HH_
#define HONEYBEE_CALIBRATION_COORDINATOR_HH_ 1

#include <string>
#include <vector>
#include "series.hh"

namespace honeybee {
    class data_source;
    class sensor_table;

    class calibration_coordinator {
      public:
        //sensor specific
        struct change {
            int sensor;
            std::string entity_key;
            double timestamp;
        };
        // general
        struct window {
            double from;
            double to;
        };

        calibration_coordinator(const sensor_table& a_sensor_table, data_source& a_data_source);

        std::vector<change> find_changes(const std::vector<int>& a_sensors,
                                         double a_from, double a_to);
        std::vector<window> plan_windows(double a_from, double a_to,
                                         const std::vector<change>& a_changes);

        void warn_and_stop(const std::vector<change>& a_changes);

        std::vector<std::vector<series>> read_windows(const std::vector<int>& a_sensors,
                                                      const std::string& a_value_column,
                                                      const std::vector<window>& a_windows,
                                                      double a_resampling_interval,
                                                      const std::string& a_reducer);
        std::vector<series> merge_windows(const std::vector<std::vector<series>>& a_results,
                                          double a_from, double a_to);

      private:
        const sensor_table& f_sensor_table;
        data_source& f_data_source;
    };
}

#endif
