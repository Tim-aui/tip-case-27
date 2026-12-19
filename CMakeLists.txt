# StockKeeper — система управления складом (тема проекта № 27)
cmake_minimum_required(VERSION 3.16)

project(StockKeeper
    VERSION 1.0.0
    DESCRIPTION "Система управления складом (Inventory Management)"
    LANGUAGES CXX)

# Пользовательские модули CMake
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(PreventInSourceBuilds)   # сборка только в отдельной директории (out-of-source)
include(CompilerWarnings)

# Стандарт C++17 (без расширений компилятора)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)   # для clang-tidy

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Тип сборки" FORCE)
endif()

option(STOCKKEEPER_BUILD_TESTS "Собирать модульные тесты (GoogleTest)" OFF)

# ---------------------------------------------------------------- зависимости
# SQLite 3 — встраиваемая СУБД для хранения данных
find_package(SQLite3 REQUIRED)
# CMake 4.1+ называет цель SQLite3::SQLite3, более ранние версии — SQLite::SQLite3
if(TARGET SQLite3::SQLite3)
    set(STOCKKEEPER_SQLITE_TARGET SQLite3::SQLite3)
else()
    set(STOCKKEEPER_SQLITE_TARGET SQLite::SQLite3)
endif()

# ----------------------------------------------------------- исходные файлы
set(STOCKKEEPER_SOURCES
    src/money.cpp
    src/util.cpp
    src/crypto.cpp
    src/user.cpp
    src/product.cpp
    src/document.cpp
    src/csv.cpp
    src/table.cpp
    src/sqlite_storage.cpp
    src/repositories.cpp
    src/audit_log.cpp
    src/auth_service.cpp
    src/stock_service.cpp
    src/order_service.cpp
    src/report_service.cpp
    src/csv_importer.cpp
    src/application.cpp
    src/args.cpp
    src/console.cpp
    src/cli_controller.cpp
)

set(STOCKKEEPER_HEADERS
    include/stockkeeper/money.h
    include/stockkeeper/util.h
    include/stockkeeper/crypto.h
    include/stockkeeper/user.h
    include/stockkeeper/product.h
    include/stockkeeper/document.h
    include/stockkeeper/csv.h
    include/stockkeeper/table.h
    include/stockkeeper/repository.h
    include/stockkeeper/sqlite_storage.h
    include/stockkeeper/repositories.h
    include/stockkeeper/audit_log.h
    include/stockkeeper/auth_service.h
    include/stockkeeper/stock_service.h
    include/stockkeeper/order_service.h
    include/stockkeeper/report_service.h
    include/stockkeeper/csv_importer.h
    include/stockkeeper/application.h
    include/stockkeeper/args.h
    include/stockkeeper/console.h
    include/stockkeeper/cli_controller.h
)

# Вся логика — в статической библиотеке: её используют и программа, и тесты
add_library(stockkeeper_core STATIC)
target_sources(stockkeeper_core PRIVATE ${STOCKKEEPER_SOURCES} ${STOCKKEEPER_HEADERS})
target_include_directories(stockkeeper_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(stockkeeper_core PUBLIC ${STOCKKEEPER_SQLITE_TARGET})
target_compile_features(stockkeeper_core PUBLIC cxx_std_17)
# Номер версии задаётся в одном месте — в project()
target_compile_definitions(stockkeeper_core PUBLIC STOCKKEEPER_VERSION="${PROJECT_VERSION}")
stockkeeper_set_warnings(stockkeeper_core)

# Исполняемый файл
add_executable(stockkeeper src/main.cpp)
if(MSVC)
    target_sources(stockkeeper PRIVATE src/stockkeeper.manifest)
endif()
target_include_directories(stockkeeper PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(stockkeeper PRIVATE stockkeeper_core)
stockkeeper_set_warnings(stockkeeper)

# Демонстрационные CSV-файлы копируются рядом с программой
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/examples DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

# Установка и дистрибутивы
include(Packaging)

# ------------------------------------------------------------------- тесты
if(STOCKKEEPER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
