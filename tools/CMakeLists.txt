add_executable(mm_render render.cpp)
target_link_libraries(mm_render PRIVATE mm::core mm_warnings)

add_executable(mm_presets presets.cpp)
target_link_libraries(mm_presets PRIVATE mm::core mm_warnings)
