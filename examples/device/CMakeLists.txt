cmake_minimum_required(VERSION 3.21)
project(edgez_device_port_tests NONE)
enable_testing()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME edgez_device_ports
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_port.py")
