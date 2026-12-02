include(FetchContent)

FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG        v2.4.11
    GIT_SHALLOW    TRUE)
set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5) # doctest declares an old cmake_minimum_required
FetchContent_MakeAvailable(doctest)

add_executable(R3CppTests
    main.cpp
    DisposableTests.cpp
    CancellationTests.cpp
    SubjectTests.cpp
    OperatorTests.cpp
    FactoryTests.cpp
    TimeFrameTests.cpp
    ReactivePropertyTests.cpp
    UniTaskTests.cpp
    AsyncOperatorTests.cpp
    DiagnosticsTests.cpp)

target_link_libraries(R3CppTests PRIVATE R3Cpp::R3Cpp doctest::doctest)

if(MSVC)
    target_compile_options(R3CppTests PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(R3CppTests PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_test(NAME R3CppTests COMMAND R3CppTests)
