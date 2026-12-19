cmake_minimum_required(VERSION 3.25)
project(CrimsonSea VERSION 0.8.1 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(CRIMSON_PORTABLE_ONLY "Build the portable host without a local XBE" OFF)
if(CRIMSON_PORTABLE_ONLY)
    if(WIN32)
        set(XBE_WINDOWS_PORTABLE ON)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(XBE_LINUX_PORTABLE_EXPERIMENT ON)
    else()
        message(FATAL_ERROR "The portable host requires Windows or Linux.")
    endif()
endif()

set(XBE_XDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/xdk")
include(sdk/cross/cmake/XbeRecomp.cmake)

option(CRIMSON_TOOLS_ONLY "Build the metadata tools before preparing the title" OFF)
if(CRIMSON_TOOLS_ONLY)
    return()
endif()

set(title_config "${CMAKE_CURRENT_SOURCE_DIR}/config/game.toml")
if(CRIMSON_PORTABLE_ONLY)
    set(CRIMSON_PORTABLE_CONFIG "${title_config}" CACHE FILEPATH "Verified portable title metadata")
    set(title_config "${CRIMSON_PORTABLE_CONFIG}")
endif()
if(NOT EXISTS "${title_config}")
    message(FATAL_ERROR "Missing config/game.toml. Run ./build.sh locally or restore the verified title metadata.")
endif()

if(NOT EXISTS "${XBE_XDK_DIR}/5120/layout.toml")
    message(FATAL_ERROR "Restore xdk/5120/layout.toml from this checkout.")
endif()

# The pinned SDK has no data-directory hook. Adapt its single path provider
# in the build tree and keep standalone migration unchanged.
set(userdata_source "${XBE_SDK_DIR}/runtime/app/userdata.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${userdata_source}")
file(READ "${userdata_source}" userdata_cpp)
set(standalone_path [=[return ExeDir() / "userdata";]=])
string(FIND "${userdata_cpp}" "${standalone_path}" path_index)
string(FIND "${userdata_cpp}" "void MigrateUserdata() {" migration_index)
if(path_index LESS 0 OR migration_index LESS 0)
    message(FATAL_ERROR "Review the port's data directory adapter for this SDK revision.")
endif()
string(REPLACE "${standalone_path}"
    "if (auto path = LauncherData(); !path.empty()) return path;\n    ${standalone_path}"
    userdata_cpp "${userdata_cpp}")
string(REPLACE "void MigrateUserdata() {" [=[void MigrateUserdata() {
    if (auto path = LauncherData(); !path.empty()) {
        for (auto dir : {"hdd", "logs", "crashes", "cache"})
            std::filesystem::create_directories(path / dir);
        return;
    }]=] userdata_cpp "${userdata_cpp}")
set(port_userdata "${CMAKE_CURRENT_BINARY_DIR}/crimson_userdata.cpp")
file(GENERATE OUTPUT "${port_userdata}" CONTENT "#include \"platform/launcher_data.h\"\n${userdata_cpp}")
list(REMOVE_ITEM XBE_RUNTIME_SOURCES "${userdata_source}")
list(APPEND XBE_RUNTIME_SOURCES "${port_userdata}")
# SHA-1 of the retail image checked by tools/validate_xdk5120.py.
set(retail_sha1 "4f6db0de8694e0415b8dd849443b851b2b36c55f")
if(CRIMSON_PORTABLE_ONLY)
    add_xbe_portable(CrimsonSea_portable "${title_config}" "${retail_sha1}" game)
else()
    find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
    set(config_reader "${XBE_SDK_DIR}/tools/title_config.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${title_config}" "${config_reader}")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${config_reader}" "${title_config}"
        RESULT_VARIABLE config_status
        OUTPUT_VARIABLE config_fields
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_VARIABLE config_error)
    if(NOT config_status STREQUAL "0")
        message(FATAL_ERROR "${config_error}")
    endif()

    string(REGEX MATCH "^assets/default[.]xbe[\r\n]+([0-9]+)$" config_match "${config_fields}")
    if(NOT config_match)
        message(FATAL_ERROR "[xbe].path must be assets/default.xbe.")
    endif()
    set(partitions "${CMAKE_MATCH_1}")
    set(image "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xbe")
    if(NOT EXISTS "${image}")
        message(FATAL_ERROR "Run ./build.sh to extract assets/default.xbe from the local disc.")
    endif()
    file(SHA1 "${image}" image_sha1)
    if(NOT image_sha1 STREQUAL retail_sha1)
        message(FATAL_ERROR "Unsupported assets/default.xbe revision.")
    endif()
    add_xbe_image(CrimsonSea default.xbe game.toml "${partitions}" game)
endif()

# Keep the six title labels in the executable, independent of the working directory.
set(exit_header "namespace exit_game {\ninline constexpr unsigned char labels[][2][164 * 24] = {\n")
foreach(lang EN DE FR)
    string(APPEND exit_header "{\n")
    foreach(state selected normal)
        set(sprite "${CMAKE_CURRENT_SOURCE_DIR}/resources/exit_game/${lang}/EXIT_GAME_${state}.p8-linear")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${sprite}")
        file(SIZE "${sprite}" bytes)
        if(NOT bytes EQUAL 3936)
            message(FATAL_ERROR "Expected a 164x24 P8 sprite in ${sprite}")
        endif()
        file(READ "${sprite}" pixels HEX)
        string(REGEX REPLACE "(..)" "0x\\1," pixels "${pixels}")
        string(APPEND exit_header "{${pixels}},\n")
    endforeach()
    string(APPEND exit_header "},\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/exit_game.h" CONTENT "${exit_header}};\n}\n")
set_property(SOURCE src/game/native_menus.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}")
