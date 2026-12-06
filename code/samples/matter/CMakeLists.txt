#
# b-parasite Matter over Thread sample.
# Based on the Nordic Matter temperature_sensor sample (LicenseRef-Nordic-5-Clause).
#

cmake_minimum_required(VERSION 3.20.0)

# Make prstlib (sensors, ADC, LED, SHTC3 and board definitions) available as a Zephyr module.
list(APPEND ZEPHYR_EXTRA_MODULES ${CMAKE_CURRENT_LIST_DIR}/../../prstlib)

find_package(Zephyr HINTS $ENV{ZEPHYR_BASE})

project(b-parasite-matter)

# Enable GNU STD support.
include(${ZEPHYR_CONNECTEDHOMEIP_MODULE_DIR}/config/nrfconnect/app/enable-gnu-std.cmake)

# Include all source files that are located in the Matter common directory.
include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/source_common.cmake)

# Include Data Model utils
include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/data_model.cmake)

include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/zap_helpers.cmake)
ncs_get_zap_parent_dir(ZAP_PARENT_DIR)

target_include_directories(app PRIVATE
  src
  ${ZAP_PARENT_DIR}
)

target_sources(app PRIVATE
  src/app_task.cpp
  src/main.cpp
)

target_link_libraries(app PRIVATE prstlib)

ncs_configure_data_model()
