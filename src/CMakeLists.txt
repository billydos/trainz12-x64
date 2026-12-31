cmake_minimum_required(VERSION 3.28)
project(trainz12 CXX)

add_subdirectory(jet)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    return()  # Only Jet has x64 targets so far.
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

add_library(taddaemon_server STATIC taddaemon/AssetIndex.cpp taddaemon/RpcServer.cpp)
target_link_libraries(taddaemon_server PUBLIC trainz_common)

add_executable(diff_rpc taddaemon/tests/diff_rpc.cpp)
target_link_libraries(diff_rpc PRIVATE taddaemon_server trainz_client)
add_executable(diff_transport common/tests/diff_transport.cpp)
target_link_libraries(diff_transport PRIVATE trainz_common)
add_executable(diff_stream common/tests/diff_stream.cpp)
target_link_libraries(diff_stream PRIVATE trainz_common bcrypt)
# The stock stream routines reference data at absolute addresses 005ca000..0062da28.
target_link_options(diff_stream PRIVATE /BASE:0x500000 /FIXED /DYNAMICBASE:NO)
