cmake_minimum_required(VERSION 3.16)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/eth_w5500_common")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(eth_ap_gateway)

# Keep the hotspot's dynamic translation table within the probe's internal heap.
idf_component_get_property(lwip_lib lwip COMPONENT_LIB)
target_compile_definitions(${lwip_lib} PRIVATE IP_NAPT_MAX=128)
