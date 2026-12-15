cmake_minimum_required(VERSION 3.22)
project(reg2_multiplayer_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
enable_testing()

set(GTA2_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
if(EXISTS "${GTA2_ROOT}/build/reg2-net/CMakeLists.txt")
    set(REG2_NET_DIR "${GTA2_ROOT}/build/reg2-net")
else()
    set(REG2_NET_DIR "$ENV{HOME}/reg2-net")
endif()

add_subdirectory("${REG2_NET_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/reg2_net" EXCLUDE_FROM_ALL)

find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

add_executable(test_reg2_multiplayer
    test_reg2_multiplayer.cpp
    "${GTA2_ROOT}/src/mods/reg2-multiplayer/session.cpp"
)
target_include_directories(test_reg2_multiplayer PRIVATE "${GTA2_ROOT}/src")
target_compile_definitions(test_reg2_multiplayer PRIVATE GTA2_HOST_TEST=1)
target_compile_options(test_reg2_multiplayer PRIVATE -Wall -Wextra -Werror)
target_link_libraries(test_reg2_multiplayer PRIVATE
    reg2_net
    reg2_transport
    reg2_schema
    ZLIB::ZLIB
    Threads::Threads
)

add_test(NAME reg2_multiplayer_tests COMMAND test_reg2_multiplayer)
