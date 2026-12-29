# Applied PRIVATE to our own targets only, never to JUCE.
add_library(mm_warnings INTERFACE)

if(MSVC)
    target_compile_options(mm_warnings INTERFACE /W4 /permissive- /Zc:__cplusplus /utf-8)
    if(MM_WARNINGS_AS_ERRORS)
        target_compile_options(mm_warnings INTERFACE /WX)
    endif()
else()
    target_compile_options(mm_warnings INTERFACE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wnon-virtual-dtor -Woverloaded-virtual)
    if(MM_WARNINGS_AS_ERRORS)
        target_compile_options(mm_warnings INTERFACE -Werror)
    endif()
endif()
