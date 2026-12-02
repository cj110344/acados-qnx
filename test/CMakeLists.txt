cmake_minimum_required(VERSION 3.16)
project(acados_qnx_tests C)

set(ACADOS_INSTALL_DIR "" CACHE PATH "acados installation prefix")
if(NOT ACADOS_INSTALL_DIR)
  message(FATAL_ERROR "set -DACADOS_INSTALL_DIR=<prefix of the acados install>")
endif()
set(CMAKE_C_STANDARD 99)

find_library(BLASFEO_LIB NAMES libblasfeo.a blasfeo PATHS ${ACADOS_INSTALL_DIR}/lib NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
add_executable(blasfeo_check blasfeo_check.c)
target_include_directories(blasfeo_check PRIVATE ${ACADOS_INSTALL_DIR}/include/blasfeo/include)
target_link_libraries(blasfeo_check ${BLASFEO_LIB} m)
install(TARGETS blasfeo_check DESTINATION bin)
