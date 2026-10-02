cmake_minimum_required(VERSION 3.20)
project(routelab LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ROUTELAB_BUILD_TESTS "Build and register unit tests with CTest" ON)
option(ROUTELAB_WERROR "Treat project warnings as errors" OFF)

add_executable(routelabd
  src/main.cpp
  src/app/app.cpp
  src/app/app.h
  src/cli/control_server.cpp
  src/cli/control_server.h
  src/config/config.cpp
  src/config/config.h
  src/metrics/log2_histogram.cpp
  src/metrics/log2_histogram.h
  src/net/checksum.cpp
  src/net/checksum.h
  src/net/flow.cpp
  src/net/flow.h
  src/net/ip4.h
  src/net/ip4.cpp
  src/net/packet.h
  src/net/tun.cpp
  src/net/tun.h
  src/pipeline/bounded_queue.h
  src/pipeline/pipeline.cpp
  src/pipeline/pipeline.h
  src/policy/policy.cpp
  src/policy/policy.h
  src/util/fd.cpp
  src/util/fd.h
  src/util/json_min.cpp
  src/util/json_min.h
  src/util/log.cpp
  src/util/log.h
  src/util/time.cpp
  src/util/time.h
)

target_include_directories(routelabd PRIVATE src)

if(UNIX AND NOT APPLE)
  target_compile_definitions(routelabd PRIVATE ROUTELAB_LINUX=1)
  target_compile_options(routelabd PRIVATE -Wall -Wextra -Wpedantic)
  if(ROUTELAB_WERROR)
    target_compile_options(routelabd PRIVATE -Werror)
  endif()
  target_link_libraries(routelabd PRIVATE pthread)
endif()

if(ROUTELAB_BUILD_TESTS)
  enable_testing()
  add_executable(routelab_unit
    tests/unit.cpp
    src/net/checksum.cpp src/net/flow.cpp src/net/ip4.cpp
    src/policy/policy.cpp src/config/config.cpp src/util/json_min.cpp src/util/log.cpp src/util/time.cpp)
  target_include_directories(routelab_unit PRIVATE src)
  target_compile_definitions(routelab_unit PRIVATE ROUTELAB_LINUX=1)
  target_compile_options(routelab_unit PRIVATE -Wall -Wextra -Wpedantic)
  if(ROUTELAB_WERROR)
    target_compile_options(routelab_unit PRIVATE -Werror)
  endif()
  target_link_libraries(routelab_unit PRIVATE pthread)
  add_test(NAME unit COMMAND routelab_unit)
  add_custom_target(integration_tests
    COMMAND ${CMAKE_COMMAND} -E echo "Run: sudo ./tests/netns/run.sh (Linux only)"
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  )
endif()
