add_library(HoneybeeLib STATIC
  honeybee.cc
  calibration.cc
  calibration_coordinator.cc
  calibration_history.cc
  calibration_factory.cc
  db_calibration.cc
  data_source.cc
  pgsql.cc
  psql_calibration_accessor.cc
  sensor_table.cc
  sensor_config.cc
  sensor_config_by_ktf.cc
  system_config.cc
  kebap_calibration.cc
  series.cc
  utils.cc
  evaluator.cc
  error_logger.cc
)

set(MyPublicHeaders
  honeybee.hh
  calibration.hh
  calibration_coordinator.hh
  calibration_history.hh
  calibration_factory.hh
  calibration_accessor.hh
  db_calibration.hh
  data_source.hh
  pgsql.hh
  psql_calibration_accessor.hh
  sensor_table.hh
  sensor_config.hh
  sensor_config_by_ktf.hh
  system_config.hh
  kebap_calibration.hh
  series.hh
  utils.hh
  evaluator.hh
  error_logger.hh
)

target_compile_features(HoneybeeLib PRIVATE cxx_std_14)

find_package(TabreeLib REQUIRED)
find_package(KebapLib REQUIRED)
find_package(PostgreSQL REQUIRED)

target_include_directories(HoneybeeLib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
  $<INSTALL_INTERFACE:include>
  ${PostgreSQL_INCLUDE_DIRS}
  ${KebapLib_INCLUDE_DIRS}
  ${TabreeLib_INCLUDE_DIRS}
)
  
target_link_libraries(HoneybeeLib PUBLIC TabreeLib KebapLib ${PostgreSQL_LIBRARIES})

set_target_properties(HoneybeeLib PROPERTIES PUBLIC_HEADER "${MyPublicHeaders}")

install(TARGETS HoneybeeLib
  EXPORT honeybeelib-config
  LIBRARY DESTINATION lib
  ARCHIVE DESTINATION lib
  PUBLIC_HEADER DESTINATION include/honeybee
)
install(EXPORT honeybeelib-config DESTINATION lib/cmake)
