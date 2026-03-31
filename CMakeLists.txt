cmake_minimum_required(VERSION 3.10)
project(igpu-monitor C)

set(CMAKE_C_STANDARD 99)

# Include the directory for telemetry.h
include_directories(include src/collector)

# Define the daemon executable using all three source files
add_executable(igpu-collector
        src/collector/main.c
        src/collector/pmu.c
        src/collector/power.c
)

# Link necessary Linux libraries
target_link_libraries(igpu-collector rt pthread m)

# Installation rule
install(TARGETS igpu-collector DESTINATION /usr/local/bin)