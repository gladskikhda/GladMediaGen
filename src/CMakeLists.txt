# Layer target graph (docs/ARCH.md):
#   gladmediagen_domain -> gladmediagen_app -> gladmediagen_presentation -> gladmediagen

if(NOT GLADMEDIAGEN_TOP_LEVEL_PROJECT)
    message(FATAL_ERROR
        "GladMediaGen must be configured from the repository root CMakeLists.txt.")
endif()

add_library(gladmediagen_domain STATIC
    domain/Error.h
    domain/Ids.h
    domain/WorkspaceTypes.h
    domain/MediaTypes.h
    domain/CatalogTypes.h
    domain/ChatTypes.h
    domain/TransportTypes.h
    domain/DomainRules.h
    domain/DomainRules.cpp
    domain/workspace/WorkspaceOrdering.h
    domain/workspace/WorkspaceOrdering.cpp
    domain/workspace/PathSafety.h
    domain/workspace/PathSafety.cpp
    domain/ports/IWorkspacePort.h
    domain/ports/IChatStorePort.h
    domain/ports/IMediaStorePort.h
    domain/ports/ICatalogPort.h
    domain/ports/IAdapterPort.h
    domain/ports/ITransportPort.h
    domain/ports/IGenerationPort.h
)
target_include_directories(gladmediagen_domain PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gladmediagen_domain PUBLIC Qt6::Core)

add_library(gladmediagen_storage STATIC
    storage/AtomicJson.h
    storage/AtomicJson.cpp
    storage/ITrashBackend.h
    storage/SystemTrashBackend.h
    storage/SystemTrashBackend.cpp
    storage/ProjectLock.h
    storage/ProjectLock.cpp
    storage/StorageMigration.h
    storage/StorageMigration.cpp
    storage/WorkspaceStore.h
    storage/WorkspaceStore.cpp
    storage/ChatStore.h
    storage/ChatStore.cpp
)
target_include_directories(gladmediagen_storage PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gladmediagen_storage PUBLIC gladmediagen_domain Qt6::Core)

add_library(gladmediagen_catalog STATIC
    catalog/ProfileValidator.h
    catalog/ProfileValidator.cpp
    catalog/ModelCatalog.h
    catalog/ModelCatalog.cpp
    catalog/DeclarativeAdapter.h
    catalog/DeclarativeAdapter.cpp
)
target_include_directories(gladmediagen_catalog PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gladmediagen_catalog PUBLIC gladmediagen_domain gladmediagen_storage Qt6::Core)

add_library(gladmediagen_media STATIC
    media/MediaInspector.h
    media/MediaInspector.cpp
    media/AtomicMediaFile.h
    media/AtomicMediaFile.cpp
    media/ThumbnailPool.h
    media/ThumbnailPool.cpp
    media/VideoThumbnailExtractor.h
    media/VideoThumbnailExtractor.cpp
    media/FileReveal.h
    media/FileReveal.cpp
    media/MediaStore.h
    media/MediaStore.cpp
)
target_include_directories(gladmediagen_media PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gladmediagen_media PUBLIC
    gladmediagen_domain
    gladmediagen_storage
    Qt6::Core
    Qt6::Gui
    Qt6::Concurrent
    Qt6::Multimedia
)

add_library(gladmediagen_jobs STATIC
    app/jobs/DiagnosticLog.h
    app/jobs/DiagnosticLog.cpp
    app/jobs/GenerationEngine.h
    app/jobs/GenerationEngine.cpp
    providers/mock/MockTransport.h
    providers/mock/MockTransport.cpp
)
target_include_directories(gladmediagen_jobs PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gladmediagen_jobs PUBLIC
    gladmediagen_domain
    gladmediagen_storage
    gladmediagen_catalog
    gladmediagen_media
    Qt6::Core
    Qt6::Gui
)

add_library(gladmediagen_http STATIC
    providers/http/HttpTransport.h
    providers/http/HttpTransport.cpp
)
target_include_directories(gladmediagen_http PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gladmediagen_http PUBLIC
    gladmediagen_domain
    gladmediagen_config
    Qt6::Core
    Qt6::Network
)

add_library(gladmediagen_app STATIC
    app/SystemClock.h
    app/SystemClock.cpp
    app/UuidGenerator.h
    app/UuidGenerator.cpp
    app/AppContext.h
    app/AppContext.cpp
)
target_include_directories(gladmediagen_app PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gladmediagen_app PUBLIC gladmediagen_domain Qt6::Core)

qt_add_library(gladmediagen_config STATIC
    config/SecretStore.h
    config/SecretStore.cpp
)
target_include_directories(gladmediagen_config PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gladmediagen_config PUBLIC Qt6::Core)

if(WIN32)
    target_sources(gladmediagen_config PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/config/SecretStore_win.cpp")
    target_link_libraries(gladmediagen_config PRIVATE advapi32)
elseif(APPLE)
    target_sources(gladmediagen_config PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/config/SecretStore_mac.cpp")
    find_library(SECURITY_FRAMEWORK Security REQUIRED)
    find_library(COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
    target_link_libraries(gladmediagen_config PRIVATE ${SECURITY_FRAMEWORK} ${COREFOUNDATION_FRAMEWORK})
else()
    target_sources(gladmediagen_config PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/config/SecretStore_linux.cpp")
    target_link_libraries(gladmediagen_config PRIVATE Qt6::DBus)
endif()

qt_add_library(gladmediagen_presentation STATIC
    presentation/AppShellViewModel.h
    presentation/AppShellViewModel.cpp
    presentation/UiController.h
    presentation/UiController.cpp
    presentation/WindowPlacement.h
    presentation/WindowPlacement.cpp
    presentation/workspace/WorkspaceTreeModel.h
    presentation/workspace/WorkspaceTreeModel.cpp
    presentation/workspace/WorkspaceViewModel.h
    presentation/workspace/WorkspaceViewModel.cpp
    presentation/composer/PromptTagParser.h
    presentation/composer/PromptTagParser.cpp
    presentation/composer/ComposerViewModel.h
    presentation/composer/ComposerViewModel.cpp
    presentation/catalog/CatalogViewModel.h
    presentation/catalog/CatalogViewModel.cpp
    presentation/catalog/InspectorViewModel.h
    presentation/catalog/InspectorViewModel.cpp
    presentation/history/HistoryListModel.h
    presentation/history/HistoryListModel.cpp
    presentation/history/HistoryViewModel.h
    presentation/history/HistoryViewModel.cpp
)
target_include_directories(gladmediagen_presentation PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gladmediagen_presentation PUBLIC
    gladmediagen_app
    gladmediagen_storage
    gladmediagen_media
    gladmediagen_catalog
    gladmediagen_config
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Concurrent
)

add_library(gladmediagen_composition STATIC
    app/composition/OfflineStudioController.h
    app/composition/OfflineStudioController.cpp
)
target_include_directories(gladmediagen_composition PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gladmediagen_composition PUBLIC
    gladmediagen_presentation
    gladmediagen_jobs
    gladmediagen_http
    gladmediagen_catalog
    gladmediagen_media
    gladmediagen_storage
    Qt6::Core
)

qt_add_executable(gladmediagen
    main.cpp
    "${CMAKE_SOURCE_DIR}/resources/resources.qrc"
)

file(GLOB UI_ICON_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/resources/icons/ui/*.svg")
qt_add_resources(gladmediagen "ui_icons"
    PREFIX "/icons/ui"
    BASE "${CMAKE_SOURCE_DIR}/resources/icons/ui"
    FILES ${UI_ICON_FILES}
)

set(GLADMEDIAGEN_QML_FILES
    qml/Theme.qml
    qml/Main.qml
    qml/MainWindow/Header.qml
    qml/MainWindow/Footer.qml
    qml/Common/DialogButtons.qml
    qml/Common/Icon.qml
    qml/Common/IconToolButton.qml
    qml/Common/LLOButton.qml
    qml/Common/LLOCheckBox.qml
    qml/Common/LLOComboBox.qml
    qml/Common/LLOLabel.qml
    qml/Common/LLORadioButton.qml
    qml/Common/LLOSpinBox.qml
    qml/Common/AspectRatioComboBox.qml
    qml/Common/SliderNumberField.qml
    qml/Common/ParamsTableEditor.qml
    qml/Common/RerunConfirmDialog.qml
    qml/Common/SecretKeyField.qml
    qml/Common/SegmentedControl.qml
    qml/Common/SettingsFooter.qml
    qml/Common/SettingsSurface.qml
    qml/Common/SettingsTabBar.qml
    qml/Composer/AttachmentCard.qml
    qml/Composer/FramesSlotsBar.qml
    qml/Composer/ComposerPanel.qml
    qml/History/HistoryEntryCard.qml
    qml/History/HistoryPanel.qml
    qml/History/ImageViewerDialog.qml
    qml/History/TrashEntryDialog.qml
    qml/History/VideoAudioPlayer.qml
    qml/Inspector/InspectorPanel.qml
    qml/Settings/InterfaceSection.qml
    qml/Settings/ModelsSection.qml
    qml/Settings/ProvidersSection.qml
    qml/Settings/RequestParamsSection.qml
    qml/Settings/SettingsSectionNav.qml
    qml/Settings/SettingsWindow.qml
    qml/Workspace/CreateProjectDialog.qml
    qml/Workspace/NamePromptDialog.qml
    qml/Workspace/TrashConfirmDialog.qml
    qml/Workspace/WorkspacePanel.qml
)

foreach(_qml IN LISTS GLADMEDIAGEN_QML_FILES)
    file(RELATIVE_PATH _alias "${CMAKE_CURRENT_SOURCE_DIR}/qml" "${CMAKE_CURRENT_SOURCE_DIR}/${_qml}")
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/${_qml}"
        PROPERTIES QT_RESOURCE_ALIAS "${_alias}")
endforeach()

set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/qml/Theme.qml"
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(gladmediagen
    URI GladMediaGen
    VERSION 1.0
    QML_FILES ${GLADMEDIAGEN_QML_FILES}
)

option(GLADMEDIAGEN_MACOS_APP_BUNDLE "Build macOS .app bundle" OFF)

target_link_libraries(gladmediagen PRIVATE
    gladmediagen_composition
    gladmediagen_presentation
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::QuickDialogs2
    Qt6::QuickEffects
    Qt6::Multimedia
    Qt6::Svg
)

if(APPLE AND GLADMEDIAGEN_MACOS_APP_BUNDLE)
    set_target_properties(gladmediagen PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME "GladMediaGen"
        MACOSX_BUNDLE_BUNDLE_NAME "GladMediaGen"
        MACOSX_BUNDLE_GUI_IDENTIFIER "org.gladmediagen.app"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    )
elseif(WIN32)
    set_target_properties(gladmediagen PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
endif()
