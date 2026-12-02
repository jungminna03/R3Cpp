cmake_minimum_required(VERSION 3.21)

project(R3Cpp
    VERSION 0.1.0
    DESCRIPTION "C++ port of Cysharp/R3 (Reactive Extensions) with UniTask-style async, for single-threaded game loops"
    HOMEPAGE_URL "https://github.com/jungminna03/R3Cpp"
    LANGUAGES CXX)

include(GNUInstallDirs)

option(R3CPP_BUILD_TESTS "Build R3Cpp tests" ${PROJECT_IS_TOP_LEVEL})
option(R3CPP_BUILD_EXAMPLES "Build R3Cpp examples" ${PROJECT_IS_TOP_LEVEL})
option(R3CPP_INSTALL "Generate the install target" ${PROJECT_IS_TOP_LEVEL})

# ---- Library (header-only) ----
add_library(R3Cpp INTERFACE)
add_library(R3Cpp::R3Cpp ALIAS R3Cpp)

target_include_directories(R3Cpp INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

target_compile_features(R3Cpp INTERFACE cxx_std_20)

# ---- Tests / examples ----
if(R3CPP_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(R3CPP_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

# ---- Install / package (find_package(R3Cpp) -> R3Cpp::R3Cpp) ----
if(R3CPP_INSTALL)
    include(CMakePackageConfigHelpers)

    install(TARGETS R3Cpp EXPORT R3CppTargets)
    install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(EXPORT R3CppTargets
        NAMESPACE R3Cpp::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/R3Cpp)

    configure_package_config_file(cmake/R3CppConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/R3CppConfig.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/R3Cpp)
    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/R3CppConfigVersion.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMinorVersion
        ARCH_INDEPENDENT)
    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/R3CppConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/R3CppConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/R3Cpp)
endif()
