# Модульные тесты (GoogleTest). Включаются опцией -DSTOCKKEEPER_BUILD_TESTS=ON.
# Используется установленный GoogleTest, а при его отсутствии — загружается через FetchContent.

find_package(GTest QUIET)
if(NOT GTest_FOUND)
    include(FetchContent)
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

add_executable(stockkeeper_tests
    test_money_util.cpp
    test_crypto.cpp
    test_csv_args.cpp
    test_stock.cpp
    test_auth.cpp
    test_reports.cpp
    test_cli.cpp
)
target_link_libraries(stockkeeper_tests PRIVATE stockkeeper_core GTest::gtest_main)
stockkeeper_set_warnings(stockkeeper_tests)

include(GoogleTest)
gtest_discover_tests(stockkeeper_tests)
