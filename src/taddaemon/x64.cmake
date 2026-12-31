# Offline persistence only: no RPC transport, Jet stand-in or original import libraries.
add_library(tad_dependencies STATIC taddaemon/DependencyDatabase.cpp)
target_compile_features(tad_dependencies PUBLIC cxx_std_20)
target_compile_options(tad_dependencies PUBLIC /W4 /EHsc /Zc:wchar_t- /Zp8)
target_compile_definitions(tad_dependencies PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(tad_dependencies PUBLIC common)
target_link_libraries(tad_dependencies PUBLIC tad_sqlite)

add_executable(diff_dependencies taddaemon/tests/diff_dependencies.cpp)
target_link_libraries(diff_dependencies PRIVATE tad_dependencies)

add_executable(diff_writer taddaemon/tests/diff_writer.cpp
    common/Stream.cpp common/KUID.cpp jet/core/KernelStandard_7c/FilePath.cpp
    taddaemon/AssetIndex.cpp taddaemon/AssetRecord.cpp taddaemon/AssetState.cpp
    taddaemon/IndexReader.cpp taddaemon/IndexTables.cpp taddaemon/IndexWriter.cpp)
target_include_directories(diff_writer PRIVATE jet/include)
target_compile_definitions(diff_writer PRIVATE JET_KS_STATIC _CRT_SECURE_NO_WARNINGS)
target_link_libraries(diff_writer PRIVATE tad_dependencies)
