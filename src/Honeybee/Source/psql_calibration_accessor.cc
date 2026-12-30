#include "psql_calibration_accessor.hh"

#include <stdexcept>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <regex>
#include "error_logger.hh"

using namespace std;

namespace honeybee {

static string build_lambda(const string& t_lambda_template,
                                 const vector<string>& actuals)
{
    // Parse ex: "x1,x2,x3: function(x1, x2, x3)"
    size_t colon_pos = t_lambda_template.find(':');
    if (colon_pos == string::npos) {
        throw runtime_error("lambda template invalid: missing colon");
    }
    
    string dummy_list = t_lambda_template.substr(0, colon_pos);
    string function_expr = t_lambda_template.substr(colon_pos + 2);  // skip ": "
    
    // Count dummies by counting commas in dummy_list
    size_t num_dummies = 1 + count(dummy_list.begin(), dummy_list.end(), ',');
    
    if (num_dummies != actuals.size()) {
        throw runtime_error("parameter count mismatch: " + to_string(num_dummies) 
                            + " dummies vs " + to_string(actuals.size()) + " actuals");
    }
    
    // Build actual parameter list: "sensor_a, sensor_b, sensor_c"
    string actual_params;
    for (size_t i = 0; i < actuals.size(); ++i) {
        if (i > 0) {
            actual_params += ", ";
        }
        actual_params += actuals[i];
    }
    
    // Substitute x1->sensor_a, x2->sensor_b, .. in function expression
    // Assumes dummies follow x1, x2, x3... pattern(will enforce in the UI, inputing stage)
    for (size_t i = 0; i < actuals.size(); ++i) {
        string dummy = "x" + to_string(i + 1);
        size_t pos = 0;
        
        while ((pos = function_expr.find(dummy, pos)) != string::npos) {
            function_expr.replace(pos, dummy.length(), actuals[i]);
            pos += actuals[i].length();
        }
    }
    
    return actual_params + ": " + function_expr;
}

psql_calibration_accessor::psql_calibration_accessor(string connection_uri, string table_name)
    : f_pgsql(std::move(connection_uri)), f_table_name(std::move(table_name))
{
}



// Fetch overlapping records and preserve null lambdas for history resolution.
vector<calibration_record> psql_calibration_accessor::get_history(
    const string& entity_key, double query_from, double query_to)
{
    if (entity_key.empty() || !isfinite(query_from) || !isfinite(query_to) || query_from >= query_to) {
        throw invalid_argument("calibration history: invalid entity key or requested range");
    }
    if (!regex_match(f_table_name, regex("[a-zA-Z_][a-zA-Z0-9_]*"))) {
        throw invalid_argument("calibration history: invalid table name");
    }

    string t_sql = (string("")
        + "SELECT input_source, additional_input_sources, lambda, "
        + "extract(epoch from valid_from), extract(epoch from valid_to), "
        + "extract(epoch from change_made), extract(epoch from entry_made), event_id "
        + "FROM " + f_table_name + " WHERE entity_key = $1 "
        + "AND ((valid_from < to_timestamp($3::double precision) "
        + "AND valid_to > to_timestamp($2::double precision)) "
        + "OR valid_from IS NULL OR valid_to IS NULL OR valid_from > valid_to)"
    );

    vector<calibration_record> t_records;
    auto t_handler = [&](int a_row, int a_col, const char* a_value) {
        if (a_col == 0) {
            t_records.emplace_back();
            t_records.back().entity_key = entity_key;
        }
        auto& t_record = t_records.at(a_row);
        if (a_col >= 3 && !a_value) {
            throw runtime_error("calibration history: missing required field for " + entity_key);
        }
        switch (a_col) {
            case 0: t_record.input_source = a_value ? a_value : ""; break;
            case 1: t_record.additional_input_sources = a_value ? a_value : ""; break;
            case 2:
                t_record.has_lambda = a_value != nullptr;
                t_record.lambda = a_value ? a_value : "";
                break;
            case 3: t_record.valid_from = stod(a_value); break;
            case 4: t_record.valid_to = stod(a_value); break;
            case 5: t_record.change_made = stod(a_value); break;
            case 6: t_record.entry_made = stod(a_value); break;
            case 7: t_record.event_id = stoll(a_value); break;
        }
    };

    f_pgsql.query_params(t_sql, {entity_key, to_string(query_from), to_string(query_to)}, t_handler);
    return t_records;
}

string psql_calibration_accessor::build_sql(const string& entity_key, double query_from, double query_to) const
{
    string t_sql = (string("")
        + "SELECT input_source, additional_input_sources, lambda "
        + "FROM " + f_table_name + " "
        + "WHERE entity_key = '" + entity_key + "' "
        + "AND to_timestamp(" + to_string(query_from) + ") >= valid_from "
        + "AND to_timestamp(" + to_string(query_from) + ") < valid_to "
        + "ORDER BY change_made desc, entry_made desc, event_id desc limit 1"
    );
    return t_sql;
}

string psql_calibration_accessor::get_lambda(const string& entity_key, double query_from, double query_to)
{
    auto& t_logger = error_logger::instance();
    hINFO("\n\n\n\n========== TEST: CALIBRATION ACCESSOR ==========");

    string t_input_source;
    string t_additional_input_sources;
    string t_lambda_template;
    string t_sql = build_sql(entity_key, query_from, query_to);

    hINFO("CALIBRATION SQL: ");
    hINFO("    " << t_sql);

    int t_result = f_pgsql.query(t_sql, [&](int a_row, int a_col, const char* a_value) {
        if (a_row == 0) {
            if (a_col == 0 && a_value != nullptr) {
                t_input_source = a_value;
            }
            else if (a_col == 1 && a_value != nullptr) {
                t_additional_input_sources = a_value;
            }
            else if (a_col == 2 && a_value != nullptr) {
                t_lambda_template = a_value;
            }
        }
    });

    if (t_result < 0) {
        string t_message = string("psql_calibration_accessor: query failed for entity_key: ")
                                    + entity_key + " SQL: " + t_sql;
        t_logger.error("calibration_accessor", "db_query_error", t_message);
        throw runtime_error(t_message);
    }

    if (t_lambda_template.empty()) {
        string t_message = string("psql_calibration_accessor: no calibration found for entity_key: ")
                                     + entity_key;
        t_logger.error("calibration_accessor", "no_calibration", t_message);
        throw runtime_error(t_message);
    }
    
    // combine primary + additional (comma-separated)
    vector<string> t_actuals;
    t_actuals.push_back(t_input_source);
    
    if (!t_additional_input_sources.empty()) {
        istringstream iss(t_additional_input_sources);
        string token;
        while (getline(iss, token, ',')) {
            size_t start = token.find_first_not_of(" \t");
            if (start != string::npos) {
                size_t end = token.find_last_not_of(" \t");
                t_actuals.push_back(token.substr(start, end - start + 1));
            }
        }
    }
    
    //post test move back to 
    // return build_lambda(t_lambda_template, t_actuals);
    
    // Reconstruct lambda with actual sensor names
    string t_lambda = build_lambda(t_lambda_template, t_actuals);
    //Test: verify the DB row and reconstructed lambda returned to calibration.
    hINFO("[Test][Accessor] Calibration lambda for " << entity_key << ": " << t_lambda);
    return t_lambda;
}

}  // namespace honeybee