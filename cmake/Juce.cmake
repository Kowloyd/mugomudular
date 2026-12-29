# JUCE 9.0.7, pinned to a commit so that a moved tag cannot change the build.
set(MM_JUCE_COMMIT ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a)

if(MM_JUCE_PATH)
    add_subdirectory("${MM_JUCE_PATH}" "${CMAKE_BINARY_DIR}/juce" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    set(FETCHCONTENT_QUIET OFF)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${MM_JUCE_COMMIT})
    FetchContent_MakeAvailable(JUCE)
endif()
