/*
 * kebap_calibration.hh
 */

#ifndef HONEYBEE_KEBAP_CALIBRATION_HH_
#define HONEYBEE_KEBAP_CALIBRATION_HH_ 1

#include <string>
#include <memory>
#include <kebap/Kebap.h>
#include "calibration.hh"


namespace honeybee {
    using namespace std;
    
    class sensor;
    class sensor_table;
    class evaluator;

    class kebap_calibration : public calibration {
      public:
        kebap_calibration(const sensor& a_sensor, const sensor_table& a_sensor_table,
                         kebap::KPParser* a_parser, const string& a_ktf_path, int a_line_number = 0);
        ~kebap_calibration() override = default;
        
        double operator()(double x) override;
        string get_error_context() const override;

      protected:
        void prepare_expression(const string& a_lambda);
        
      private:
        kebap::KPParser* f_parser;
        const sensor_table* f_sensor_table;
        string f_ktf_path;
        int f_line_number;
        string f_expression_text;
        shared_ptr<evaluator> f_evaluator;
    };
    
}
#endif
