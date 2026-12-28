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

add_executable(lock_holder_helper
    integration/storage/lock_holder_helper.cpp
)
target_link_libraries(lock_holder_helper PRIVATE Qt6::Core)

qt_add_executable(test_storage
    integration/storage/test_storage.cpp
)
target_link_libraries(test_storage PRIVATE
    Qt6::Test
    gladmediagen_storage
    gladmediagen_test_support
)
target_compile_definitions(test_storage PRIVATE
    LOCK_HOLDER_HELPER_PATH="$<TARGET_FILE:lock_holder_helper>"
    STORAGE_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/storage"
)
add_dependencies(test_storage lock_holder_helper)
add_test(NAME test_storage COMMAND test_storage)

set_tests_properties(test_foundation test_app_smoke test_storage PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)
