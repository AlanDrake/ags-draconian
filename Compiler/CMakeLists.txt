add_library(compiler)

set_target_properties(compiler PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        C_STANDARD 11
        C_EXTENSIONS YES
        )

target_include_directories(compiler PUBLIC .)
ags_precompile_headers(compiler)
target_include_directories(compiler PUBLIC ../Common)
set(COMPILER_COMMON_SOURCES
        ../Common/data/data_ext.cpp
        ../Common/debug/debugmanager.cpp
        ../Common/script/cc_common.cpp
        ../Common/script/cc_script.cpp
        ../Common/script/cc_reflect.cpp
        ../Common/util/bufferedstream.cpp
        ../Common/util/cmdlineopts.cpp
        ../Common/util/directory.cpp
        ../Common/util/file.cpp
        ../Common/util/path.cpp
        ../Common/util/filestream.cpp
        ../Common/util/stdio_compat.c
        ../Common/util/stream.cpp
        ../Common/util/string.cpp
        ../Common/util/string_compat.c
        ../Common/util/string_utils.cpp
        ../Common/util/textstreamreader.cpp
        ../Common/util/version.cpp)

set(PREPROCESSOR_SOURCES
        preproc/cc_macrotable.cpp
        preproc/cc_macrotable.h
        preproc/preprocessor.cpp
        preproc/preprocessor.h
)

set(COMPILER_SOURCES
        script/cc_compiledscript.cpp
        script/cc_compiledscript.h
        script/cc_internallist.cpp
        script/cc_internallist.h
        script/cc_symboltable.cpp
        script/cc_symboltable.h
        script/cs_compile_time.cpp
        script/cs_compile_time.h
        script/cs_compiler.cpp
        script/cs_compiler.h
        script/cs_message_handler.cpp
        script/cs_message_handler.h
        script/cs_parser.cpp
        script/cs_parser.h
        script/cs_parser_common.h
        script/cs_scanner.cpp
        script/cs_scanner.h
        ${PREPROCESSOR_SOURCES})

set(COMPILER_TEST_SOURCES
        test/cc_bytecode_test_0.cpp
        test/cc_bytecode_test_1.cpp
        test/cc_bytecode_test_lib.cpp
        test/cc_bytecode_test_lib.h
        test/cc_internallist_test.cpp
        test/cc_parser_test_0.cpp
        test/cc_parser_test_1.cpp
        test/cc_parser_test_2.cpp
        test/cc_parser_test_lib.cpp
        test/cc_parser_test_lib.h
        test/cc_scanner_test.cpp
        test/cc_symboltable_test.cpp
        test/preprocessor_test.cpp
        test/script_api_header_test.cpp)

#-----------------------------------------------------------------------------#
# Minimal Allegro config
#-----------------------------------------------------------------------------#

include(TestBigEndian)

test_big_endian(ALLEGRO_BIG_ENDIAN)
if(NOT ALLEGRO_BIG_ENDIAN)
   set(ALLEGRO_LITTLE_ENDIAN 1)
endif(NOT ALLEGRO_BIG_ENDIAN)

if(CMAKE_COMPILER_IS_GNUCC)
    set(ALLEGRO_GCC 1)
endif(CMAKE_COMPILER_IS_GNUCC)

if(MSVC)
    set(ALLEGRO_MSVC 1)
endif()

#-----------------------------------------------------------------------------#

target_include_directories(compiler PUBLIC ../libsrc/allegro/include)
set(COMPILER_MINIMAL_ALLEGRO_SOURCES
        ../libsrc/allegro/src/allegro.c
        ../libsrc/allegro/src/file.c
        ../libsrc/allegro/src/unicode.c)
if(WIN32)
    list(APPEND COMPILER_MINIMAL_ALLEGRO_SOURCES ../libsrc/allegro/src/win/wfile.c)
else()
    list(APPEND COMPILER_MINIMAL_ALLEGRO_SOURCES ../libsrc/allegro/src/unix/ufile.c)
endif()
target_compile_definitions(compiler PRIVATE ALLEGRO_STATICLINK)

#-----------------------------------------------------------------------------#

target_sources(compiler PRIVATE
        ${COMPILER_SOURCES}
        ${COMPILER_COMMON_SOURCES}
        ${COMPILER_MINIMAL_ALLEGRO_SOURCES})

if (WIN32)
    target_link_libraries(compiler PUBLIC shlwapi)
endif()

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX "Source Files" FILES ${COMPILER_SOURCES})

add_library(AGS::Compiler ALIAS compiler)

add_executable(agscc main.cpp compiler.cpp compiler.h)
set_target_properties(agscc PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        C_STANDARD 11
        C_EXTENSIONS NO
        )

target_link_libraries(agscc PUBLIC AGS::Compiler)

if (AGS_DESKTOP)
    install(TARGETS agscc RUNTIME DESTINATION bin)
endif ()

if(AGS_TESTS)
    add_executable(
            compiler_test
            ${COMPILER_TEST_SOURCES}
    )
    set_target_properties(compiler_test PROPERTIES
            CXX_STANDARD 17
            CXX_EXTENSIONS NO
            C_STANDARD 11
            C_EXTENSIONS NO
            INTERPROCEDURAL_OPTIMIZATION FALSE
            )
    # The script API header against the names the engine registers (test/script_api_header_test.cpp)
    get_filename_component(SCRIPT_API_HEADER_PATH
            "${CMAKE_CURRENT_SOURCE_DIR}/../Editor/AGS.Editor/Resources/agsdefns.sh" ABSOLUTE)
    get_filename_component(ENGINE_TEST_DATA_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../Engine/test/data" ABSOLUTE)
    target_compile_definitions(compiler_test PRIVATE
            SCRIPT_API_HEADER="${SCRIPT_API_HEADER_PATH}"
            SCRIPT_EXPORTS_SNAPSHOT="${ENGINE_TEST_DATA_PATH}/script_exports.txt"
            SCRIPT_API_DRIFT_LIST="${ENGINE_TEST_DATA_PATH}/script_api_drift.txt")
    ags_precompile_headers(compiler_test GTEST)
    target_link_libraries(
            compiler_test
            compiler
            gtest_main
    )
    if(AGS_USE_LOCAL_GTEST)
        target_link_libraries(compiler_test gtest)
    endif()

    include(GoogleTest)
    ags_register_tests(compiler_test)
endif()
