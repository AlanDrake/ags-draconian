add_library(libtools)

set_target_properties(libtools PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        C_STANDARD 11
        C_EXTENSIONS YES
        )

target_include_directories(libtools PUBLIC .)
ags_precompile_headers(libtools)

# we could link to AGS::Common, but this provides much faster LTO times with Release builds
target_include_directories(libtools PUBLIC ../Common)
set(TOOLS_COMMON_SOURCES
        ../Common/data/asset.h
        ../Common/data/data_helpers.cpp
        ../Common/data/data_helpers.h
        ../Common/data/data_ext.cpp
        ../Common/data/data_ext.h
        ../Common/data/multifilelib.cpp
        ../Common/data/multifilelib.h
        ../Common/data/tra_file.cpp
        ../Common/data/tra_file.h
        ../Common/debug/debugmanager.cpp
        ../Common/debug/debugmanager.h
        ../Common/game/character_def.cpp
        ../Common/game/customproperties.cpp
        ../Common/game/customproperties.h
        ../Common/game/inventory_item_def.cpp
        ../Common/game/mouse_cursor_def.cpp
        ../Common/game/room_file.cpp
        ../Common/game/room_file.h
        ../Common/game/room_file_blocks.h
        ../Common/game/room_file_blocks.cpp
        ../Common/game/room_def.cpp
        ../Common/game/room_def.h
        ../Common/game/room_limits.h
        ../Common/game/script_event_fields.h
        ../Common/game/scripteventtable.cpp
        ../Common/game/scripteventtable.h
        ../Common/game/words_dictionary.cpp
        ../Common/game/words_dictionary.h
        ../Common/gfx/bitmapdata.cpp
        ../Common/gfx/bitmapdata.h
        ../Common/gfx/image_bmp.cpp
        ../Common/gfx/image_file.cpp
        ../Common/gfx/image_file.h
        ../Common/gfx/image_pcx.cpp
        ../Common/gfx/image_png.cpp
        ../Common/gfx/sprite_data_fmt.cpp
        ../Common/gfx/sprite_data_fmt.h
        ../Common/gfx/sprite_file.cpp
        ../Common/gfx/sprite_file.h
        ../Common/script/cc_common.cpp
        ../Common/script/cc_common.h
        ../Common/script/cc_reflect.cpp
        ../Common/script/cc_reflect.h
        ../Common/script/cc_script.cpp
        ../Common/script/cc_script.h
        ../Common/util/bufferedstream.cpp
        ../Common/util/bufferedstream.h
        ../Common/util/cmdlineopts.cpp
        ../Common/util/cmdlineopts.h
        ../Common/util/compress.cpp
        ../Common/util/compress.h
        ../Common/util/directory.cpp
        ../Common/util/directory.h
        ../Common/util/field_record.cpp
        ../Common/util/field_record.h
        ../Common/util/file.cpp
        ../Common/util/file.h
        ../Common/util/filestream.cpp
        ../Common/util/filestream.h
        ../Common/util/ini_util.cpp
        ../Common/util/ini_util.h
        ../Common/util/inifile.cpp
        ../Common/util/inifile.h
        ../Common/util/lzw.cpp
        ../Common/util/lzw.h
        ../Common/util/memorystream.cpp
        ../Common/util/memorystream.h
        ../Common/util/path.cpp
        ../Common/util/path.h
        ../Common/util/stdio_compat.c
        ../Common/util/stdio_compat.h
        ../Common/util/stream.cpp
        ../Common/util/stream.h
        ../Common/util/string.cpp
        ../Common/util/string.h
        ../Common/util/string_compat.c
        ../Common/util/string_compat.h
        ../Common/util/string_utils.cpp
        ../Common/util/string_utils.h
        ../Common/util/textstreamreader.cpp
        ../Common/util/textstreamreader.h
        ../Common/util/textstreamwriter.cpp
        ../Common/util/textstreamwriter.h
        ../Common/util/textwriter.h)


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

target_include_directories(libtools PUBLIC ../libsrc/allegro/include)
set(TOOLS_MINIMAL_ALLEGRO_SOURCES
        ../libsrc/allegro/src/allegro.c
        ../libsrc/allegro/src/color.c
        ../libsrc/allegro/src/file.c
        ../libsrc/allegro/src/unicode.c
        data/minallegro_inline.c)
if(WIN32)
    list(APPEND TOOLS_MINIMAL_ALLEGRO_SOURCES ../libsrc/allegro/src/win/wfile.c)
else()
    list(APPEND TOOLS_MINIMAL_ALLEGRO_SOURCES ../libsrc/allegro/src/unix/ufile.c)
endif()
target_compile_definitions(libtools PRIVATE ALLEGRO_STATICLINK)

target_sources(libtools
        PRIVATE
        data/agfreader.cpp
        data/agfreader.h
        data/data_file_writer.cpp
        data/data_file_writer.h
        data/dialogscriptconv.cpp
        data/dialogscriptconv.h
        data/cc_script_stubs.cpp
        data/game_utils.h
        data/game_utils.cpp
        data/include_utils.cpp
        data/include_utils.h
        data/mfl_utils.cpp
        data/mfl_utils.h
        data/room_build.cpp
        data/room_build.h
        data/room_utils.cpp
        data/room_utils.h
        data/room_xml.cpp
        data/room_xml.h
        data/script_utils.cpp
        data/script_utils.h
        data/scriptgen.cpp
        data/scriptgen.h
        data/sprite_utils.cpp
        data/sprite_utils.h
        data/tra_utils.cpp
        data/tra_utils.h
        data/xml_fields.cpp
        data/xml_fields.h
        ${TOOLS_COMMON_SOURCES}
        ${TOOLS_MINIMAL_ALLEGRO_SOURCES}
        )
        
target_link_libraries(libtools PUBLIC glm::glm)
target_link_libraries(libtools PUBLIC MiniZ::MiniZ)
target_link_libraries(libtools PUBLIC stb::stb)
target_link_libraries(libtools PUBLIC TinyXML2::TinyXML2)
if (WIN32)
    target_link_libraries(libtools PUBLIC shlwapi)
endif()

#----- agf2dlgasc ---------------------------------------------
add_executable(agf2dlgasc agf2dlgasc/main.cpp)
set_target_properties(agf2dlgasc PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        )
target_link_libraries(agf2dlgasc PUBLIC libtools)

#----- agf2dta ---------------------------------------------
add_executable(agf2dta agf2dta/main.cpp)
set_target_properties(agf2dta PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
)
target_link_libraries(agf2dta PUBLIC libtools)

#----- agfexport -----------------------------------------------
add_executable(agfexport agfexport/main.cpp)
set_target_properties(agfexport PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        )
target_link_libraries(agfexport PUBLIC libtools)

#----- agsbuild -------------------------------------------------
add_executable(agsbuild agsbuild/main.cpp
        agsbuild/pipedprocess.h
        agsbuild/pipedprocess.cpp
        agsbuild/commandline.h
        agsbuild/commandline.cpp
        agsbuild/taskmanager.h
        agsbuild/taskmanager.cpp
        agsbuild/diagnostics.h
        agsbuild/diagnostics.cpp
        agsbuild/package_files.h
        agsbuild/package_files.cpp
        agsbuild/build_cache.h
        agsbuild/build_cache.cpp
        )
set_target_properties(agsbuild PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        )
# std::thread: libpthread is a library of its own before glibc 2.34
target_link_libraries(agsbuild PUBLIC libtools Threads::Threads)

#----- agspak -------------------------------------------------
add_executable(agspak agspak/main.cpp
        agspak/commands.h
        agspak/commands.cpp
        )
set_target_properties(agspak PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        )
target_link_libraries(agspak PUBLIC libtools)

#----- crmbuild -----------------------------------------------
add_executable(crmbuild crmbuild/main.cpp)
set_target_properties(crmbuild PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        )
target_link_libraries(crmbuild PUBLIC libtools)

#----- crmpak -------------------------------------------------
add_executable(crmpak crmpak/main.cpp
        crmpak/commands.h
        crmpak/commands.cpp)
set_target_properties(crmpak PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        )
target_link_libraries(crmpak PUBLIC libtools)

#----- spriteimport -------------------------------------------------
add_executable(spriteimport spriteimport/main.cpp
        spriteimport/commands.h
        spriteimport/commands.cpp
        )
set_target_properties(spriteimport PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        )
target_link_libraries(spriteimport PUBLIC libtools)

#----- spritepak -------------------------------------------------
add_executable(spritepak spritepak/main.cpp
        spritepak/commands.h
        spritepak/commands.cpp
        )
set_target_properties(spritepak PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        )
target_link_libraries(spritepak PUBLIC libtools)

#----- po2tra -------------------------------------------------
add_executable(po2tra po2tra/main.cpp)
set_target_properties(po2tra PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        )
target_link_libraries(po2tra PUBLIC libtools)

list(APPEND TOOLS_TARGETS
        agf2dlgasc
        agf2dta
        agfexport
        agsbuild
        agspak
        crmbuild
        crmpak
        po2tra
        spriteimport
        spritepak
        )

# Bundle-like target to build all tools
add_custom_target(Tools)
add_dependencies(Tools ${TOOLS_TARGETS})

if (AGS_DESKTOP)
    install(TARGETS ${TOOLS_TARGETS} RUNTIME DESTINATION bin)
endif ()

if(AGS_TESTS)
   add_executable(tools_test
      ${CMAKE_SOURCE_DIR}/Common/test/common_stubs.cpp # GUI reader runtime stubs used by data_file_writer_test
      ../Common/game/game_def.cpp # needed by data_file_writer_test
      ../Common/game/main_game_file.cpp # needed by game_def.cpp
      ../Common/game/view_def.cpp # needed by data_file_writer_test
      ../Common/game/audio_clip_type_def.cpp # needed by data_file_writer_test
      ../Common/game/audio_clip_def.cpp # needed by data_file_writer_test
      ../Common/game/dialog_def.cpp # needed by data_file_writer_test
      ../Common/util/common.cpp # needed by GUI readers in data_file_writer_test
      ../Common/gfx/sprite_cache.cpp # needed by GUI readers in data_file_writer_test
      ../Common/gfx/dynamic_sprite_set.cpp # needed by sprite_cache.cpp
      ../Common/data/assetmanager.cpp # needed by Common font renderers
      ../Common/data/data_helpers.cpp
      ../Common/font/fonts.cpp # needed by GUI readers in data_file_writer_test
      ../Common/font/ttffontrenderer.cpp # needed by fonts.cpp
      ../Common/font/wfnfont.cpp # needed by fonts.cpp
      ../Common/font/wfnfontrenderer.cpp # needed by fonts.cpp
      ../Common/game/customproperties.cpp # needed by data_file_writer_test
      ../Common/gfx/allegrobitmap.cpp # needed by GUI readers in data_file_writer_test
      ../Common/gfx/bitmap.cpp # needed by allegrobitmap.cpp
      ../Common/gfx/blender.cpp # needed by ttffontrenderer.cpp
      ../Common/gui/guibutton.cpp # needed by data_file_writer_test
      ../Common/gui/guicontrol.cpp # needed by data_file_writer_test
      ../Common/gui/guiinv.cpp # needed by data_file_writer_test
      ../Common/gui/guilabel.cpp # needed by data_file_writer_test
      ../Common/gui/guilistbox.cpp # needed by data_file_writer_test
      ../Common/gui/guimain.cpp # needed by data_file_writer_test
      ../Common/gui/guiobject.cpp # needed by data_file_writer_test
      ../Common/gui/guislider.cpp # needed by data_file_writer_test
      ../Common/gui/guitextbasedcontrol.cpp # needed by data_file_writer_test
      ../Common/gui/guitextbox.cpp # needed by data_file_writer_test
      ../Common/util/geometry.cpp # needed by GUI readers in data_file_writer_test
      ../Common/util/path.cpp # needed by assetmanager.cpp
      ../Common/util/sdl2_util.cpp
      ../Common/util/version.cpp # needed by common_stubs.cpp
      ../Common/test/sdl2_stubs.c
      test/agfreader_test.cpp
      test/data_file_writer_test.cpp
      test/commandline_test.cpp
      agsbuild/diagnostics.cpp
      agsbuild/commandline.cpp
      agsbuild/package_files.cpp
      agsbuild/pipedprocess.cpp
      agsbuild/build_cache.cpp
      agsbuild/taskmanager.cpp
      test/diagnostics_test.cpp
      test/dialogscriptconv_test.cpp
      test/game_utils_test.cpp
      test/include_utils_test.cpp
      test/mfl_utils_test.cpp
      test/package_files_test.cpp
      test/pipedprocess_test.cpp
      test/room_build_test.cpp
      test/build_cache_test.cpp
      test/tra_utils_test.cpp
      test/xml_fields_test.cpp
      test/spriteimport_test.cpp
      test/taskmanager_test.cpp
      test/gtest_main.cc # need to use our own, cannot link one from gtest
   )
   set_target_properties(tools_test PROPERTIES
      CXX_STANDARD 17
      CXX_EXTENSIONS NO
      C_STANDARD 11
      C_EXTENSIONS NO
      INTERPROCEDURAL_OPTIMIZATION FALSE
   )
   ags_precompile_headers(tools_test GTEST)
   target_link_libraries(tools_test
      Allegro::Allegro
      SDL_ttf::SDL_ttf
      libtools
      AAStr::AAStr
      gtest
      Threads::Threads
   )
   if(AGS_USE_LOCAL_GTEST)
       target_link_libraries(tools_test gtest)
   endif()

   target_compile_definitions(tools_test PRIVATE
      AGF_ELEMENTS_FILE="${CMAKE_CURRENT_SOURCE_DIR}/data/agf_elements.txt"
      AGF_SAMPLE_FILE="${CMAKE_CURRENT_SOURCE_DIR}/test/data/Game.agf"
   )
   include(GoogleTest)
   ags_register_tests(tools_test)
endif()
