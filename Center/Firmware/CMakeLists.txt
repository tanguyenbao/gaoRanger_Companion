cmake_minimum_required(VERSION 3.22)

# Layers live in components/: board (constants), 0_hal, 1_driver, 2_protocol, 3_service, 4_app. main/ only wires them together.
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(gaoranger_center)
