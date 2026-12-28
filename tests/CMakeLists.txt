add_library(gladmediagen_test_support STATIC
    support/FakeClock.h
    support/FakeClock.cpp
    support/DeterministicIdGenerator.h
    support/DeterministicIdGenerator.cpp
    support/FakeTransport.h
    support/FakeTransport.cpp
    support/TempDirGuard.h
    support/TempDirGuard.cpp
)
target_include_directories(gladmediagen_test_support PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/support")
target_link_libraries(gladmediagen_test_support PUBLIC gladmediagen_domain Qt6::Core)

qt_add_executable(test_foundation
    unit/test_foundation.cpp
)
target_link_libraries(test_foundation PRIVATE
    Qt6::Test
    gladmediagen_app
    gladmediagen_test_support
)
add_test(NAME test_foundation COMMAND test_foundation)

add_test(
    NAME test_app_smoke
    COMMAND "$<TARGET_FILE:gladmediagen>" --smoke-exit
)

set_tests_properties(test_foundation test_app_smoke PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)
