cmake_minimum_required(VERSION 3.20)
project(routelab LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ROUTELAB_BUILD_TESTS "Build integration tests helpers" ON)

add_executable(routelabd
  src/main.cpp
  src/app/app.cpp
  src/app/app.h
  src/cli/control_server.cpp
  src/cli/control_server.h
  src/config/config.cpp
  src/config/config.h
  src/metrics/hdr_histogram.cpp
  src/metrics/hdr_histogram.h
  src/net/checksum.cpp
  src/net/checksum.h
  src/net/ethernet.h
  src/net/flow.cpp
  src/net/flow.h
  src/net/ip4.h
  src/net/packet.cpp
  src/net/packet.h
  src/net/udp.h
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
  target_link_libraries(routelabd PRIVATE pthread)
endif()

if(ROUTELAB_BUILD_TESTS)
  add_custom_target(integration_tests
    COMMAND ${CMAKE_COMMAND} -E echo "Run: sudo ./tests/netns/run.sh (Linux only)"
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  )
endif()
