/*
 * calibration_accessor.hh
 */

#ifndef HONEYBEE_CALIBRATION_ACCESSOR_HH_
#define HONEYBEE_CALIBRATION_ACCESSOR_HH_ 1

#include <memory>
#include <string>
#include "calibration_history.hh"

namespace honeybee {
  class calibration_accessor {
    public:
      virtual ~calibration_accessor() = default;

      virtual std::string get_lambda( const std::string& entity_key, double query_from,
                                double query_to) = 0;
      // Fetch an entity's calibration records relevant to the requested range.
      virtual std::vector<calibration_record> get_history(
          const std::string& entity_key, double query_from, double query_to) = 0;
  };
} // namespace honeybee

#endif
