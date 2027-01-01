cmake_minimum_required(VERSION 3.28)
project(trainz12 CXX)

add_subdirectory(jet)
enable_language(C)
include(FetchContent)
option(TAD_REFERENCE_SQLITE "Use build 61388's SQLite 3.7.10 for comparisons" OFF)
if(TAD_REFERENCE_SQLITE)
    FetchContent_Declare(sqlite3071000
        URL https://www.sqlite.org/sqlite-amalgamation-3071000.zip
        URL_HASH SHA256=e7b1f8f98bbcd6d1fcc8a61a630d6aa6371afad1cbb37ce0d1f888cf13e05cef)
    FetchContent_MakeAvailable(sqlite3071000)
    set(tad_sqlite_source "${sqlite3071000_SOURCE_DIR}")
else()
    FetchContent_Declare(sqlite3550000
        URL https://sqlite.org/2026/sqlite-amalgamation-3550000.zip
        URL_HASH SHA256=c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782)
    FetchContent_MakeAvailable(sqlite3550000)
    set(tad_sqlite_source "${sqlite3550000_SOURCE_DIR}")
endif()
add_library(tad_sqlite STATIC "${tad_sqlite_source}/sqlite3.c")
target_include_directories(tad_sqlite PUBLIC "${tad_sqlite_source}")
target_compile_definitions(tad_sqlite PRIVATE SQLITE_TEMP_STORE=1 SQLITE_THREADSAFE=1)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    include(taddaemon/x64.cmake)
    add_executable(diff_scheduler taddaemon/tests/diff_scheduler.cpp taddaemon/SaveScheduler.cpp)
    target_compile_features(diff_scheduler PRIVATE cxx_std_20)
    target_compile_options(diff_scheduler PRIVATE /W4 /EHsc)
    return()
endif()

add_library(trainz_common STATIC common/Stream.cpp common/KUID.cpp common/Transport.cpp)
target_compile_features(trainz_common PUBLIC cxx_std_20)
target_compile_options(trainz_common PUBLIC /W4 /EHsc /Zc:wchar_t- /Zp8)
target_compile_definitions(trainz_common PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(trainz_common PUBLIC common jet/include)
target_link_libraries(trainz_common PUBLIC "${IMPLIB}/KernelStandard_7c.lib" ws2_32)

add_library(trainz_client STATIC trainz/RpcClient.cpp)
target_include_directories(trainz_client PUBLIC trainz)
target_link_libraries(trainz_client PUBLIC trainz_common)

add_library(taddaemon_server STATIC
    taddaemon/AssetIndex.cpp taddaemon/AssetRecord.cpp taddaemon/IndexReader.cpp
    taddaemon/IndexTables.cpp taddaemon/DependencyDatabase.cpp taddaemon/AssetState.cpp
    taddaemon/AssetStore.cpp taddaemon/AssetUpdates.cpp taddaemon/IndexWriter.cpp
    taddaemon/SaveScheduler.cpp taddaemon/LocalConfig.cpp taddaemon/LocalPackages.cpp taddaemon/LocalScript.cpp
    taddaemon/AssetFilter.cpp taddaemon/RpcServer.cpp taddaemon/InfoQueries.cpp
    taddaemon/IndexTasks.cpp taddaemon/ArchiveTasks.cpp taddaemon/PackageTasks.cpp
    taddaemon/DownloadQueue.cpp taddaemon/ServiceTasks.cpp jet/core/Kernel_7c/JetLzss.cpp)
target_include_directories(taddaemon_server PRIVATE "${VCPKG_X86}/include" jet/core/Kernel_7c)
target_link_libraries(taddaemon_server PUBLIC trainz_common)
target_link_libraries(taddaemon_server PRIVATE tad_sqlite "${VCPKG_X86}/lib/zs.lib")

add_executable(TADDaemon WIN32 taddaemon/Main.cpp)
target_compile_definitions(TADDaemon PRIVATE TAD_PORTABLE)
target_link_libraries(TADDaemon PRIVATE version)
add_executable(TADDaemonLab WIN32 EXCLUDE_FROM_ALL taddaemon/Main.cpp)
set_target_properties(TADDaemonLab PROPERTIES OUTPUT_NAME TADDaemon
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lab")
foreach(daemon IN ITEMS TADDaemon TADDaemonLab)
    target_link_libraries(${daemon} PRIVATE taddaemon_server)
    target_link_options(${daemon} PRIVATE /LARGEADDRESSAWARE)
endforeach()

if(NOT TAD_REFERENCE_SQLITE)
    add_custom_target(TADDaemonZip
        COMMAND python -I "${CMAKE_CURRENT_SOURCE_DIR}/../tools/package_taddaemon.py"
            "$<TARGET_FILE:TADDaemon>" "$<CONFIG>"
        DEPENDS TADDaemon
        VERBATIM)
endif()

foreach(test IN ITEMS index tables dependencies state filters config packages script writer scheduler store
                      info index_tasks archives tasks downloads services repair)
    add_executable(diff_${test} taddaemon/tests/diff_${test}.cpp)
    target_link_libraries(diff_${test} PRIVATE taddaemon_server)
endforeach()
target_include_directories(diff_downloads PRIVATE "${VCPKG_X86}/include")
target_link_libraries(diff_dependencies PRIVATE tad_sqlite)
target_link_libraries(diff_packages PRIVATE tad_sqlite)
target_link_libraries(diff_store PRIVATE tad_sqlite)
target_link_options(diff_index PRIVATE /LARGEADDRESSAWARE)
target_link_options(diff_writer PRIVATE /LARGEADDRESSAWARE)
target_link_options(diff_store PRIVATE /LARGEADDRESSAWARE)

add_executable(diff_rpc taddaemon/tests/diff_rpc.cpp)
target_link_libraries(diff_rpc PRIVATE taddaemon_server trainz_client)
add_executable(diff_transport common/tests/diff_transport.cpp)
target_link_libraries(diff_transport PRIVATE trainz_common)
add_executable(diff_stream common/tests/diff_stream.cpp)
target_link_libraries(diff_stream PRIVATE trainz_common bcrypt)
# The stock stream routines reference data at absolute addresses 005ca000..0062da28.
target_link_options(diff_stream PRIVATE /BASE:0x500000 /FIXED /DYNAMICBASE:NO)
