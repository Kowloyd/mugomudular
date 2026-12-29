add_executable(mm_render render.cpp)
target_link_libraries(mm_render PRIVATE mm::core mm_warnings)
