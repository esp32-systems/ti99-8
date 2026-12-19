#
#       To add a module, add it to include_directories and non bottom tier interface libraries
#       Could 'appify' this with a skeleton ?
#
cmake_minimum_required(VERSION 3.13)
project(runtime)

option(SDL_LOCATION "Use a specific location" OFF)
#
#       This forces RUNTIME compilation, which stops ESP-IDF libraries etc. being
#       used.
#
add_compile_definitions(RUNTIME)
add_compile_definitions(DEBUG)
#
#       The CPU debugger (library/<CPU_PART>/debugger), as on the board, only if the
#       application asks for it (CPU_DEBUGGER = 1 in its Makefile). It runs normally
#       (F6 stops it) ; -debug starts it stopped, in the debugger.
#
option(CPU_DEBUGGER "Include the CPU debugger" OFF)
set(CPU_PART tms9995)
if (CPU_DEBUGGER)
    add_compile_definitions(CPU_DEBUGGER)
endif()
#
#       BACKSLASH=1 makes file names use \ instead of / (Windows). The makefiles pass it;
#       if not given, it is set from the platform.
#
if (NOT DEFINED BACKSLASH)
    if (WIN32)
        set(BACKSLASH 1)
    else()
        set(BACKSLASH 0)
    endif()
endif()
add_compile_definitions(BACKSLASH=${BACKSLASH})
#
#       Compile options
#
add_compile_options(-Wall -Wno-unused-variable -Wno-unused-function -Werror -Wno-char-subscripts)
#
#       Include directories : the runtime's, and every library part's interface.
#
include_directories(include)
set(LIBDIR ${ROOTDIR}/library)
include_directories(${LIBDIR}/include)
file(GLOB PART_INCLUDES LIST_DIRECTORIES true "${LIBDIR}/*/include")
include_directories(${PART_INCLUDES})
if (CPU_DEBUGGER)
    include_directories(${LIBDIR}/${CPU_PART}/debugger)
endif()
#
#       Add the SDL3 stuff
#
if(SDL_LOCATION)
    add_subdirectory(somewhere.sdl3.is EXCLUDE_FROM_ALL)
else()
    find_package(SDL3 REQUIRED CONFIG COMPONENTS SDL3)
endif()
#
#       Runtime source.
#
file(GLOB_RECURSE RUNTIME_SOURCES "source/*.c")
#
#       The module/app that one wishes to actually run.
#
file(GLOB APP_TOP_SOURCES "${APPDIR}/*.[csS]")
file(GLOB_RECURSE APP_SOURCES "${APPDIR}/app/*.[csS]")
file(GLOB_RECURSE APP_LIBRARY "${APPDIR}/library/*.[csS]")
include_directories(${APPDIR}/include)
#
#       --help : the runtime's options, then the application's, from help.txt in its directory
#       (if it has one), made into apphelp.h. Changing help.txt runs CMake again.
#
get_filename_component(APP_NAME ${APPDIR} NAME)
set(APP_HELP "")
if (EXISTS ${APPDIR}/help.txt)
    file(READ ${APPDIR}/help.txt APP_HELP)
    string(REPLACE "\\" "\\\\" APP_HELP "${APP_HELP}")
    string(REPLACE "\"" "\\\"" APP_HELP "${APP_HELP}")
    string(REPLACE "\n" "\\n\"\n    \"" APP_HELP "${APP_HELP}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${APPDIR}/help.txt)
endif()
file(WRITE ${CMAKE_BINARY_DIR}/apphelp.h.new "static const char APP_NAME[] = \"${APP_NAME}\";\nstatic const char APP_HELP[] =\n    \"${APP_HELP}\";\n")
configure_file(${CMAKE_BINARY_DIR}/apphelp.h.new ${CMAKE_BINARY_DIR}/generated/apphelp.h COPYONLY)
include_directories(${CMAKE_BINARY_DIR}/generated)

#
#       The library parts the runtime builds as they are (the board only parts, display, usb,
#       psram and storage, have runtime versions in source/). Machine parts are added here
#       as they are written, the CPU's (CPU_PART) with them.
#
set(RUNTIME_PARTS keyboard hid output sound tms9995 vdp sn76496 tms5220)
set(PART_SOURCES "")
foreach(part ${RUNTIME_PARTS})
    file(GLOB_RECURSE part_sources "${LIBDIR}/${part}/src/*.[csS]")
    list(APPEND PART_SOURCES ${part_sources})
endforeach()
if (CPU_DEBUGGER)
    file(GLOB_RECURSE DEBUGGER_SOURCES "${LIBDIR}/${CPU_PART}/debugger/*.[csS]")
    list(APPEND PART_SOURCES ${DEBUGGER_SOURCES})
endif()

add_executable(runtime 
    ${APP_TOP_SOURCES} ${APP_SOURCES} ${APP_LIBRARY} ${RUNTIME_SOURCES}
    ${LIBDIR}/display/src/systemfont.c
    ${LIBDIR}/storage/src/fileio/changedir.c
    ${PART_SOURCES}
)

target_link_libraries(runtime PRIVATE SDL3::SDL3)
if(WIN32)
    target_link_libraries(runtime PRIVATE ws2_32)                                   # serial.c : -control, -serial
endif()
