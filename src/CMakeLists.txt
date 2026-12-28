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

qt_add_library(gladmediagen_presentation STATIC
    presentation/AppShellViewModel.h
    presentation/AppShellViewModel.cpp
)
target_include_directories(gladmediagen_presentation PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gladmediagen_presentation PUBLIC gladmediagen_app Qt6::Core Qt6::Gui Qt6::Qml)

qt_add_executable(gladmediagen
    main.cpp
)

set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/qml/Main.qml"
    PROPERTIES QT_RESOURCE_ALIAS "Main.qml")

qt_add_qml_module(gladmediagen
    URI GladMediaGen
    VERSION 1.0
    QML_FILES qml/Main.qml
)

target_link_libraries(gladmediagen PRIVATE
    gladmediagen_presentation
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::QuickDialogs2
)
