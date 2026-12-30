/*
 * pgsql.cc
 *
 *  Created on: Oct 21, 2020
 *      Author: Sanshiro Enomoto <sanshiro@uw.edu>
 */

#include "utils.hh"
#include "error_logger.hh"
#include "pgsql.hh"
#include <iostream>
#include <string>
#include <functional>
#include <memory>
#include <libpq-fe.h>

using namespace std;
using namespace honeybee;


pgsql::pgsql(string a_uri)
: f_uri(a_uri)
{
    f_connection = 0;
}

void pgsql::set_db(string a_uri)
{
    f_uri = a_uri;
}

int pgsql::query(const string& a_sql, handler a_handler, bool a_header_enabled)
{
    return query_impl(a_sql, {}, a_handler, a_header_enabled, false);
}

// Execute a parameterized query, passing SQL null values to the handler as nullptr.
int pgsql::query_params(const string& a_sql, const vector<string>& a_params,
                        handler a_handler, bool a_header_enabled)
{
    return query_impl(a_sql, a_params, a_handler, a_header_enabled, true);
}

// Share connection and result handling between regular and parameterized queries.
int pgsql::query_impl(const string& a_sql, const vector<string>& a_params,
                      handler a_handler, bool a_header_enabled, bool a_nulls_enabled)
{
    if (! f_connection) {
        if (f_uri.substr(0, 13) != "postgresql://") {
            f_uri = "postgresql://" + f_uri;
        }
        hINFO("connecting to DB (" + f_uri + ")...");
        auto connection = PQconnectdb(f_uri.c_str());
        if (PQstatus(connection) == CONNECTION_BAD) {
            throw std::runtime_error(string("DB Connection: ") + PQerrorMessage(connection));
        }
        f_connection = connection;
        hINFO("    DB connected.");
    }
    
    vector<const char*> t_params;
    for (const auto& t_param: a_params) {
        t_params.push_back(t_param.c_str());
    }
    auto* t_response = a_nulls_enabled
        ? PQexecParams(f_connection, a_sql.c_str(), static_cast<int>(t_params.size()),
                       nullptr, t_params.data(), nullptr, nullptr, 0)
        : PQexec(f_connection, a_sql.c_str());
    std::unique_ptr<PGresult, decltype(&PQclear)> t_result(t_response, &PQclear);
    auto* resp = t_result.get();
    if (!resp) {
        throw std::runtime_error(string("SQL: ") + PQerrorMessage(f_connection));
    }
    if (PQresultStatus(resp) != PGRES_TUPLES_OK) {
        throw std::runtime_error(string("SQL: ") + PQerrorMessage(f_connection));
    }
    
    int n = PQntuples(resp);
    int m = PQnfields(resp);
    if (a_header_enabled) {
        for (int col = 0; col < m; col++) {
            a_handler(-1, col, PQfname(resp, col));
        }
    }
    for (int row = 0; row < n; row++) {
        for (int col = 0; col < m; col++) {
            a_handler(row, col, a_nulls_enabled && PQgetisnull(resp, row, col)
                ? nullptr : PQgetvalue(resp, row, col));
        }
    }
    
    return n;
}

vector<string> pgsql::get_table_list()
{
    vector<string> t_tables;
    string t_sql = "select tablename from pg_tables where schemaname='public'";
    this->query(t_sql, [&](int a_row, int a_col, const char* a_value) {
        t_tables.emplace_back(a_value);
    });

    return t_tables;
}

vector<string> pgsql::get_column_list(const string& a_table_name)
{
    vector<string> t_fields;
    string t_sql = "select * from " + a_table_name + " limit 1";
    auto t_handler = [&](int a_row, int a_col, const char* a_value) {
        if (a_row < 0) {
            t_fields.emplace_back(a_value);
        }
    };
    this->query(t_sql, t_handler, true);

    return t_fields;
}
