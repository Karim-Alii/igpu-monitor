# ==============================================================================
# Build configuration for igpu-collector
# ==============================================================================

# 1. Define the executable
add_executable(igpu-collector
        igpu-collector.c
)

# 2. Find and link the Real-time library (required for shm_open and clock_gettime)
find_library(RT_LIB rt)
# 3. Find and link the Threading library (required for shared memory synchronization)
find_package(Threads REQUIRED)

if(RT_LIB)
    target_link_libraries(igpu-collector
            ${RT_LIB}
            Threads::Threads
    )
endif()

# 4. Optional: Add a production flag to disable debug prints
# target_compile_definitions(igpu-collector PRIVATE NDEBUG)