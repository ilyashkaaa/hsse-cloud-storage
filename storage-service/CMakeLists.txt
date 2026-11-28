cmake_minimum_required(VERSION 3.16)
project(StorageService CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE)
    list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew")
endif()

find_package(Drogon REQUIRED)
find_package(CURL REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(PostgreSQL REQUIRED)
find_package(GTest REQUIRED)

include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CURL_INCLUDE_DIRS}
    ${PostgreSQL_INCLUDE_DIRS}
)

file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/config.json DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

set(CORE_SOURCES
    src/repository/storage_repository.cpp
    src/service/storage_service.cpp
    src/controller/storage_controller.cpp
)

add_executable(storage_service
    src/main.cpp
    src/controller/drive_controller.cpp
    ${CORE_SOURCES}
)
target_link_libraries(storage_service PRIVATE
    Drogon::Drogon
    ${CURL_LIBRARIES}
    OpenSSL::Crypto
    PostgreSQL::PostgreSQL
)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    enable_testing()
    add_executable(storage_unit_tests
        tests/test_storage.cpp
        ${CORE_SOURCES}
    )
    target_link_libraries(storage_unit_tests PRIVATE
        Drogon::Drogon
        ${CURL_LIBRARIES}
        OpenSSL::Crypto
        GTest::gtest
        GTest::gtest_main
    )
    add_test(NAME StorageTests COMMAND storage_unit_tests)
endif()
