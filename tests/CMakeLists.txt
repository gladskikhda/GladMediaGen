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

qt_add_executable(test_catalog
    unit/catalog/test_catalog.cpp
)
target_link_libraries(test_catalog PRIVATE
    Qt6::Test
    gladmediagen_catalog
    gladmediagen_test_support
)
target_compile_definitions(test_catalog PRIVATE
    EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples"
)
add_test(NAME test_catalog COMMAND test_catalog)

qt_add_executable(test_catalog_contracts
    contracts/catalog/test_catalog_contracts.cpp
)
target_link_libraries(test_catalog_contracts PRIVATE
    Qt6::Test
    gladmediagen_catalog
    gladmediagen_test_support
)
target_compile_definitions(test_catalog_contracts PRIVATE
    EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples"
)
add_test(NAME test_catalog_contracts COMMAND test_catalog_contracts)

qt_add_executable(test_media
    integration/media/test_media.cpp
)
target_link_libraries(test_media PRIVATE
    Qt6::Test
    gladmediagen_media
    gladmediagen_test_support
)
target_compile_definitions(test_media PRIVATE
    MEDIA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/media"
)
add_test(NAME test_media COMMAND test_media)

qt_add_executable(test_job_state_machine
    unit/jobs/test_job_state_machine.cpp
)
target_link_libraries(test_job_state_machine PRIVATE
    Qt6::Test
    gladmediagen_jobs
    gladmediagen_test_support
)
add_test(NAME test_job_state_machine COMMAND test_job_state_machine)

qt_add_executable(test_job_engine
    integration/jobs/test_job_engine.cpp
)
target_link_libraries(test_job_engine PRIVATE
    Qt6::Test
    gladmediagen_jobs
    gladmediagen_test_support
)
target_compile_definitions(test_job_engine PRIVATE
    EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples"
)
add_test(NAME test_job_engine COMMAND test_job_engine)

qt_add_executable(test_visual_base
    qml/visual/test_visual_base.cpp
)
target_link_libraries(test_visual_base PRIVATE
    Qt6::Test
    gladmediagen_presentation
    gladmediagen_test_support
)
target_compile_definitions(test_visual_base PRIVATE
    QML_SOURCE_DIR="${CMAKE_SOURCE_DIR}/src/qml"
    APP_BINARY_PATH="$<TARGET_FILE:gladmediagen>"
)
add_dependencies(test_visual_base gladmediagen)
add_test(NAME test_visual_base COMMAND test_visual_base)

qt_add_executable(test_workspace_ui
    qml/workspace/test_workspace_ui.cpp
)
target_link_libraries(test_workspace_ui PRIVATE
    Qt6::Test
    gladmediagen_presentation
    gladmediagen_storage
    gladmediagen_test_support
)
target_compile_definitions(test_workspace_ui PRIVATE
    QML_SOURCE_DIR="${CMAKE_SOURCE_DIR}/src/qml"
    APP_BINARY_PATH="$<TARGET_FILE:gladmediagen>"
    LOCK_HOLDER_HELPER_PATH="$<TARGET_FILE:lock_holder_helper>"
)
add_dependencies(test_workspace_ui gladmediagen lock_holder_helper)
add_test(NAME test_workspace_ui COMMAND test_workspace_ui)

qt_add_executable(test_prompt_tag_parser
    unit/composer/test_prompt_tag_parser.cpp
)
target_link_libraries(test_prompt_tag_parser PRIVATE
    Qt6::Test
    gladmediagen_presentation
)
add_test(NAME test_prompt_tag_parser COMMAND test_prompt_tag_parser)

qt_add_executable(test_composer_ui
    qml/composer/test_composer_ui.cpp
)
target_link_libraries(test_composer_ui PRIVATE
    Qt6::Test
    gladmediagen_presentation
    gladmediagen_storage
    gladmediagen_media
    gladmediagen_test_support
)
target_compile_definitions(test_composer_ui PRIVATE
    MEDIA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/media"
    QML_SOURCE_DIR="${CMAKE_SOURCE_DIR}/src/qml"
    APP_BINARY_PATH="$<TARGET_FILE:gladmediagen>"
)
add_dependencies(test_composer_ui gladmediagen)
add_test(NAME test_composer_ui COMMAND test_composer_ui)

qt_add_executable(test_secret_store
    integration/config/test_secret_store.cpp
)
target_link_libraries(test_secret_store PRIVATE
    Qt6::Test
    gladmediagen_config
)
add_test(NAME test_secret_store COMMAND test_secret_store)

qt_add_executable(test_settings_inspector
    qml/settings/test_settings_inspector.cpp
)
target_link_libraries(test_settings_inspector PRIVATE
    Qt6::Test
    gladmediagen_presentation
    gladmediagen_catalog
    gladmediagen_config
    gladmediagen_test_support
)
target_compile_definitions(test_settings_inspector PRIVATE
    QML_SOURCE_DIR="${CMAKE_SOURCE_DIR}/src/qml"
    GLADUI_QML_DIR="${CMAKE_SOURCE_DIR}/extern/gladui/qml"
    APP_BINARY_PATH="$<TARGET_FILE:gladmediagen>"
    EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples"
)
add_dependencies(test_settings_inspector gladmediagen)
add_test(NAME test_settings_inspector COMMAND test_settings_inspector)

qt_add_executable(test_history_ui
    qml/history/test_history_ui.cpp
)
target_link_libraries(test_history_ui PRIVATE
    Qt6::Test
    gladmediagen_presentation
    gladmediagen_storage
    gladmediagen_media
    gladmediagen_test_support
)
target_compile_definitions(test_history_ui PRIVATE
    MEDIA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/media"
    QML_SOURCE_DIR="${CMAKE_SOURCE_DIR}/src/qml"
    APP_BINARY_PATH="$<TARGET_FILE:gladmediagen>"
)
add_dependencies(test_history_ui gladmediagen)
add_test(NAME test_history_ui COMMAND test_history_ui)

qt_add_executable(test_offline_e2e
    e2e/test_offline_e2e.cpp
)
target_link_libraries(test_offline_e2e PRIVATE
    Qt6::Test
    gladmediagen_composition
    gladmediagen_test_support
)
target_compile_definitions(test_offline_e2e PRIVATE
    MEDIA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/media"
)
add_test(NAME test_offline_e2e COMMAND test_offline_e2e)

qt_add_executable(test_offline_resilience
    system/offline/test_offline_resilience.cpp
)
target_link_libraries(test_offline_resilience PRIVATE
    Qt6::Test
    gladmediagen_composition
    gladmediagen_test_support
)
target_compile_definitions(test_offline_resilience PRIVATE
    APP_BINARY_PATH="$<TARGET_FILE:gladmediagen>"
)
add_dependencies(test_offline_resilience gladmediagen)
add_test(NAME test_offline_resilience COMMAND test_offline_resilience)

qt_add_executable(test_http_transport
    integration/http/test_http_transport.cpp
)
target_link_libraries(test_http_transport PRIVATE
    Qt6::Test
    Qt6::Network
    Qt6::Concurrent
    gladmediagen_http
    gladmediagen_config
    gladmediagen_test_support
)
add_test(NAME test_http_transport COMMAND test_http_transport)

qt_add_executable(test_kodikrouter_contracts
    contracts/kodikrouter/test_kodikrouter_contracts.cpp
)
target_link_libraries(test_kodikrouter_contracts PRIVATE
    Qt6::Test
    gladmediagen_jobs
    gladmediagen_catalog
    gladmediagen_config
    gladmediagen_test_support
)
target_compile_definitions(test_kodikrouter_contracts PRIVATE
    KODIKROUTER_PROFILES_DIR="${CMAKE_SOURCE_DIR}/profiles/kodikrouter"
    MEDIA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/media"
)
add_test(NAME test_kodikrouter_contracts COMMAND test_kodikrouter_contracts)

qt_add_executable(test_provider_matrix_contracts
    contracts/matrix/test_provider_matrix_contracts.cpp
)
target_link_libraries(test_provider_matrix_contracts PRIVATE
    Qt6::Test
    gladmediagen_jobs
    gladmediagen_catalog
    gladmediagen_presentation
    gladmediagen_config
    gladmediagen_test_support
)
target_compile_definitions(test_provider_matrix_contracts PRIVATE
    PROFILES_ROOT_DIR="${CMAKE_SOURCE_DIR}/profiles"
    SRC_ROOT_DIR="${CMAKE_SOURCE_DIR}/src"
    MEDIA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/media"
)
add_test(NAME test_provider_matrix_contracts COMMAND test_provider_matrix_contracts)

add_library(gladmediagen_demo4_builder STATIC
    system/benchmark/Demo4DatasetBuilder.h
    system/benchmark/Demo4DatasetBuilder.cpp
)
target_include_directories(gladmediagen_demo4_builder PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/system/benchmark")
target_link_libraries(gladmediagen_demo4_builder PUBLIC
    gladmediagen_storage
    gladmediagen_catalog
    gladmediagen_media
    gladmediagen_app
    Qt6::Core
    Qt6::Gui
)

qt_add_executable(demo4_seeder
    system/benchmark/demo4_seeder.cpp
)
target_link_libraries(demo4_seeder PRIVATE
    gladmediagen_demo4_builder
    gladmediagen_config
    Qt6::Core
    Qt6::Gui
)
target_compile_definitions(demo4_seeder PRIVATE
    MEDIA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/media"
)

qt_add_executable(test_scale_demo4
    system/benchmark/test_scale_demo4.cpp
)
target_link_libraries(test_scale_demo4 PRIVATE
    Qt6::Test
    gladmediagen_demo4_builder
    gladmediagen_presentation
    gladmediagen_config
    gladmediagen_test_support
)
target_compile_definitions(test_scale_demo4 PRIVATE
    MEDIA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/media"
    QML_SOURCE_DIR="${CMAKE_SOURCE_DIR}/src/qml"
)
add_test(NAME test_scale_demo4 COMMAND test_scale_demo4)

set_tests_properties(test_foundation test_app_smoke test_storage test_catalog test_catalog_contracts test_media test_job_state_machine test_job_engine test_visual_base test_workspace_ui test_prompt_tag_parser test_composer_ui test_secret_store test_settings_inspector test_history_ui test_offline_e2e test_offline_resilience test_http_transport test_kodikrouter_contracts test_provider_matrix_contracts test_scale_demo4 PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)
