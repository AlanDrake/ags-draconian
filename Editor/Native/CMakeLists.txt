# ags_editor_native: the C library of the editors (docs/refactor/PLAN.md 6.7c), over Common and the Tools/data
# sources that it needs. The editors' drawing (editor_drawing.cpp) and Common's GUI hooks (acgui_agsnative.cpp)
# are the C++/CLI bridge's (AGS.Native) too.
add_library(ags_editor_native SHARED
    ags_editor_native.h
    agsn_internal.h
    acgui_agsnative.cpp
    agsn_core.cpp
    agsn_game.cpp
    agsn_gui.cpp
    agsn_image.cpp
    agsn_sprite_convert.cpp
    agsn_spritefile.cpp
    editor_drawing.cpp
    editor_drawing.h
    ${PROJECT_SOURCE_DIR}/Tools/data/cc_script_stubs.cpp
    ${PROJECT_SOURCE_DIR}/Tools/data/sprite_utils.cpp
    ${PROJECT_SOURCE_DIR}/Tools/data/sprite_utils.h
)

set_target_properties(ags_editor_native PROPERTIES
    CXX_STANDARD 17
    CXX_EXTENSIONS NO
    # Only what ags_editor_native.h marks AGSN_API is exported
    C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)
target_compile_definitions(ags_editor_native PRIVATE AGSN_BUILDING_LIBRARY)
target_include_directories(ags_editor_native
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE ${PROJECT_SOURCE_DIR}/Tools
)
target_link_libraries(ags_editor_native PRIVATE common)

# The visibility above reaches neither the code of the static libraries (Common, Allegro, SDL2, ...) nor the
# standard library's templates and type information, which GCC gives default visibility: the link exports the
# agsn_ functions alone. A shared library that Common links (an installed SDL2) and that the library's code does
# not call is not needed either.
if(APPLE)
    target_link_options(ags_editor_native PRIVATE
        "LINKER:-exported_symbols_list,${CMAKE_CURRENT_SOURCE_DIR}/ags_editor_native.exports")
elseif(NOT WIN32)
    target_link_options(ags_editor_native PRIVATE
        "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/ags_editor_native.map" "LINKER:--as-needed")
    set_property(TARGET ags_editor_native APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ags_editor_native.map")
endif()

ags_warning_free(ags_editor_native)
ags_precompile_headers(ags_editor_native)

if(AGS_TESTS)
    add_executable(ags_editor_native_test
        test/agsn_c_header.c
        test/agsn_core_test.cpp
        test/agsn_font_test.cpp
        test/agsn_gui_test.cpp
        test/agsn_image_test.cpp
        test/agsn_sprite_convert_test.cpp
        test/agsn_spritefile_test.cpp
        test/agsn_test_util.h
    )
    set_target_properties(ags_editor_native_test PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        C_STANDARD 11
        C_EXTENSIONS NO
        INTERPROCEDURAL_OPTIMIZATION FALSE
    )
    # The tests use the library's interface only, as the editors do
    target_link_libraries(ags_editor_native_test PRIVATE ags_editor_native gtest_main Threads::Threads)
    if(AGS_USE_LOCAL_GTEST)
        target_link_libraries(ags_editor_native_test PRIVATE gtest)
    endif()
    # The editor's default font, a WFN font
    target_compile_definitions(ags_editor_native_test PRIVATE
        AGSN_TEST_WFN="${PROJECT_SOURCE_DIR}/Editor/AGS.Editor.Core/Resources/AGSFNT0.WFN")
    ags_warning_free(ags_editor_native_test)
    ags_register_tests(ags_editor_native_test)

    # Only the agsn_ functions are exported, and on Linux the library needs no shared library but the system's
    add_test(NAME EditorNative.ExportsOnlyItsFunctions
        COMMAND ${CMAKE_COMMAND} -DLIBRARY=$<TARGET_FILE:ags_editor_native> -DLINKER=${CMAKE_LINKER}
                -DNM=${CMAKE_NM} -DREADELF=${CMAKE_READELF} -DMSVC=${MSVC} -DAPPLE=${APPLE}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/test/check_exports.cmake)
endif()
