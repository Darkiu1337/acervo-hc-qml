cmake_minimum_required(VERSION 3.24)
project(acervo-hc VERSION 2.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Quick
    QuickControls2
    QuickLayouts
    Network
    Concurrent
    Svg
)
find_package(Qt6 COMPONENTS Test QUIET)
find_package(PkgConfig REQUIRED)

pkg_check_modules(SQLITE3 REQUIRED IMPORTED_TARGET sqlite3)
pkg_check_modules(LIBARCHIVE REQUIRED IMPORTED_TARGET libarchive)
pkg_check_modules(ZLIB REQUIRED IMPORTED_TARGET zlib)

qt_standard_project_setup(REQUIRES 6.5)
if(COMMAND qt_policy)
    qt_policy(SET QTP0004 NEW)
endif()

option(ACERVO_BUILD_TESTS "Build Acervo H&C unit and smoke tests" ON)

set(ACERVO_OAUTH_CLIENT_ID "" CACHE STRING "Optional build-time Google OAuth Client ID")
set(ACERVO_OAUTH_CLIENT_SECRET "" CACHE STRING "Optional build-time Google OAuth Client Secret")

set(ACERVO_CORE_SOURCES
    src/core/AppPaths.h
    src/core/AppPaths.cpp
    src/core/Logger.h
    src/core/Logger.cpp
    src/core/SingleInstance.h
    src/core/SingleInstance.cpp
    src/core/OmarchyTheme.h
    src/core/OmarchyTheme.cpp
    src/core/SvgIconProvider.h
    src/core/SvgIconProvider.cpp
    src/core/I18n.h
    src/core/I18n.cpp
    src/core/DatabaseManager.h
    src/core/DatabaseManager.cpp
    src/core/SettingsManager.h
    src/core/SettingsManager.cpp
    src/core/SecurityManager.h
    src/core/SecurityManager.cpp

    src/models/GalleryTypes.h
    src/models/GalleryTypes.cpp
    src/models/GalleryListModel.h
    src/models/GalleryListModel.cpp
    src/models/DownloadListModel.h
    src/models/DownloadListModel.cpp
    src/models/ReaderPageModel.h
    src/models/ReaderPageModel.cpp

    src/network/CookieJar.h
    src/network/CookieJar.cpp
    src/network/NetworkClient.h
    src/network/NetworkClient.cpp
    src/network/EHParser.h
    src/network/EHParser.cpp
    src/network/EHClient.h
    src/network/EHClient.cpp
    src/network/XlecxParser.h
    src/network/XlecxParser.cpp
    src/network/XlecxClient.h
    src/network/XlecxClient.cpp
    src/network/NHentaiClient.h
    src/network/NHentaiClient.cpp
    src/network/ArchiveBotClient.h
    src/network/ArchiveBotClient.cpp
    src/network/GoogleSyncClient.h
    src/network/GoogleSyncClient.cpp

    src/services/GalleryIdentityMatcher.h
    src/services/GalleryIdentityMatcher.cpp
    src/services/AlreadyReadService.h
    src/services/AlreadyReadService.cpp
    src/services/ReadProgressService.h
    src/services/ReadProgressService.cpp
    src/services/WatchedProgressService.h
    src/services/WatchedProgressService.cpp
    src/services/HistoryService.h
    src/services/HistoryService.cpp
    src/services/LocalFavoriteService.h
    src/services/LocalFavoriteService.cpp
    src/services/QuickSearchService.h
    src/services/QuickSearchService.cpp
    src/services/BlockRuleService.h
    src/services/BlockRuleService.cpp
    src/services/TagTranslationService.h
    src/services/TagTranslationService.cpp
    src/services/DownloadService.h
    src/services/DownloadService.cpp
    src/services/ExternalViewerService.h
    src/services/ExternalViewerService.cpp
    src/services/NeuralUpscaleService.h
    src/services/NeuralUpscaleService.cpp
    src/services/GoogleSyncService.h
    src/services/GoogleSyncService.cpp

    src/reader/ImageCacheManager.h
    src/reader/ImageCacheManager.cpp
    src/reader/AcervoImageProvider.h
    src/reader/AcervoImageProvider.cpp
    src/reader/ReaderController.h
    src/reader/ReaderController.cpp

    src/controllers/AppController.h
    src/controllers/AppController.cpp
    src/controllers/BrowseController.h
    src/controllers/BrowseController.cpp
    src/controllers/DetailController.h
    src/controllers/DetailController.cpp
)

add_library(acervo_core STATIC ${ACERVO_CORE_SOURCES})
target_include_directories(acervo_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(acervo_core PUBLIC
    ACERVO_VERSION_STR="${PROJECT_VERSION}"
    ACERVO_OAUTH_CLIENT_ID="${ACERVO_OAUTH_CLIENT_ID}"
    ACERVO_OAUTH_CLIENT_SECRET="${ACERVO_OAUTH_CLIENT_SECRET}"
)
target_link_libraries(acervo_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::QuickLayouts
    Qt6::Network
    Qt6::Concurrent
    Qt6::Svg
    PkgConfig::SQLITE3
    PkgConfig::LIBARCHIVE
    PkgConfig::ZLIB
)

set_source_files_properties(qml/theme/Theme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

qt_add_qml_module(acervo_qml
    STATIC
    URI AcervoHC
    VERSION 2.0
    RESOURCE_PREFIX /
    QML_FILES
        qml/Main.qml
        qml/theme/Theme.qml
        qml/components/ui/AppIcon.qml
        qml/components/ui/AppButton.qml
        qml/components/ui/AppInput.qml
        qml/components/ui/AppToggle.qml
        qml/components/ui/AppChip.qml
        qml/components/ui/AppSelect.qml
        qml/components/ui/AppSpinBox.qml
        qml/components/ui/AppSlider.qml
        qml/components/ui/AppScrollBar.qml
        qml/components/NavRail.qml
        qml/components/TopBar.qml
        qml/components/GalleryCardGrid.qml
        qml/components/GalleryCardList.qml
        qml/components/GalleryGridView.qml
        qml/components/TagChip.qml
        qml/components/TagAutocompletePopup.qml
        qml/components/RatingStars.qml
        qml/components/DialogShell.qml
        qml/components/SearchFilterDialog.qml
        qml/components/XlecxFilterDialog.qml
        qml/components/FavoriteDialog.qml
        qml/components/ArchiveTorrentDialog.qml
        qml/components/AccountDialog.qml
        qml/components/ContextMenuPopup.qml
        qml/components/ToastHost.qml
        qml/views/BrowseView.qml
        qml/views/SearchView.qml
        qml/views/XlecxView.qml
        qml/views/NHentaiView.qml
        qml/views/DownloadView.qml
        qml/views/HistoryView.qml
        qml/views/AlreadyReadView.qml
        qml/views/WatchedProgressView.qml
        qml/views/DetailPanel.qml
        qml/views/ReaderView.qml
        qml/views/ReaderSettingsDrawer.qml
        qml/views/SettingsView.qml
        qml/views/LockOverlay.qml
    RESOURCES
        assets/icon/acervo-hc_512.png
        assets/icon/acervo-hc.png
        assets/icon/xlecx.svg
        assets/icon/nhentai.svg
        built_in_blocked_user.json
)
target_link_libraries(acervo_qml PUBLIC acervo_core)

qt_add_executable(acervo-hc
    src/main.cpp
)
target_link_libraries(acervo-hc PRIVATE acervo_qml acervo_qmlplugin)

install(TARGETS acervo-hc RUNTIME DESTINATION bin)
install(FILES packaging/app.acervo.hc.desktop DESTINATION share/applications)
install(FILES assets/icon/acervo-hc_512.png DESTINATION share/icons/hicolor/512x512/apps RENAME app.acervo.hc.png)

if(ACERVO_BUILD_TESTS AND Qt6Test_FOUND)
    enable_testing()
    add_executable(acervo_tests
        tests/test_main.cpp
    )
    target_link_libraries(acervo_tests PRIVATE acervo_core Qt6::Test)
    add_test(NAME acervo_unit_tests COMMAND acervo_tests)
    set_tests_properties(acervo_unit_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(acervo_qml_smoke_test
        tests/test_qml_smoke.cpp
    )
    target_link_libraries(acervo_qml_smoke_test PRIVATE acervo_qml acervo_qmlplugin Qt6::Test)
    add_test(NAME acervo_qml_smoke_test COMMAND acervo_qml_smoke_test)
    set_tests_properties(acervo_qml_smoke_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
