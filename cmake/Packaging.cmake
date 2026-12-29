# "cpack -C Release" in the build folder puts the plugin, the application and the manuals into one archive.
foreach(format VST3 AU Standalone)
    if(TARGET MoogModular_${format})
        get_target_property(bundle MoogModular_${format} JUCE_PLUGIN_ARTEFACT_FILE)
        # A VST3 is a folder on every system, and on macOS so are the others.
        if(APPLE OR format STREQUAL "VST3")
            install(DIRECTORY "${bundle}" DESTINATION "${format}" USE_SOURCE_PERMISSIONS COMPONENT product)
        else()
            install(PROGRAMS "${bundle}" DESTINATION "${format}" COMPONENT product)
        endif()
    endif()
endforeach()

install(FILES docs/MANUAL.md docs/UPUTSTVO.md CHANGELOG.md DESTINATION . COMPONENT product)

string(REPLACE " " "-" CPACK_PACKAGE_NAME "${MM_PRODUCT_NAME}")
set(CPACK_PACKAGE_VENDOR "${MM_COMPANY_NAME}")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_GENERATOR ZIP)
# Only the product: JUCE has install rules of its own.
set(CPACK_COMPONENTS_ALL product)
set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
set(CPACK_COMPONENTS_GROUPING ALL_COMPONENTS_IN_ONE)
include(CPack)
