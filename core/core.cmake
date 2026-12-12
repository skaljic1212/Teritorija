# Core game logic + AI: plain C++17 static library, NO natID/gui includes,
# so it can be tested headless by tests/core_tests.cpp.
set(CORE_LIB_NAME teritorijaCore)

file(GLOB CORE_SOURCES ${CMAKE_CURRENT_LIST_DIR}/*.cpp ${CMAKE_CURRENT_LIST_DIR}/ai/*.cpp)
file(GLOB CORE_INCS    ${CMAKE_CURRENT_LIST_DIR}/*.h   ${CMAKE_CURRENT_LIST_DIR}/ai/*.h)

add_library(${CORE_LIB_NAME} STATIC ${CORE_SOURCES} ${CORE_INCS})

source_group("inc" FILES ${CORE_INCS})
source_group("src" FILES ${CORE_SOURCES})

target_include_directories(${CORE_LIB_NAME} PUBLIC ${CMAKE_CURRENT_LIST_DIR})
