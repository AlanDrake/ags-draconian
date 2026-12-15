cmake_minimum_required(VERSION 3.16)

# keep fetch content working on CMake 3.X versions, but won't work in CMake 4.X
if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)
endif()

set(CMAKE_USER_MAKE_RULES_OVERRIDE ${CMAKE_CURRENT_SOURCE_DIR}/CMake/c_flag_overrides.cmake)
set(CMAKE_USER_MAKE_RULES_OVERRIDE_CXX ${CMAKE_CURRENT_SOURCE_DIR}/CMake/cxx_flag_overrides.cmake)
# Static MSVC runtime for targets under policy CMP0091 (CMake 3.15+); targets of dependencies
# with older policies get the same /MT, /MTd from the flag overrides above
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.9" CACHE STRING "Minimum OS X deployment version")

project(AGS
    VERSION 4.00.00.34
    LANGUAGES CXX C)

set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/CMake")

option(AGS_USE_LOCAL_ALL_LIBRARIES "Use a locally installed libraries" OFF)
option(AGS_USE_LOCAL_SDL2 "Use a locally installed SDL2" ${AGS_USE_LOCAL_ALL_LIBRARIES})
option(AGS_USE_LOCAL_SDL2_SOUND "Use a locally installed SDL2 Sound" ${AGS_USE_LOCAL_ALL_LIBRARIES})
option(AGS_USE_LOCAL_GLM "Use a locally installed GLM" ${AGS_USE_LOCAL_ALL_LIBRARIES})
option(AGS_USE_LOCAL_MINIZ "Use a locally installed Miniz" ${AGS_USE_LOCAL_ALL_LIBRARIES})
option(AGS_USE_LOCAL_STB "Use a locally installed STB" ${AGS_USE_LOCAL_ALL_LIBRARIES})
option(AGS_USE_LOCAL_TINYXML2 "Use a locally installed TinyXML2" ${AGS_USE_LOCAL_ALL_LIBRARIES})
option(AGS_USE_LOCAL_OGG "Use a locally installed OGG" ${AGS_USE_LOCAL_ALL_LIBRARIES})
option(AGS_USE_LOCAL_THEORA "Use a locally installed Theora" ${AGS_USE_LOCAL_ALL_LIBRARIES})
option(AGS_USE_LOCAL_VORBIS "Use a locally installed Vorbis" ${AGS_USE_LOCAL_ALL_LIBRARIES})
option(AGS_USE_LOCAL_GTEST "Use a locally installed GTest" ${AGS_USE_LOCAL_ALL_LIBRARIES})

option(AGS_TESTS "Build tests" OFF)
option(AGS_FUZZ "Build the fuzz targets (libFuzzer, Clang only; Script/linux_jobs.sh fuzz compiles the code with -fsanitize=fuzzer-no-link)" OFF)
option(AGS_HEADER_CHECK "Add the header_check target, which compiles every header on its own" OFF)
set(AGS_HEADER_CHECK_FLAGS "" CACHE STRING "Extra compiler flags for the header_check target only")
option(AGS_WARNINGS_AS_ERRORS "Warnings are errors in the targets that build without any (CI and Script/prepush.py set it)" OFF)
option(AGS_IPO "Whole-program optimisation (IPO/LTO) in the Release builds. OFF is for a tree that is only built and tested while working: every program's link generates the whole program's code again, minutes for an edit of one file. The builds given to users and the ones that verify keep it ON" ON)
option(AGS_BUILD_ENGINE "Build Engine" ON)
option(AGS_BUILD_TOOLS "Build Tools" OFF)
option(AGS_BUILD_COMPILER "Build compiler" ${AGS_BUILD_TOOLS})
option(AGS_BUILD_EDITOR_NATIVE "Build ags_editor_native, the C library of the editors (Editor/Native)" ${AGS_BUILD_TOOLS})
option(AGS_NO_VIDEO_PLAYER "Disable Video" OFF)
option(AGS_BUILTIN_PLUGINS "Built in plugins" ON)
option(AGS_DEBUG_MANAGED_OBJECTS "Managed Objects Log" OFF)
option(AGS_DEBUG_SPRITECACHE "Sprite Cache Log" OFF)
set(AGS_BUILD_STR "" CACHE STRING "Engine Build Information")


message("------- AGS dependencies options -------")
message(" AGS_USE_LOCAL_ALL_LIBRARIES: ${AGS_USE_LOCAL_ALL_LIBRARIES}")
message(" AGS_USE_LOCAL_SDL2: ${AGS_USE_LOCAL_SDL2}")
message(" AGS_USE_LOCAL_SDL2_SOUND: ${AGS_USE_LOCAL_SDL2_SOUND}")
message(" AGS_USE_LOCAL_GLM: ${AGS_USE_LOCAL_GLM}")
message(" AGS_USE_LOCAL_MINIZ: ${AGS_USE_LOCAL_MINIZ}")
message(" AGS_USE_LOCAL_TINYXML2: ${AGS_USE_LOCAL_TINYXML2}")
message(" AGS_USE_LOCAL_OGG: ${AGS_USE_LOCAL_OGG}")
message(" AGS_USE_LOCAL_THEORA: ${AGS_USE_LOCAL_THEORA}")
message(" AGS_USE_LOCAL_VORBIS: ${AGS_USE_LOCAL_VORBIS}")
message(" AGS_USE_LOCAL_GTEST: ${AGS_USE_LOCAL_GTEST}")
message("------ AGS selected CMake options ------")
message(" AGS_TESTS: ${AGS_TESTS}")
message(" AGS_BUILD_ENGINE: ${AGS_BUILD_ENGINE}")
message(" AGS_BUILD_TOOLS: ${AGS_BUILD_TOOLS}")
message(" AGS_BUILD_COMPILER: ${AGS_BUILD_COMPILER}")
message(" AGS_BUILD_EDITOR_NATIVE: ${AGS_BUILD_EDITOR_NATIVE}")
message(" AGS_NO_VIDEO_PLAYER: ${AGS_NO_VIDEO_PLAYER}")
message(" AGS_BUILTIN_PLUGINS: ${AGS_BUILTIN_PLUGINS}")
message(" AGS_DEBUG_MANAGED_OBJECTS: ${AGS_DEBUG_MANAGED_OBJECTS}")
message(" AGS_DEBUG_SPRITECACHE: ${AGS_DEBUG_SPRITECACHE}")
message("----------------------------------------")

if(AGS_USE_LOCAL_SDL2)
    message(WARNING "Your local SDL2 may require SDL2.dll or other dynamic library to be installed.")
endif()

# Tools like ninja don't have a pseudo-terminal so compilers assume no colored output
option (AGS_FORCE_COLORED_OUTPUT "Always produce ANSI-colored output (GNU/Clang only)." OFF)
if (${AGS_FORCE_COLORED_OUTPUT})
    if ("${CMAKE_CXX_COMPILER_ID}" STREQUAL "GNU")
        add_compile_options (-fdiagnostics-color=always)
    elseif ("${CMAKE_CXX_COMPILER_ID}" MATCHES "Clang")
        add_compile_options (-fcolor-diagnostics)
    endif ()
endif ()

include(FetchContent)
set(FETCHCONTENT_UPDATES_DISCONNECTED on)

# A directory with the dependency archives already downloaded (named as at the end of their URLs).
# With it, the Fetch*.cmake scripts take the archives from there instead of the network; their hashes
# are still checked. CI uses it for builds that configure many times (Android: four ABIs, two configs).
set(AGS_FETCH_MIRROR_DIR "$ENV{AGS_FETCH_MIRROR_DIR}" CACHE PATH "Directory with pre-downloaded dependency archives")

# Sets var to the archive in AGS_FETCH_MIRROR_DIR if it is there, otherwise to the url
function(ags_fetch_url var url)
    get_filename_component(archive "${url}" NAME)
    if(AGS_FETCH_MIRROR_DIR AND EXISTS "${AGS_FETCH_MIRROR_DIR}/${archive}")
        set(${var} "${AGS_FETCH_MIRROR_DIR}/${archive}" PARENT_SCOPE)
    else()
        set(${var} "${url}" PARENT_SCOPE)
    endif()
endfunction()

if (${CMAKE_SYSTEM_NAME} MATCHES "Windows")
    # WIN32 is set by CMake for any Windows platform
elseif (${CMAKE_SYSTEM_NAME} MATCHES "Linux")
    set(LINUX TRUE)
elseif (${CMAKE_SYSTEM_NAME} MATCHES "Darwin")
    set(MACOS TRUE)
elseif (${CMAKE_SYSTEM_NAME} MATCHES "Android")
    set(ANDROID TRUE)
elseif (${CMAKE_SYSTEM_NAME} MATCHES "Emscripten")
    set(EMSCRIPTEN TRUE)
elseif (${CMAKE_SYSTEM_NAME} MATCHES "FreeBSD")
    set(FREEBSD TRUE)
else()
    message(FATAL_ERROR "Unsupported system: ${CMAKE_SYSTEM_NAME}")
endif ()

if(LINUX OR MACOS OR WIN32 OR FREEBSD)
    set(AGS_DESKTOP TRUE)
endif()

message( "CMAKE_SYSTEM_NAME:" ${CMAKE_SYSTEM_NAME} )
message( "WIN32:" ${WIN32} )
message( "LINUX:" ${LINUX} )
message( "MACOS:" ${MACOS} )
message( "ANDROID:" ${ANDROID} )
message( "EMSCRIPTEN:" ${EMSCRIPTEN} )
message( "FREEBSD:" ${FREEBSD} )
message("----------------------------------------")
message( "AGS_DESKTOP:" ${AGS_DESKTOP} )
message("----------------------------------------")

if (WIN32 AND NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
	message(WARNING "Windows builds only support 32bit for now, this is experimental.")
endif()

if(LINUX)
    if ("${CMAKE_CXX_COMPILER_ID}" STREQUAL "GNU")
        if (CMAKE_COMPILER_IS_GNUCC AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER 9.0)
            # without no-pie we can't double-click run ags in Nautilus
            # this should only be needed in newer gcc versions
            # set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -fno-pie -no-pie")
        endif ()
    endif ()
endif (LINUX)

if(ANDROID)
    set(AGS_OPENGLES2 TRUE)
endif(ANDROID)

if(AGS_TESTS)
    add_compile_definitions("AGS_PLATFORM_TEST=1") #make sure it's test even on Release
endif()

# Unfortunately there's an upstream bug in Android NDK with Clang
# https://github.com/android/ndk/issues/721
# https://reviews.llvm.org/D79919
# The issue has been fixed upstream but hasn't been rolled in Android Studio yet
# Once it gets fixed, we can remove the Android special case.
if(NOT AGS_IPO)
    message(STATUS "Interprocedural optimisation (IPO/LTO) is off (AGS_IPO): not a build to give to users or to measure")
elseif(NOT ANDROID)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT ipo_supported OUTPUT ipo_not_supported_reason)
    if(EMSCRIPTEN)
        set(ipo_supported FALSE)
    endif()

    if(ipo_supported)
        if(${CMAKE_BUILD_TYPE} MATCHES Release)
            set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE          TRUE)
            set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO   TRUE)
        endif()
    else()
        message(STATUS "Interprocedural optimisation (IPO/LTO) not supported: <${ipo_not_supported_reason}>")
    endif()
else()
    # it is Android NDK, so we apply LTO on Release Builds
    if(${CMAKE_BUILD_TYPE} MATCHES Release)
        set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -flto=full")
    endif()
endif()

if(EMSCRIPTEN)
    set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/CMake/Emscripten")

    set(AGS_OPENGLES2 TRUE)
    set(USE_FLAGS " -sUSE_SDL=2 -sUSE_OGG=1 -sUSE_VORBIS=1 ")
    set(AGS_USE_LOCAL_OGG TRUE)
    set(AGS_USE_LOCAL_VORBIS TRUE)

    set(AGS_DISABLE_THREADS TRUE)
    if(AGS_DISABLE_THREADS)
        add_compile_definitions("AGS_DISABLE_THREADS=1")
        set(EMSDK_FLAGS_LINKER "\
        -s ALLOW_MEMORY_GROWTH=1 ")
    else()
        set(EMSDK_FLAGS_COMPILER "\
        -pthread \
        ")
        set(EMSDK_FLAGS_LINKER "\
        -s INITIAL_MEMORY=536870912 ")
    endif()

    set(EMSDK_FLAGS_COMPILER "${EMSDK_FLAGS_COMPILER} \
        -O3 \
        -s DISABLE_EXCEPTION_CATCHING=0 \
        ")

    set(EMSDK_FLAGS_LINKER "${EMSDK_FLAGS_LINKER} \
        -s ASYNCIFY \
        -s ALLOW_TABLE_GROWTH=1 \
        -s WASM=1 \
        -s INVOKE_RUN=0 \
		-s EXIT_RUNTIME=1  \
		-s EMULATE_FUNCTION_POINTER_CASTS=1 ")

    # set(EMSDK_DEBUG_CFLAGS "-gsource-map -fsanitize=null -fsanitize-minimal-runtime ")
    # set(EMSDK_DEBUG_LINKER_FLAGS "--emit-symbol-map --source-map-base http://127.0.0.1:8000/../ ")

    set(EMSDK_FLAGS_LINKER "${EMSDK_FLAGS_LINKER} \
        -s FULL_ES2=1 \
        -s FORCE_FILESYSTEM=1 -lidbfs.js \
        --post-js ${CMAKE_SOURCE_DIR}/Emscripten/post.js \
        -s EXPORTED_FUNCTIONS=['_main'] \
        -s EXPORTED_RUNTIME_METHODS=['ccall','callMain']")

    set(EMSDK_FLAGS_LINKER "${EMSDK_FLAGS_LINKER} ${EMSDK_DEBUG_LINKER_FLAGS} --shell-file ${CMAKE_SOURCE_DIR}/Emscripten/launcher_index.html ")

    set(CMAKE_EXECUTABLE_SUFFIX ".html")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${USE_FLAGS} ${EMSDK_FLAGS_COMPILER} ${EMSDK_DEBUG_CFLAGS}")
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} ${USE_FLAGS} ${EMSDK_FLAGS_COMPILER} ${EMSDK_DEBUG_CFLAGS}")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} ${USE_FLAGS} ${EMSDK_FLAGS_LINKER}")

    add_compile_options(-fexceptions)

    include_directories(${CMAKE_SOURCE_DIR}/include ${SDL2_INCLUDE_DIRS} ${FREETYPE_INCLUDE_DIRS} ${VORBIS_INCLUDE_DIRS} ${OGG_INCLUDE_DIRS})

    message( "Emscripten configured\nCMAKE_CXX_FLAGS: ${CMAKE_CXX_FLAGS}\nCMAKE_C_FLAGS: ${CMAKE_C_FLAGS}\nCMAKE_EXE_LINKER_FLAGS: ${CMAKE_EXE_LINKER_FLAGS}\n" )
endif(EMSCRIPTEN)

add_compile_definitions("_FILE_OFFSET_BITS=64")

add_compile_definitions("$<$<CONFIG:DEBUG>:_DEBUG>")
add_compile_definitions("$<$<CONFIG:RELEASE>:NDEBUG>")

if(MSVC)
    # Several compiler processes per project. Only MSBuild hands a project's sources to one compiler
    # call; Ninja starts one call per source, where the option does nothing and gets in the way of a
    # compiler cache (docs/refactor/PLAN.md, 2.9)
    if(CMAKE_GENERATOR MATCHES "Visual Studio")
        add_compile_options(/MP)
    endif()
    # CMake 3.15+ (CMP0092) no longer adds a level by default; /W4 for the targets of ags_warning_free()
    add_compile_options($<IF:$<BOOL:$<TARGET_PROPERTY:AGS_WARNING_FREE>>,/W4,/W3>)
    add_compile_definitions(_CRT_SECURE_NO_DEPRECATE)
    add_compile_definitions(_CRT_NONSTDC_NO_DEPRECATE)
else()
    add_compile_options(
        -fsigned-char
        -fno-strict-aliasing
        -fwrapv

        -Wall
        -Wextra

        -Wendif-labels
        -Wfloat-equal
        -Wformat
        -Wformat-security
        -Winit-self
        -Wmissing-noreturn
        -Wpointer-arith
        -Wshadow
        -Wundef
        -Wwrite-strings
        -Wunused-result

        # probably need fixing but disable until we have time
        -Wno-unknown-pragmas
        -Wno-deprecated-declarations
        -Wno-unused-parameter
        -Wno-sign-compare
        -Wno-cast-align
        -Wno-cast-qual
        -Wno-missing-declarations
        -Wno-switch-enum
        # -Wlarger-than-4096
        -Wno-redundant-decls

        -Werror=write-strings
        #-Werror=implicit-function-declaration
        #-Werror=unused-result
    )

    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wno-old-style-cast>)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Werror=delete-non-virtual-dtor>)

    add_compile_options($<$<COMPILE_LANGUAGE:C>:-Wbad-function-cast>)
    add_compile_options($<$<COMPILE_LANGUAGE:C>:-Wdeclaration-after-statement>)
    add_compile_options($<$<COMPILE_LANGUAGE:C>:-Wno-missing-prototypes>)
    add_compile_options($<$<COMPILE_LANGUAGE:C>:-Wold-style-definition>)
    add_compile_options($<$<COMPILE_LANGUAGE:C>:-Wstrict-prototypes>)

endif()

# Marks a first-party target that builds without warnings (docs/refactor/PLAN.md, 1.5), so that it stays
# so: with AGS_WARNINGS_AS_ERRORS a new warning fails the build. GCC and Clang use the set above; MSVC
# uses /W4 less what that set leaves out too.
function(ags_warning_free target)
    if(MSVC)
        set_target_properties(${target} PROPERTIES AGS_WARNING_FREE ON)
        target_compile_options(${target} PRIVATE
            /wd4100                 # unused parameter (-Wno-unused-parameter)
            /wd4018 /wd4245 /wd4389 # signed with unsigned (-Wno-sign-compare)
            /wd4244 /wd4267         # narrowing conversion, which GCC reports only with -Wconversion: open
        )
        if(AGS_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    elseif(AGS_WARNINGS_AS_ERRORS)
        # -Wfloat-equal stays a warning: GCC reports every exact comparison, also the ones with 0 and 1
        target_compile_options(${target} PRIVATE -Werror -Wno-error=float-equal)
    endif()
endfunction()

include(PrecompiledHeaders)

find_package(PkgConfig)
find_package(Threads)

if(AGS_TESTS)
    if(AGS_USE_LOCAL_GTEST)
        find_package(GTest REQUIRED)
    else()
    include(FetchGoogleTest)
    endif()
    enable_testing()
    include(GoogleTest)

    # Registers the tests of a googletest program with CTest: the program is asked for them when ctest runs.
    # gtest_add_tests, which upstream calls, searches the test sources with CMake's regular expressions at
    # every configure, which was most of a configure's time here (PLAN.md 2.9f). Before CMake 3.18 the choice
    # is that or a discovery during the build, which runs the program in the build's environment.
    function(ags_register_tests target)
        if(CMAKE_VERSION VERSION_LESS 3.18)
            gtest_add_tests(TARGET ${target})
        else()
            gtest_discover_tests(${target} DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 120)
        endif()
    endfunction()
endif()

###############################################################################
# dependencies we download the source or not depending on settings

if(NOT AGS_USE_LOCAL_SDL2 AND NOT EMSCRIPTEN)
    include(FetchSDL2)
else()
    find_package(SDL2 REQUIRED)
    include_directories(${SDL2_INCLUDE_DIRS})
    if(NOT EMSCRIPTEN AND NOT SDL2_LIBRARY)
        # an installed SDL2 sets SDL2_LIBRARIES and the SDL2::SDL2 target; the targets here link ${SDL2_LIBRARY}
        if(TARGET SDL2::SDL2)
            set(SDL2_LIBRARY SDL2::SDL2)
        else()
            set(SDL2_LIBRARY ${SDL2_LIBRARIES})
        endif()
    endif()
endif()

if(NOT AGS_USE_LOCAL_SDL2_SOUND)
    include(FetchSDL_Sound)
else()
    # pkg-config first, as the Makefile build did: SDL_sound's CMake package names its shared library even
    # where only the static one is installed (the Linux builder image removes it), which is a configure error
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(SDL2_SOUND IMPORTED_TARGET SDL2_sound)
    endif()
    if(TARGET PkgConfig::SDL2_SOUND)
        add_library(sdl2_sound-interface INTERFACE)
        target_link_libraries(sdl2_sound-interface INTERFACE PkgConfig::SDL2_SOUND)
        if(UNIX)
            # the static library's own dependency (Libs.private), which pkg-config leaves out
            target_link_libraries(sdl2_sound-interface INTERFACE m)
        endif()
        add_library(SDL2_sound::SDL2_sound ALIAS sdl2_sound-interface)
    else()
        find_package(SDL2_sound REQUIRED)
    endif()
endif()

if(AGS_USE_LOCAL_OGG)
    find_package(Ogg REQUIRED)
else()
    include(FetchOgg)
endif()

if (AGS_USE_LOCAL_VORBIS)
    find_package(Vorbis REQUIRED)
else()
    include(FetchVorbis)
endif()

if (AGS_USE_LOCAL_THEORA)
    find_package(Theora REQUIRED)
else()
    include(FetchTheora)
endif()

###############################################################################
# subdirectories of this project

include(FindLocalOpenAL)
include(FindLocalAllegro)

if (NOT AGS_USE_LOCAL_GLM)
add_subdirectory(libsrc/glm                     EXCLUDE_FROM_ALL)
else()
    find_package(glm REQUIRED)
endif()
if (NOT AGS_USE_LOCAL_TINYXML2)
add_subdirectory(libsrc/tinyxml2                EXCLUDE_FROM_ALL)
else()
    find_package(tinyxml2 REQUIRED)
    add_library(TinyXML2::TinyXML2 ALIAS tinyxml2::tinyxml2)
endif()
if (NOT AGS_USE_LOCAL_MINIZ)
add_subdirectory(libsrc/miniz                   EXCLUDE_FROM_ALL)
else()
    find_package(miniz REQUIRED)
    add_library(MiniZ::MiniZ ALIAS miniz::miniz)
endif()
if (NOT AGS_USE_LOCAL_STB)
add_subdirectory(libsrc/stb                     EXCLUDE_FROM_ALL)
else()
    find_package(stb REQUIRED)
endif()

add_subdirectory(Common/libsrc/aastr-0.1.1      EXCLUDE_FROM_ALL)

add_subdirectory(libsrc/freetype                EXCLUDE_FROM_ALL)
add_subdirectory(libsrc/sdl_ttf                 EXCLUDE_FROM_ALL)

add_subdirectory(Common)

add_subdirectory(Engine/libsrc/apeg-1.2.1       EXCLUDE_FROM_ALL)
if(AGS_OPENGLES2)
    add_subdirectory(Engine/libsrc/glad-gles2   EXCLUDE_FROM_ALL)
else()
    add_subdirectory(Engine/libsrc/glad         EXCLUDE_FROM_ALL)
endif()

if(AGS_BUILD_COMPILER)
    add_subdirectory(Compiler)
endif()

if(AGS_BUILD_TOOLS)
    add_subdirectory(Tools)
endif()

if(AGS_BUILD_EDITOR_NATIVE)
    add_subdirectory(Editor/Native)
endif()

if(AGS_BUILD_ENGINE)
    add_subdirectory(Engine)
    set_property(DIRECTORY ${PROJECT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT ags)
endif()

if(AGS_HEADER_CHECK)
    include(HeaderCheck)
    ags_add_header_checks()
endif()
