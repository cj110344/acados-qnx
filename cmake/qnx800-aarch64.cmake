# CMake toolchain for QNX SDP 8.0, target aarch64.
# Source the SDP environment first:  source ~/qnx800/qnxsdp-env.sh
# (sets QNX_HOST and QNX_TARGET).
set(CMAKE_SYSTEM_NAME QNX)
set(CMAKE_SYSTEM_VERSION 8.0.0)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

if(NOT DEFINED ENV{QNX_HOST} OR NOT DEFINED ENV{QNX_TARGET})
  message(FATAL_ERROR "QNX_HOST/QNX_TARGET not set: source qnxsdp-env.sh first")
endif()
set(QNX_HOST $ENV{QNX_HOST})
set(QNX_TARGET $ENV{QNX_TARGET})

set(_nto ntoaarch64)
set(CMAKE_C_COMPILER   ${QNX_HOST}/usr/bin/${_nto}-gcc)
set(CMAKE_CXX_COMPILER ${QNX_HOST}/usr/bin/${_nto}-g++)
set(CMAKE_ASM_COMPILER ${QNX_HOST}/usr/bin/${_nto}-gcc)
set(CMAKE_AR           ${QNX_HOST}/usr/bin/${_nto}-ar CACHE FILEPATH "")
set(CMAKE_RANLIB       ${QNX_HOST}/usr/bin/${_nto}-ranlib CACHE FILEPATH "")
set(CMAKE_STRIP        ${QNX_HOST}/usr/bin/${_nto}-strip CACHE FILEPATH "")

set(CMAKE_FIND_ROOT_PATH ${QNX_TARGET} ${QNX_TARGET}/aarch64le)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
