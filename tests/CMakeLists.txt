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
    test_storage.cpp
    test_auth.cpp
    test_reports.cpp
    test_cli.cpp
)
target_link_libraries(stockkeeper_tests PRIVATE stockkeeper_core GTest::gtest_main)
target_compile_definitions(stockkeeper_tests PRIVATE
    STOCKKEEPER_EXAMPLES_DIR="${PROJECT_SOURCE_DIR}/examples")
stockkeeper_set_warnings(stockkeeper_tests)

include(GoogleTest)
gtest_discover_tests(stockkeeper_tests)

# Сквозной тест собранной программы; тем же скриптом проверяются образ Docker и пакеты.
find_program(STOCKKEEPER_BASH bash)
if(STOCKKEEPER_BASH AND NOT WIN32)
    add_test(NAME e2e COMMAND ${STOCKKEEPER_BASH} ${CMAKE_CURRENT_SOURCE_DIR}/e2e.sh $<TARGET_FILE:stockkeeper>)
endif()
