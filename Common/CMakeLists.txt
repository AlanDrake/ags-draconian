include(TestBigEndian)
include(CheckFseeko)

add_library(common STATIC EXCLUDE_FROM_ALL)

set_target_properties(common PROPERTIES
    CXX_STANDARD 17
    CXX_EXTENSIONS NO
    C_STANDARD 11
    C_EXTENSIONS YES
)
set_property(TARGET common PROPERTY POSITION_INDEPENDENT_CODE ON)

target_include_directories(common PUBLIC .)

target_sources(common 
    PRIVATE
    ac/def_version.h
    data/asset.h
    data/assetmanager.cpp
    data/assetmanager.h
    data/data_ext.cpp
    data/data_ext.h
    data/data_helpers.cpp
    data/data_helpers.h
    data/multifilelib.h
    data/multifilelib.cpp
    data/tra_file.cpp
    data/tra_file.h
    debug/assert.h
    debug/debugmanager.cpp
    debug/debugmanager.h
    debug/messagebuffer.h
    debug/out.h
    debug/outputhandler.h
    font/agsfontrenderer.h
    font/fonts.cpp
    font/fonts.h
    font/ttffontrenderer.cpp
    font/ttffontrenderer.h
    font/wfnfont.cpp
    font/wfnfont.h
    font/wfnfontrenderer.cpp
    font/wfnfontrenderer.h
    game/audio_clip_type_def.cpp
    game/audio_clip_type_def.h
    game/character_def.cpp
    game/character_def.h
    game/common_defines.h
    game/customproperties.cpp
    game/customproperties.h
    game/dialog_def.cpp
    game/dialog_def.h
    game/game_def.cpp
    game/game_def.h
    game/game_struct_defines.h
    game/game_version.h
    game/inventory_item_def.cpp
    game/inventory_item_def.h
    game/main_game_file.cpp
    game/main_game_file.h
    game/mouse_cursor_def.cpp
    game/mouse_cursor_def.h
    game/plugininfo.h
    game/room_file.cpp
    game/room_file.h
    game/room_file_blocks.cpp
    game/room_file_blocks.h
    game/room_version.h
    game/room_def.cpp
    game/room_def.h
    game/room_limits.h
    game/roomstruct.cpp
    game/roomstruct.h
    game/audio_clip_def.cpp
    game/audio_clip_def.h
    game/script_event_fields.h
    game/scripteventtable.cpp
    game/scripteventtable.h
    game/view_def.cpp
    game/view_def.h
    game/words_dictionary.cpp
    game/words_dictionary.h
    gfx/allegrobitmap.cpp
    gfx/allegrobitmap.h
    gfx/bitmap.cpp
    gfx/bitmap.h
    gfx/bitmapdata.cpp
    gfx/bitmapdata.h
    gfx/blender.cpp
    gfx/blender.h
    gfx/dynamic_sprite_set.cpp
    gfx/dynamic_sprite_set.h
    gfx/gfx_def.h
    gfx/graphicspace.h
    gfx/image_bmp.cpp
    gfx/image_file.cpp
    gfx/image_file.h
    gfx/image_pcx.cpp
    gfx/image_png.cpp
    gfx/sprite_cache.cpp
    gfx/sprite_cache.h
    gfx/sprite_data_fmt.cpp
    gfx/sprite_data_fmt.h
    gfx/sprite_file.cpp
    gfx/sprite_file.h
    gui/guibutton.cpp
    gui/guibutton.h
    gui/guicontrol.cpp
    gui/guicontrol.h
    gui/guidefines.h
    gui/guiinv.cpp
    gui/guiinv.h
    gui/guilabel.cpp
    gui/guilabel.h
    gui/guilistbox.cpp
    gui/guilistbox.h
    gui/guimain.cpp
    gui/guimain.h
    gui/guiobject.cpp
    gui/guiobject.h
    gui/guislider.cpp
    gui/guislider.h
    gui/guitextbasedcontrol.cpp
    gui/guitextbasedcontrol.h
    gui/guitextbox.cpp
    gui/guitextbox.h
    script/cc_common.cpp
    script/cc_common.h
    script/cc_internal.h
    script/cc_reflect.cpp
    script/cc_reflect.h
    script/cc_script.cpp
    script/cc_script.h
    util/aasset_stream.cpp
    util/aasset_stream.h
    util/android_file.cpp
    util/android_file.h
    util/bbop.h
    util/bufferedstream.cpp
    util/bufferedstream.h
    util/cmdlineopts.cpp
    util/cmdlineopts.h
    util/common.cpp
    util/common.h
    util/compress.cpp
    util/compress.h
    util/deflatestream.cpp
    util/deflatestream.h
    util/delegate.h
    util/directory.cpp
    util/directory.h
    util/error.h
    util/field_record.cpp
    util/field_record.h
    util/field_table.h
    util/file.cpp
    util/file.h
    util/filestream.cpp
    util/filestream.h
    util/geometry.cpp
    util/geometry.h
    util/indexedobjectpool.h
    util/ini_util.cpp
    util/ini_util.h
    util/inifile.cpp
    util/inifile.h
    util/keycode.cpp
    util/keycode.h
    util/lzw.cpp
    util/lzw.h
    util/math.h
    util/member_pointer.h
    util/matrix.h
    util/memory.h
    util/memory_compat.h
    util/memorystream.cpp
    util/memorystream.h
    util/path.cpp
    util/path.h
    util/resourcecache.h
    util/scaling.h
    util/sdl2_util.h
    util/sdl2_util.cpp
    util/smart_ptr.h
    util/stdio_compat.c
    util/stdio_compat.h
    util/stl_utils.h
    util/stream.cpp
    util/stream.h
    util/string.cpp
    util/string.h
    util/string_compat.c
    util/string_compat.h
    util/string_types.h
    util/string_utils.cpp
    util/string_utils.h
    util/textreader.h
    util/textstreamreader.cpp
    util/textstreamreader.h
    util/textstreamwriter.cpp
    util/textstreamwriter.h
    util/textwriter.h
    util/transformstream.cpp
    util/transformstream.h
    util/version.cpp
    util/version.h
    
    platform/platform.h
    platform/types.h
    platform/windows/windows.h
)

target_link_libraries(common PUBLIC
        ${SDL2_LIBRARY}
        Allegro::Allegro
        SDL_ttf::SDL_ttf
        AAStr::AAStr
        glm::glm
        stb::stb
        MiniZ::MiniZ)

if (WIN32)
    target_link_libraries(common PUBLIC shlwapi)
endif()

if(ANDROID)
    find_library(ANDROID_LIB android)
    target_link_libraries(common PUBLIC ${ANDROID_LIB})
endif()

# NOTE: You can optionally create case sensitive filesystems on Macos and Windows now.
if (LINUX OR ANDROID)
    target_compile_definitions(common PRIVATE AGS_CASE_SENSITIVE_FILESYSTEM)
endif()

if (HAVE_FSEEKO)
    target_compile_definitions(common PUBLIC HAVE_FSEEKO)
endif()

if(NOT MSVC)
    target_compile_options(common PUBLIC -Werror=undef)
endif()

ags_warning_free(common)
ags_precompile_headers(common)

if(AGS_DEBUG_MANAGED_OBJECTS)
    target_compile_definitions(common PUBLIC "DEBUG_MANAGED_OBJECTS=1")
endif()

if(AGS_DEBUG_SPRITECACHE)
    target_compile_definitions(common PUBLIC "DEBUG_SPRITECACHE=1")
endif()

get_target_property(COMMON_SOURCES common SOURCES)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX "Source Files" FILES ${COMMON_SOURCES})

add_library(AGS::Common ALIAS common)

if(AGS_TESTS)
    add_executable(common_test
        test/bitmapdata_test.cpp
        test/cmdlineopts_test.cpp
        test/common_stubs.cpp
        test/compress_test.cpp
        test/datahelpers_test.cpp
        test/deflatestream_test.cpp
        test/directory_test.cpp
        test/error_test.cpp
        test/field_table_test.cpp
        test/game_compat_test.cpp
        test/gfxdef_test.cpp
        test/gui_test.cpp
        test/imagefile_test.cpp
        test/indexedobjectpool_test.cpp
        test/inifile_test.cpp
        test/math_test.cpp
        test/memory_test.cpp
        test/paletteop_test.cpp
        test/path_test.cpp
        test/splitline_test.cpp
		test/spritecache_test.cpp
		test/spritefile_test.cpp
        test/stream_test.cpp
        test/string_test.cpp
        test/strutil_test.cpp
        test/utf8_test.cpp
        test/scriptapi_test.cpp
        test/version_test.cpp
        test/wfnfont_test.cpp
    )
    set_target_properties(common_test PROPERTIES
        CXX_STANDARD 17
        CXX_EXTENSIONS NO
        C_STANDARD 11
        C_EXTENSIONS NO
        INTERPROCEDURAL_OPTIMIZATION FALSE
        )
    target_link_libraries(common_test
        common
        gtest_main
    )
    ags_precompile_headers(common_test GTEST)
    target_compile_definitions(common_test PRIVATE
        COMPAT_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/data/compat")
    if(AGS_USE_LOCAL_GTEST)
        target_link_libraries(common_test gtest)
    endif()

    include(GoogleTest)
    ags_register_tests(common_test)
endif()
