cmake_minimum_required(VERSION 3.16)
project(acados_qnx_rt_mpc C)

# ACADOS_INSTALL_DIR: where acados was installed (include/, lib/).
set(ACADOS_INSTALL_DIR "" CACHE PATH "acados installation prefix")
if(NOT ACADOS_INSTALL_DIR)
  message(FATAL_ERROR "set -DACADOS_INSTALL_DIR=<prefix of the acados install>")
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(GEN ${CMAKE_CURRENT_SOURCE_DIR}/generated)

# acados-generated solver: OCP solver + model/cost functions (plain C)
file(GLOB GEN_MODEL ${GEN}/cartpole_model/*.c)
file(GLOB GEN_COST ${GEN}/cartpole_cost/*.c)
add_library(cartpole_solver STATIC
  ${GEN}/acados_solver_cartpole.c ${GEN_MODEL} ${GEN_COST})
target_include_directories(cartpole_solver PUBLIC
  ${GEN}
  ${ACADOS_INSTALL_DIR}/include
  ${ACADOS_INSTALL_DIR}/include/acados
  ${ACADOS_INSTALL_DIR}/include/blasfeo/include
  ${ACADOS_INSTALL_DIR}/include/hpipm/include)
# static acados libraries: the binaries then run on the target without extra .so files
find_library(ACADOS_LIB NAMES libacados.a acados PATHS ${ACADOS_INSTALL_DIR}/lib NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(HPIPM_LIB NAMES libhpipm.a hpipm PATHS ${ACADOS_INSTALL_DIR}/lib NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(BLASFEO_LIB NAMES libblasfeo.a blasfeo PATHS ${ACADOS_INSTALL_DIR}/lib NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(QPOASES_LIB NAMES libqpOASES_e.a qpOASES_e PATHS ${ACADOS_INSTALL_DIR}/lib NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
# libacados.a also references the optional QP solvers acados was built with
# (build.sh enables OSQP and DAQP); link their static archives when present.
find_library(OSQP_LIB NAMES libosqpstatic.a PATHS ${ACADOS_INSTALL_DIR}/lib NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(DAQP_LIB NAMES libdaqpstat.a PATHS ${ACADOS_INSTALL_DIR}/lib NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
set(ACADOS_LIBS ${ACADOS_LIB} ${HPIPM_LIB})
foreach(_l QPOASES_LIB OSQP_LIB DAQP_LIB)
  if(${_l})
    list(APPEND ACADOS_LIBS ${${_l}})
  endif()
endforeach()
list(APPEND ACADOS_LIBS ${BLASFEO_LIB})
target_link_libraries(cartpole_solver PUBLIC ${ACADOS_LIBS} m)

add_library(demo_common STATIC src/plant.c src/rtstats.c src/ascii_view.c src/mpc.c)
target_link_libraries(demo_common PUBLIC cartpole_solver)

if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
  add_executable(mpc_controller src/mpc_controller.c)
  target_link_libraries(mpc_controller demo_common)
  add_executable(cartpole_plant src/cartpole_plant.c)
  target_link_libraries(cartpole_plant demo_common)
  install(TARGETS mpc_controller cartpole_plant DESTINATION bin)
else()
  # development build: same controller, plant in-process, POSIX timing
  find_package(Threads REQUIRED)
  add_executable(rt_mpc_sim src/mpc_controller.c)
  target_link_libraries(rt_mpc_sim demo_common Threads::Threads)
  install(TARGETS rt_mpc_sim DESTINATION bin)
endif()

find_package(Threads)
add_executable(cpuload src/cpuload.c)
if(Threads_FOUND)
  target_link_libraries(cpuload Threads::Threads)
endif()
add_executable(mpc_bench src/mpc_bench.c)
target_link_libraries(mpc_bench demo_common)
install(TARGETS cpuload mpc_bench DESTINATION bin)
