cmake_minimum_required(VERSION 3.16)
project(OpenSpyServer VERSION 0.1.0 LANGUAGES CXX)

# Use modern C++17 standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native -DNDEBUG")

# Default to Release build with generic optimizations (x86_64 and aarch64 compatible)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")

# Find required system packages
find_package(Threads REQUIRED)
find_package(SoapySDR REQUIRED)
find_package(PkgConfig REQUIRED)

# Find FFTW3 float library via pkg-config
pkg_check_modules(FFTW3 REQUIRED fftw3f)

# Find Liquid-DSP headers and library directly (more reliable across distros than pkg-config)
find_path(LIQUID_INCLUDE_DIR liquid/liquid.h REQUIRED)
find_library(LIQUID_LIBRARY liquid REQUIRED)

# Find standalone Asio headers
find_path(ASIO_INCLUDE_DIR asio.hpp REQUIRED)

# Define the executable target
add_executable(openspyserver
    src/main.cpp
    src/config.cpp
    src/device_prober.cpp
    src/iq_converter.cpp
    src/sdr_device.cpp
    src/server_manager.cpp
    src/spyserver_session.cpp
    src/fft_processor.cpp
    src/channel_decimator.cpp
)

# Include directories
target_include_directories(openspyserver PRIVATE
    ${SoapySDR_INCLUDE_DIRS}
    ${FFTW3_INCLUDE_DIRS}
    ${LIQUID_INCLUDE_DIR}
    ${ASIO_INCLUDE_DIR}
)

# Use Asio without Boost dependency
target_compile_definitions(openspyserver PRIVATE ASIO_STANDALONE)

# Link libraries
target_link_libraries(openspyserver PRIVATE
    Threads::Threads
    ${SoapySDR_LIBRARIES}
    ${FFTW3_LIBRARIES}
    ${LIQUID_LIBRARY}
)

# Install target (installs binary to /usr/local/bin by default)
include(GNUInstallDirs)
install(TARGETS openspyserver
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES openspyserver.conf
    DESTINATION /etc/openspyserver
)

# Install systemd unit files on Linux
if(UNIX AND NOT APPLE)
    install(FILES
        systemd/openspyserver.service
        systemd/openspyserver@.service
        DESTINATION /etc/systemd/system
    )
endif()

# Uninstall target
if(NOT TARGET uninstall)
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cmake_uninstall.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
        IMMEDIATE @ONLY
    )

    add_custom_target(uninstall
        COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake
    )
endif()
