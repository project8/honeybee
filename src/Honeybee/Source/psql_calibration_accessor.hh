/*
 * psql_calibration_accessor.hh
 */

#ifndef HONEYBEE_PSQL_CALIBRATION_ACCESSOR_HH_
#define HONEYBEE_PSQL_CALIBRATION_ACCESSOR_HH_ 1

#include "calibration_accessor.hh"
#include "pgsql.hh"
#include <string>

using namespace std;

namespace honeybee {
    class psql_calibration_accessor : public calibration_accessor {
        public:
            psql_calibration_accessor(string connection_uri, string table_name);

            string get_lambda( const string& entity_key, double query_from, double query_to) 
                                override;
            vector<calibration_record> get_history(const string& entity_key,
                                                   double query_from, double query_to) override;
        private:
            string build_sql(const string& entity_key, double query_from, double query_to) const;
            pgsql f_pgsql;
            string f_table_name;
    };         
}

#endif

// How is the time range being provided for this part, because it's not int he CLI 
// 