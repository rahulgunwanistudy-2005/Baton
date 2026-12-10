cmake_minimum_required(VERSION 3.16)
project(baton C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
add_compile_options(-Wall -Wextra -Wshadow -Wstrict-prototypes -Wpointer-arith)

option(BATON_SANITIZE "Build with address and undefined behaviour sanitizers" OFF)
option(BATON_TSAN "Build with the thread sanitizer" OFF)
if(BATON_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address,undefined)
elseif(BATON_TSAN)
  add_compile_options(-fsanitize=thread)
  add_link_options(-fsanitize=thread)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
  set(PORT qnx)
  add_compile_definitions(_QNX_SOURCE)
  set(PLATFORM_LIBS m)
  set(SOCKET_LIBS socket)
else()
  set(PORT posix)
  add_compile_definitions(_GNU_SOURCE _DARWIN_C_SOURCE)
  find_package(Threads REQUIRED)
  set(PLATFORM_LIBS m Threads::Threads)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND PLATFORM_LIBS rt)
  endif()
endif()

add_library(baton_port STATIC port/ipc_${PORT}.c port/ipc_common.c port/os_${PORT}.c
                              port/os_common.c)
target_include_directories(baton_port PUBLIC port)
target_link_libraries(baton_port PUBLIC ${PLATFORM_LIBS})

add_library(baton_common STATIC common/state.c)
target_include_directories(baton_common PUBLIC common include)

add_library(baton_cartpole STATIC plant/cartpole.c)
target_include_directories(baton_cartpole PUBLIC plant)
target_link_libraries(baton_cartpole PUBLIC ${PLATFORM_LIBS})

add_library(baton_backend STATIC backend/backend.c)
target_link_libraries(baton_backend PUBLIC baton_common baton_port baton_cartpole)

# ---- Backend versions -----------------------------------------------------------
set(BACKEND_DIR ${CMAKE_BINARY_DIR}/backends)
function(backend_version name source)
  add_executable(${name} backend/examples/${source})
  target_compile_definitions(${name} PRIVATE ${ARGN})
  target_link_libraries(${name} PRIVATE baton_backend)
  set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${BACKEND_DIR})
endfunction()

backend_version(controller-v1-pd controller_pd.c)
backend_version(controller-v2-lqr controller_lqr.c)
backend_version(controller-v3-unstable controller_lqr.c K_THETA_GAIN=14.0 K_OMEGA_GAIN=4.0)
backend_version(controller-v4-crash controller_lqr.c CRASH_AFTER=1000)
backend_version(controller-v5-stall controller_lqr.c STALL_AFTER=1000)
set(BATON_PROPOSED "" CACHE STRING "Gains for controller-proposed, set by tools/propose.py")
if(BATON_PROPOSED)
  backend_version(controller-proposed controller_lqr.c ${BATON_PROPOSED})
endif()
backend_version(actuator-v1 actuator.c)
backend_version(actuator-v1.1 actuator.c)
backend_version(actuator-v2 actuator.c OFFSET=DAC_TRUE_OFFSET)

# ---- Programs ---------------------------------------------------------------------
add_library(baton_judge STATIC front/judge.c)
target_include_directories(baton_judge PUBLIC front)
target_link_libraries(baton_judge PUBLIC baton_common baton_cartpole)

add_executable(baton-front front/main.c front/lane.c front/upgrade.c front/proc.c
                           front/mirror.c front/events.c)
target_link_libraries(baton-front PRIVATE baton_judge baton_port)

add_executable(baton-plant plant/main.c)
target_link_libraries(baton-plant PRIVATE baton_common baton_cartpole baton_port)

add_executable(baton-loop loop/main.c)
target_link_libraries(baton-loop PRIVATE baton_common baton_port)

add_executable(baton cli/baton.c cli/report.c)
target_link_libraries(baton PRIVATE baton_common baton_port)

add_executable(baton-telemetry telemetry/main.c telemetry/json.c)
target_link_libraries(baton-telemetry PRIVATE baton_common baton_port ${SOCKET_LIBS})

# ---- Tests ------------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
  backend_version(controller-v6-crash-soon controller_lqr.c CRASH_AFTER=50)
  backend_version(controller-v7-stall-soon controller_lqr.c STALL_AFTER=50)

  function(unit_test name)
    add_executable(${name} tests/${name}.c ${ARGN})
    add_test(NAME ${name} COMMAND ${name})
  endfunction()
  unit_test(test_state)
  target_link_libraries(test_state PRIVATE baton_common)
  unit_test(test_judge)
  target_link_libraries(test_judge PRIVATE baton_judge)
  unit_test(test_mirror front/mirror.c)
  target_include_directories(test_mirror PRIVATE front)
  target_link_libraries(test_mirror PRIVATE baton_common baton_port)
  unit_test(test_ticker)
  target_include_directories(test_ticker PRIVATE port)
  target_link_libraries(test_ticker PRIVATE baton_port)
  unit_test(test_json telemetry/json.c)
  target_include_directories(test_json PRIVATE telemetry)
  target_link_libraries(test_json PRIVATE ${PLATFORM_LIBS})

  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_FOUND AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME test_system
             COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tests/test_system.py
                     ${CMAKE_BINARY_DIR})
    add_test(NAME test_propose
             COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tests/test_propose.py)
  endif()
endif()
