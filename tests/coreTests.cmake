# Headless console tests for the core library (no natID needed).
set(CORE_TESTS_NAME core_tests)

add_executable(${CORE_TESTS_NAME} ${CMAKE_CURRENT_LIST_DIR}/core_tests.cpp)
target_link_libraries(${CORE_TESTS_NAME} ${CORE_LIB_NAME})
setIDEPropertiesForExecutable(${CORE_TESTS_NAME})
