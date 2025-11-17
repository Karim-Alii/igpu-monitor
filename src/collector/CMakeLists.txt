# src/collector/CMakeLists.txt
add_executable(igpu-collector
        igpu-collector.c
)

# Link real-time library for clock_gettime
find_library(RT_LIB rt)
if(RT_LIB)
    target_link_libraries(igpu-collector ${RT_LIB})
endif()