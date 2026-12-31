cmake_minimum_required(VERSION 3.21)

project(Tonal VERSION 0.29.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Qt 6.8 LTS ou mais novo (usamos Shape.CurveRenderer e loadFromModule)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Sql Qml Quick QuickControls2 LinguistTools)

qt_standard_project_setup(REQUIRES 6.8)

include(cmake/AudioDependencies.cmake)

add_library(tonal_companion STATIC src/lyrics/LyricsJson.hpp src/lyrics/LyricsEngine.hpp src/lyrics/LyricsEngine.cpp src/lyrics/LyricsTranslation.cpp src/lyrics/LyricsService.h src/lyrics/LyricsService.cpp src/TokenStore.h src/TokenStore.cpp src/playback/DiscoveryLyrics.hpp src/playback/DiscoveryLyrics.cpp src/LyricsProviders.h src/LyricsProviders.cpp src/companion/GenreNormalizer.hpp src/companion/GenreNormalizer.cpp src/companion/RepertoireReport.hpp src/companion/RepertoireReport.cpp src/companion/LocalStories.h src/companion/LocalStories.cpp src/companion/MusicCompanion.h src/companion/MusicCompanion.cpp src/companion/ArtistNotes.cpp src/companion/PersonalDatabase.h src/companion/PersonalDatabase.cpp src/insights/TinyMusicModel.cpp src/companion/PersonalInsights.cpp)
target_include_directories(tonal_companion PUBLIC src src/companion)
target_link_libraries(tonal_companion PUBLIC Qt6::Core Qt6::Network Qt6::Sql)
add_library(tonal_living STATIC src/visual/ChristmasFlight.hpp src/visual/ViradaItem.cpp src/visual/ViradaItem.h src/visual/Virada.hpp src/visual/LivingSceneEngine.hpp src/visual/LivingSceneEngine.cpp src/visual/LivingSceneController.h src/visual/LivingSceneController.cpp src/visual/LivingSceneItem.h src/visual/LivingSceneItem.cpp)
if(WIN32)
    target_link_libraries(tonal_living PRIVATE xaudio2)
endif()
target_include_directories(tonal_living PUBLIC src src/visual)
target_link_libraries(tonal_living PUBLIC Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick)
if(MSVC)
    target_compile_options(tonal_companion PRIVATE /utf-8 /W4)
    target_compile_options(tonal_living PRIVATE /utf-8 /W4)
endif()
# Núcleo portátil da sincronização no Google Drive (sem Qt; o Android usa o mesmo código pelo JNI).
add_library(tonal_sync_core STATIC src/sync/SyncMerge.cpp src/sync/SyncCodec.cpp src/sync/SyncBackup.cpp)
target_include_directories(tonal_sync_core PUBLIC src)
# Cliente OAuth "app para computador" do projeto tonal-hub. O JSON baixado do Google Cloud fica fora do
# Git (out/google-oauth/); sem ele o backup no Drive aparece como indisponível nesta compilação.
set(TONAL_GOOGLE_OAUTH_JSON "${CMAKE_CURRENT_SOURCE_DIR}/out/google-oauth/desktop-client.json" CACHE FILEPATH "Cliente OAuth do Google para o backup no Drive")
if(DEFINED ENV{TONAL_GOOGLE_OAUTH_JSON})
    set(TONAL_GOOGLE_OAUTH_JSON "$ENV{TONAL_GOOGLE_OAUTH_JSON}")
endif()
set(TONAL_GOOGLE_CLIENT_ID "")
set(TONAL_GOOGLE_CLIENT_SECRET "")
if(EXISTS "${TONAL_GOOGLE_OAUTH_JSON}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${TONAL_GOOGLE_OAUTH_JSON}")
    file(READ "${TONAL_GOOGLE_OAUTH_JSON}" tonal_google_oauth)
    string(JSON TONAL_GOOGLE_CLIENT_ID ERROR_VARIABLE tonal_google_error GET "${tonal_google_oauth}" installed client_id)
    string(JSON TONAL_GOOGLE_CLIENT_SECRET ERROR_VARIABLE tonal_google_error GET "${tonal_google_oauth}" installed client_secret)
    if(tonal_google_error)
        set(TONAL_GOOGLE_CLIENT_ID "")
        set(TONAL_GOOGLE_CLIENT_SECRET "")
    endif()
endif()
if(TONAL_GOOGLE_CLIENT_ID)
    message(STATUS "Backup no Google Drive: cliente OAuth configurado")
else()
    message(STATUS "Backup no Google Drive: sem cliente OAuth (recurso indisponível nesta compilação)")
endif()
configure_file(src/sync/GoogleOAuthConfig.h.in "${CMAKE_BINARY_DIR}/generated/GoogleOAuthConfig.h" @ONLY)
add_library(tonal_drive_sync STATIC src/sync/DriveSync.h src/sync/DriveSync.cpp)
target_include_directories(tonal_drive_sync PUBLIC src PRIVATE "${CMAKE_BINARY_DIR}/generated")
target_link_libraries(tonal_drive_sync PUBLIC tonal_sync_core tonal_companion Qt6::Core Qt6::Gui Qt6::Network)
if(MSVC)
    target_compile_options(tonal_sync_core PRIVATE /utf-8 /W4)
    target_compile_options(tonal_drive_sync PRIVATE /utf-8 /W4)
endif()
add_library(tonal_playlist_core STATIC src/playlist/TextPlaylistCore.cpp src/playlist/SearchSuggest.cpp src/playlist/PlaylistExport.cpp src/playlist/SearchLog.cpp src/playlist/PlaylistDetails.cpp src/playback/ListeningMixCore.cpp src/playback/PlaybackMemory.cpp src/queue/QueueSearch.cpp)
target_include_directories(tonal_playlist_core PUBLIC src)
# 0.29.0: log de sistema (Logs dev), núcleo compartilhado com o Android.
add_library(tonal_devlog STATIC src/diagnostics/DevNote.hpp src/diagnostics/DevLog.hpp src/diagnostics/DevLog.cpp src/diagnostics/DevLogController.h src/diagnostics/DevLogController.cpp)
target_include_directories(tonal_devlog PUBLIC src)
target_link_libraries(tonal_devlog PUBLIC Qt6::Core Qt6::Gui)
if(MSVC)
    target_compile_options(tonal_devlog PRIVATE /utf-8 /W4)
endif()
add_library(tonal_text_playlist STATIC src/playlist/TextPlaylistImport.hpp src/playlist/TextPlaylistImport.cpp src/playlist/PlaylistFiles.h src/playlist/PlaylistFiles.cpp)
target_link_libraries(tonal_text_playlist PUBLIC tonal_playlist_core tonal_companion Qt6::Gui)
if(MSVC)
    target_compile_options(tonal_playlist_core PRIVATE /utf-8 /W4)
    target_compile_options(tonal_text_playlist PRIVATE /utf-8 /W4)
endif()

set(TONAL_SOURCES
    src/main.cpp
    src/DesktopUpdate.h     src/DesktopUpdate.cpp
    src/App.h               src/App.cpp
    src/playback/ListeningMix.hpp src/playback/ListeningMix.cpp
    src/playback/PlaybackMemoryStore.h src/playback/PlaybackMemoryStore.cpp
    src/AuthManager.h       src/AuthManager.cpp
    src/TokenStore.h        src/TokenStore.cpp
    src/SpotifyApi.h        src/SpotifyApi.cpp
    src/LibrespotProcess.h  src/LibrespotProcess.cpp
    src/Player.h            src/Player.cpp
    src/jam/JamController.h src/jam/JamController.cpp
    src/jam/CatalogStats.h src/jam/CatalogStats.cpp
    src/queue/ArtistOrigins.h src/queue/ArtistOrigins.cpp src/queue/QueueSearchModel.h src/queue/QueueSearchModel.cpp
    src/MediaControls.h     src/MediaControls.cpp
    src/Lyrics.h            src/Lyrics.cpp
    src/SetlistFm.h         src/SetlistFm.cpp
    src/NetworkFactory.h    src/NetworkFactory.cpp
    src/ThemeCatalog.h      src/ThemeCatalog.cpp
    src/ThemeIcon.h         src/ThemeIcon.cpp
    src/GraphicsSafety.h
    src/diagnostics/DevLogEvents.h src/diagnostics/DevLogEvents.cpp
)

qt_add_executable(Tonal ${TONAL_SOURCES})
if(TONAL_ADVANCED_AUDIO)
    target_link_libraries(Tonal PRIVATE tonal_audio)
    target_compile_definitions(Tonal PRIVATE TONAL_ADVANCED_AUDIO=1)
    tonal_deploy_audio(Tonal)
endif()

# O registro gerado pelo qmltyperegistrar faz #include <App.h>: src/ precisa estar no include path.
target_include_directories(Tonal PRIVATE src)
target_link_libraries(Tonal PRIVATE tonal_devlog)

# Ícone e versão do executável. Fica fora do TONAL_SOURCES: o /W4 de lá iria para o rc.exe.
if(WIN32)
    target_link_libraries(Tonal PRIVATE ole32 shell32 uuid)
    target_sources(Tonal PRIVATE resources/tonal.rc)
    set_source_files_properties(resources/tonal.rc PROPERTIES COMPILE_DEFINITIONS
        "TONAL_VERSION_MAJOR=${PROJECT_VERSION_MAJOR};TONAL_VERSION_MINOR=${PROJECT_VERSION_MINOR};TONAL_VERSION_PATCH=${PROJECT_VERSION_PATCH}")
    # Ativação das classes do Windows Runtime (controle de mídia do Windows, em MediaControls.cpp).
    target_link_libraries(Tonal PRIVATE runtimeobject)
endif()

set_source_files_properties(qml/Theme.qml qml/Icons.qml qml/Nav.qml qml/Playlists.qml qml/Setlists.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(Tonal
    URI Tonal
    VERSION 1.0
    NO_IMPORT_SCAN
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/Icons.qml
        qml/Nav.qml
        qml/Playlists.qml
        qml/Setlists.qml
        qml/components/Icon.qml
        qml/components/IconButton.qml
        qml/components/PlayButton.qml
        qml/components/Cover.qml
        qml/components/MediaCard.qml
        qml/components/ShortcutTile.qml
        qml/components/TrackRow.qml
        qml/components/SeekBar.qml
        qml/components/ThemeDialog.qml
        qml/components/Chip.qml
        qml/components/SectionHeader.qml
        qml/components/Logo.qml
        qml/components/LikedArt.qml
        qml/components/ThinScrollBar.qml
        qml/components/HorizontalShelf.qml
        qml/components/PillButton.qml
        qml/components/ModalDialog.qml
        qml/components/DarkMenu.qml
        qml/components/DarkMenuItem.qml
        qml/panels/TopBar.qml
        qml/panels/AudioEffectsPanel.qml
        qml/panels/LibraryPanel.qml
        qml/panels/PlayerBar.qml
        qml/panels/RightPanel.qml
        qml/panels/DevicePopup.qml
        qml/pages/LoginPage.qml
        qml/pages/HomePage.qml
        qml/pages/SearchPage.qml
        qml/pages/CollectionPage.qml
        qml/pages/ArtistPage.qml
        qml/pages/LyricsPage.qml
        qml/pages/SetlistsPage.qml
        qml/pages/TextPlaylistDialog.qml
        qml/pages/PlaylistExportDialog.qml
)

target_link_libraries(Tonal PRIVATE
    Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2
)

# Separate native programs share the public-source catalog, never Spotify tokens.
add_library(tonal_indie_catalog STATIC
    src/indie/CatalogService.h src/indie/CatalogService.cpp
    src/TokenStore.cpp)
add_library(tonal_hub_launcher STATIC src/indie/HubController.h src/indie/HubController.cpp)
target_include_directories(tonal_hub_launcher PUBLIC src src/indie)
target_link_libraries(tonal_hub_launcher PUBLIC Qt6::Core Qt6::Gui Qt6::Network)
target_include_directories(tonal_indie_catalog PUBLIC src src/indie)
target_link_libraries(tonal_indie_catalog PUBLIC Qt6::Core Qt6::Gui Qt6::Network)
if(MSVC)
    target_compile_options(tonal_indie_catalog PRIVATE /utf-8 /W4)
    target_compile_options(tonal_hub_launcher PRIVATE /utf-8 /W4)
endif()
target_link_libraries(Tonal PRIVATE tonal_indie_catalog tonal_hub_launcher)
target_link_libraries(Tonal PRIVATE tonal_companion tonal_living tonal_drive_sync)
target_link_libraries(Tonal PRIVATE tonal_text_playlist)
# Pre-rendered by packaging/generate-christmas-assets.py and generate-living-assets.py.
file(GLOB TONAL_SEASONAL_ASSETS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS resources/seasonal/*.webp resources/seasonal/santa-clips.json)
file(GLOB TONAL_LIVING_ASSETS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS resources/living/*.webp resources/living/manifest.json)
qt_add_resources(Tonal "themes" PREFIX "/themes" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES resources/themes.json)
# Nome próprio: IndieTonal também gera um recurso "themes" e o .qrc gerado é compartilhado.
qt_add_resources(Tonal "theme_icons" PREFIX "/themes" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES android/app/src/main/res/raw/natal.wav android/app/src/main/res/raw/virada.wav resources/theme-icons/natal.png resources/theme-icons/virada.png resources/theme-icons/virada_frame.png resources/theme-icons/virada_clock.png resources/theme-icons/virada_comet.png)
qt_add_resources(Tonal "companion_ui" PREFIX "/companion" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES qml/companion/DriveSyncDialog.qml qml/companion/BackupActions.qml qml/companion/WindowTitleBar.qml qml/companion/WindowMemory.qml qml/companion/EmberRing.qml qml/companion/ChristmasRing.qml qml/companion/TransportGlyph.qml qml/companion/BloodSurface.qml qml/companion/ChristmasSurface.qml qml/companion/ChristmasGarland.qml qml/companion/ChristmasGarlandData.js qml/companion/ChristmasSanta.qml ${TONAL_SEASONAL_ASSETS} ${TONAL_LIVING_ASSETS} qml/companion/LivingSceneOverlay.qml qml/companion/GraphicsSettingsDialog.qml qml/companion/LyricSourcesDialog.qml qml/companion/DevLogDialog.qml qml/companion/CoverEffects.qml qml/companion/JamDialog.qml qml/companion/JamToast.qml qml/companion/TransitionsDialog.qml qml/companion/GraphicsNotice.qml qml/companion/SongShareDialog.qml qml/companion/Virada.qml qml/companion/MusicPanel.qml qml/companion/QueueEditor.qml qml/companion/ActionIcon.qml qml/companion/LyricBackdrop.qml qml/companion/StyledVerse.qml qml/companion/LyricStyleDialog.qml qml/companion/LyricColors.js qml/companion/LyricsFullscreen.qml qml/companion/LyricModeSelector.qml qml/companion/LyricView.js qml/companion/StatisticsDetail.qml qml/companion/ClimateDetail.qml qml/companion/StoryCard.qml resources/music-rules.json resources/lyrics/aliases.json)
foreach(program TonalHub IndieTonal)
    if(program STREQUAL "TonalHub")
        qt_add_executable(${program} src/indie/hub_main.cpp src/ThemeIcon.h src/ThemeIcon.cpp src/GraphicsSafety.h src/WindowFrame.h)
        target_link_libraries(${program} PRIVATE tonal_hub_launcher Qt6::Qml Qt6::Quick Qt6::QuickControls2)
        qt_add_resources(${program} "graphics_notice" PREFIX "/companion" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES qml/companion/GraphicsNotice.qml qml/companion/WindowTitleBar.qml qml/companion/WindowMemory.qml)
    else()
        qt_add_executable(${program} src/indie/main.cpp src/playback/PlaybackMemoryStore.h src/playback/PlaybackMemoryStore.cpp src/ThemeCatalog.h src/ThemeCatalog.cpp src/ThemeIcon.h src/ThemeIcon.cpp src/GraphicsSafety.h)
        qt_add_resources(${program} "themes" PREFIX "/themes" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES resources/themes.json)
        # Nome diferente do "theme_icons" do Tonalify: o .qrc gerado é compartilhado por nome.
        qt_add_resources(${program} "indie_theme_icons" PREFIX "/themes" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES android/app/src/main/res/raw/natal.wav android/app/src/main/res/raw/virada.wav resources/theme-icons/natal.png resources/theme-icons/virada.png resources/theme-icons/virada_frame.png resources/theme-icons/virada_clock.png resources/theme-icons/virada_comet.png)
        target_link_libraries(${program} PRIVATE tonal_indie_catalog tonal_hub_launcher tonal_audio tonal_companion tonal_playlist_core tonal_living tonal_drive_sync tonal_devlog Qt6::Qml Qt6::Quick Qt6::QuickControls2)
        qt_add_resources(${program} "companion_ui" PREFIX "/companion" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES qml/companion/DriveSyncDialog.qml qml/companion/BackupActions.qml qml/companion/WindowTitleBar.qml qml/companion/WindowMemory.qml qml/companion/EmberRing.qml qml/companion/ChristmasRing.qml qml/companion/TransportGlyph.qml qml/companion/BloodSurface.qml qml/companion/ChristmasSurface.qml qml/companion/ChristmasGarland.qml qml/companion/ChristmasGarlandData.js qml/companion/ChristmasSanta.qml ${TONAL_SEASONAL_ASSETS} ${TONAL_LIVING_ASSETS} qml/companion/LivingSceneOverlay.qml qml/companion/GraphicsSettingsDialog.qml qml/companion/LyricSourcesDialog.qml qml/companion/DevLogDialog.qml qml/companion/CoverEffects.qml qml/companion/JamDialog.qml qml/companion/JamToast.qml qml/companion/TransitionsDialog.qml qml/companion/GraphicsNotice.qml qml/companion/SongShareDialog.qml qml/companion/Virada.qml qml/companion/MusicPanel.qml qml/companion/QueueEditor.qml qml/companion/ActionIcon.qml qml/companion/LyricBackdrop.qml qml/companion/StyledVerse.qml qml/companion/LyricStyleDialog.qml qml/companion/LyricColors.js qml/companion/LyricsFullscreen.qml qml/companion/LyricModeSelector.qml qml/companion/LyricView.js qml/companion/StatisticsDetail.qml qml/companion/ClimateDetail.qml qml/companion/StoryCard.qml resources/music-rules.json resources/lyrics/aliases.json)
        tonal_deploy_audio(${program})
    endif()
    target_sources(${program} PRIVATE src/DesktopUpdate.cpp src/DesktopUpdate.h)
    target_compile_definitions(${program} PRIVATE PROJECT_VERSION_STRING="${PROJECT_VERSION}")
    qt_add_resources(${program} "indie_ui" PREFIX "/indie" BASE "${CMAKE_CURRENT_SOURCE_DIR}/qml/indie" FILES qml/indie/IndieMain.qml qml/indie/HubMain.qml qml/indie/AboutUpdate.qml)
    set_target_properties(${program} PROPERTIES WIN32_EXECUTABLE TRUE)
    if(WIN32)
        target_sources(${program} PRIVATE resources/hub.rc)
        # Atalhos com o ícone do tema (src/ThemeIcon.cpp: IShellLink e SHChangeNotify).
        target_link_libraries(${program} PRIVATE ole32 shell32 uuid)
    endif()
    # Dynamic Qt plugins are deployed by windeployqt. Avoid scanning the huge
    # dependency/build cache under the repository root during configuration.
    set_target_properties(${program} PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
    if(MSVC)
        target_compile_options(${program} PRIVATE /utf-8)
    endif()
endforeach()

target_compile_definitions(Tonal PRIVATE PROJECT_VERSION_STRING="${PROJECT_VERSION}")

set_target_properties(Tonal PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)

if(MSVC)
    target_compile_options(Tonal PRIVATE /permissive- /utf-8)
    # /W4 só no código escrito à mão. O C++ que o qmlcachegen gera a partir do QML instancia
    # templates do Qt (qjsengine.h, qvariant.h) que disparam C4702 no MSVC, fora do nosso controle.
    set_source_files_properties(${TONAL_SOURCES} PROPERTIES COMPILE_OPTIONS /W4)
endif()

# No Windows, copia as DLLs do Qt para a pasta do executável depois de compilar,
# para dar F5 no Visual Studio sem configurar PATH.
option(TONAL_AUTO_DEPLOY "Rodar windeployqt depois do build" ON)
if(WIN32 AND TONAL_AUTO_DEPLOY)
    if(TARGET Qt6::windeployqt)
        set(TONAL_WINDEPLOYQT "$<TARGET_FILE:Qt6::windeployqt>")
    else()
        find_program(TONAL_WINDEPLOYQT_EXE windeployqt
            HINTS "${QT6_INSTALL_PREFIX}/bin" "$ENV{QTDIR}/bin")
        set(TONAL_WINDEPLOYQT "${TONAL_WINDEPLOYQT_EXE}")
    endif()
    if(TONAL_WINDEPLOYQT)
        add_custom_command(TARGET Tonal POST_BUILD
            COMMAND "${TONAL_WINDEPLOYQT}"
                --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/qml"
                --no-translations
                --no-system-d3d-compiler
                --no-opengl-sw
                "$<TARGET_FILE:Tonal>"
            COMMENT "windeployqt: copiando DLLs do Qt"
            VERBATIM)
    else()
        message(WARNING "windeployqt não encontrado: rode-o manualmente para copiar as DLLs do Qt.")
    endif()
endif()

# Interface em inglês: os textos do código (qsTr/tr) são em português. "cmake --build ... --target
# update_translations" extrai os textos novos para i18n/tonal_en.ts (traduza os que ficarem "unfinished"); o
# build compila o .ts e embute em :/i18n/tonal_en.qm.
qt_add_translations(Tonal
    SOURCE_TARGETS Tonal tonal_audio
    TS_FILES i18n/tonal_en.ts
    RESOURCE_PREFIX /i18n
    NO_GENERATE_PLURALS_TS_FILE
    LUPDATE_OPTIONS -no-obsolete -locations none -source-language pt_BR -target-language en
)

include(GNUInstallDirs)
include(CTest)
get_target_property(TONAL_QT_CORE_PATH Qt6::Core IMPORTED_LOCATION_RELEASE)
get_filename_component(TONAL_QT_BIN "${TONAL_QT_CORE_PATH}" DIRECTORY)
get_filename_component(TONAL_QT_ROOT "${TONAL_QT_BIN}/.." ABSOLUTE)
if(BUILD_TESTING)
    add_executable(TonalMixChecks tests/mix/CoreChecks.cpp)
    target_link_libraries(TonalMixChecks PRIVATE tonal_playlist_core)
    add_test(NAME listening_mix_core COMMAND TonalMixChecks)
    add_executable(TonalTransitionChecks tests/playback/TransitionChecks.cpp src/playback/TransitionMixer.cpp)
    target_include_directories(TonalTransitionChecks PRIVATE src)
    if(MSVC)
        target_compile_options(TonalTransitionChecks PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME transition_mixer COMMAND TonalTransitionChecks)
    add_executable(TonalGraphicsSafetyTests tests/themes/graphics_safety.cpp src/GraphicsSafety.h)
    target_include_directories(TonalGraphicsSafetyTests PRIVATE src)
    target_link_libraries(TonalGraphicsSafetyTests PRIVATE Qt6::Qml Qt6::Quick)
    if(MSVC)
        target_compile_options(TonalGraphicsSafetyTests PRIVATE /utf-8)
    endif()
    add_test(NAME graphics_safety COMMAND TonalGraphicsSafetyTests)
    qt_add_executable(TonalSeasonalResources tests/themes/seasonal_resources.cpp)
    # Resource-only check: scanning the repository also walks local tool/build caches.
    set_target_properties(TonalSeasonalResources PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
    qt_add_resources(TonalSeasonalResources "seasonal_check" PREFIX "/companion" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${TONAL_SEASONAL_ASSETS})
    target_link_libraries(TonalSeasonalResources PRIVATE Qt6::Qml Qt6::Quick)
    add_test(NAME seasonal_resources COMMAND TonalSeasonalResources)
    add_test(NAME theme_icon_resource COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:Tonal> -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/themes/check_icon_resource.cmake)
    set_tests_properties(seasonal_resources PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_PLUGIN_PATH=${TONAL_QT_ROOT}/plugins;QML_IMPORT_PATH=${TONAL_QT_ROOT}/qml;QT_QPA_FONTDIR=$ENV{WINDIR}/Fonts;QT_FORCE_STDERR_LOGGING=1")
    add_executable(TonalTextPlaylistTests tests/playlist/ImportChecks.cpp)
    target_link_libraries(TonalTextPlaylistTests PRIVATE tonal_text_playlist)
    if(MSVC)
        target_compile_options(TonalTextPlaylistTests PRIVATE /utf-8)
    endif()
    add_test(NAME text_playlist_import COMMAND TonalTextPlaylistTests)
    add_executable(TonalPlaylistExportChecks tests/playlist/ExportChecks.cpp)
    target_link_libraries(TonalPlaylistExportChecks PRIVATE tonal_playlist_core)
    if(MSVC)
        target_compile_options(TonalPlaylistExportChecks PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME playlist_export_queue_limit COMMAND TonalPlaylistExportChecks)
    # 0.22.0: pesquisa instantânea na fila (núcleo compartilhado com o Android).
    add_executable(TonalQueueSearchChecks tests/queue/QueueSearchChecks.cpp)
    target_link_libraries(TonalQueueSearchChecks PRIVATE tonal_playlist_core)
    if(MSVC)
        target_compile_options(TonalQueueSearchChecks PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME queue_search COMMAND TonalQueueSearchChecks)
    # 0.23.0: memória de reprodução (faixa, posição, contexto e fila; núcleo compartilhado com o Android).
    add_executable(TonalPlaybackMemoryChecks tests/playback/PlaybackMemoryChecks.cpp)
    target_link_libraries(TonalPlaybackMemoryChecks PRIVATE tonal_playlist_core)
    if(MSVC)
        target_compile_options(TonalPlaybackMemoryChecks PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME playback_memory COMMAND TonalPlaybackMemoryChecks)
    # 0.29.0: log de sistema (formato, limpeza de dados pessoais, arquivo e vigia de travamento).
    add_executable(TonalDevLogChecks tests/diagnostics/DevLogChecks.cpp)
    target_link_libraries(TonalDevLogChecks PRIVATE tonal_devlog)
    if(MSVC)
        target_compile_options(TonalDevLogChecks PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME dev_log COMMAND TonalDevLogChecks)
    set_tests_properties(dev_log PROPERTIES TIMEOUT 60)
    # 0.22.1: origem dos artistas em lote (respostas simuladas do MusicBrainz).
    qt_add_executable(TonalArtistOriginsChecks tests/queue/ArtistOriginsChecks.cpp src/queue/ArtistOrigins.h src/queue/ArtistOrigins.cpp)
    set_target_properties(TonalArtistOriginsChecks PROPERTIES WIN32_EXECUTABLE OFF)
    target_include_directories(TonalArtistOriginsChecks PRIVATE src)
    target_link_libraries(TonalArtistOriginsChecks PRIVATE Qt6::Core tonal_playlist_core tonal_companion)
    if(MSVC)
        target_compile_options(TonalArtistOriginsChecks PRIVATE /utf-8)
    endif()
    add_test(NAME artist_origins COMMAND TonalArtistOriginsChecks)
    foreach(sync_check SyncMergeChecks SyncCodecChecks SyncBackupChecks)
        add_executable(Tonal${sync_check} tests/sync/${sync_check}.cpp)
        target_link_libraries(Tonal${sync_check} PRIVATE tonal_sync_core)
        if(MSVC)
            target_compile_options(Tonal${sync_check} PRIVATE /utf-8 /W4)
        endif()
    endforeach()
    add_test(NAME sync_merge COMMAND TonalSyncMergeChecks)
    add_test(NAME sync_codec COMMAND TonalSyncCodecChecks)
    add_test(NAME sync_backup COMMAND TonalSyncBackupChecks)
    add_executable(TonalDriveSyncChecks tests/sync/DriveSyncChecks.cpp)
    target_link_libraries(TonalDriveSyncChecks PRIVATE tonal_drive_sync tonal_indie_catalog)
    qt_add_resources(TonalDriveSyncChecks "companion_rules" PREFIX "/companion" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES resources/music-rules.json)
    if(MSVC)
        target_compile_options(TonalDriveSyncChecks PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME drive_sync_cycle COMMAND TonalDriveSyncChecks)
    set_tests_properties(drive_sync_cycle PROPERTIES TIMEOUT 120)
    add_executable(TonalCompanionTests tests/companion/CompanionTests.cpp)
    target_link_libraries(TonalCompanionTests PRIVATE tonal_companion)
    qt_add_resources(TonalCompanionTests "companion_rules" PREFIX "/companion" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES resources/music-rules.json resources/lyrics/aliases.json)
    if(MSVC)
        target_compile_options(TonalCompanionTests PRIVATE /utf-8)
    endif()
    add_test(NAME companion_unit COMMAND TonalCompanionTests)
    add_executable(TonalLibraryV4Checks tests/companion/LibraryV4Checks.cpp)
    target_link_libraries(TonalLibraryV4Checks PRIVATE tonal_companion)
    if(MSVC)
        target_compile_options(TonalLibraryV4Checks PRIVATE /utf-8)
    endif()
    add_test(NAME library_v4 COMMAND TonalLibraryV4Checks)
    add_executable(TonalLivingDataChecks tests/companion/LivingDataChecks.cpp src/companion/GenreNormalizer.cpp src/companion/RepertoireReport.cpp)
    target_include_directories(TonalLivingDataChecks PRIVATE src)
    if(MSVC)
        target_compile_options(TonalLivingDataChecks PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME living_data COMMAND TonalLivingDataChecks)
    add_executable(TonalLivingSceneChecks tests/visual/LivingSceneChecks.cpp src/visual/LivingSceneEngine.cpp)
    target_include_directories(TonalLivingSceneChecks PRIVATE src)
    if(MSVC)
        target_compile_options(TonalLivingSceneChecks PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME living_scene COMMAND TonalLivingSceneChecks)
    add_executable(TonalLyricsProvidersChecks tests/lyrics/LyricsProvidersChecks.cpp)
    target_link_libraries(TonalLyricsProvidersChecks PRIVATE tonal_companion)
    qt_add_resources(TonalLyricsProvidersChecks "lyrics_providers_rules" PREFIX "/companion" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES resources/music-rules.json)
    if(MSVC)
        target_compile_options(TonalLyricsProvidersChecks PRIVATE /utf-8)
    endif()
    add_test(NAME lyrics_providers COMMAND TonalLyricsProvidersChecks)
    add_executable(TonalLyricsEngineChecks tests/lyrics/LyricsEngineChecks.cpp src/lyrics/LyricsEngine.cpp src/lyrics/LyricsTranslation.cpp)
    target_include_directories(TonalLyricsEngineChecks PRIVATE src)
    if(MSVC)
        target_compile_options(TonalLyricsEngineChecks PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME lyrics_engine COMMAND TonalLyricsEngineChecks)

    add_test(NAME companion_ui_smoke COMMAND IndieTonal --smoke-test --panel music)
    add_executable(TonalIndieTests tests/indie/CatalogTests.cpp)
    target_link_libraries(TonalIndieTests PRIVATE tonal_indie_catalog tonal_audio)
    if(MSVC)
        target_compile_options(TonalIndieTests PRIVATE /utf-8)
    endif()
    add_test(NAME indie_catalog_unit COMMAND TonalIndieTests)
    add_test(NAME indie_ui_smoke COMMAND IndieTonal --smoke-test)
    add_test(NAME hub_ui_smoke COMMAND TonalHub --smoke-test)
    set_tests_properties(companion_ui_smoke indie_ui_smoke hub_ui_smoke PROPERTIES TIMEOUT 20 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;ALSOFT_DRIVERS=null;QT_PLUGIN_PATH=${TONAL_QT_ROOT}/plugins;QML_IMPORT_PATH=${TONAL_QT_ROOT}/qml;QT_QPA_FONTDIR=$ENV{WINDIR}/Fonts;QT_FORCE_STDERR_LOGGING=1")
endif()
if(BUILD_TESTING AND TONAL_ADVANCED_AUDIO)
    add_executable(TonalSpotifyRecoveryTests tests/spotify/RecoveryTests.cpp
        src/DesktopUpdate.cpp src/DesktopUpdate.h src/LibrespotProcess.cpp src/Player.cpp src/SpotifyApi.cpp src/AuthManager.cpp src/playback/ListeningMix.cpp src/playback/ListeningMix.hpp src/playback/PlaybackMemoryStore.h src/playback/PlaybackMemoryStore.cpp)
    target_include_directories(TonalSpotifyRecoveryTests PRIVATE src)
    target_link_libraries(TonalSpotifyRecoveryTests PRIVATE tonal_audio tonal_indie_catalog tonal_companion tonal_playlist_core tonal_text_playlist Qt6::Qml)
    qt_add_resources(TonalSpotifyRecoveryTests "mix_rules" PREFIX "/companion" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES resources/music-rules.json)
    qt_add_resources(TonalSpotifyRecoveryTests "retry_durations" PREFIX "/spotify-test" BASE "${CMAKE_CURRENT_SOURCE_DIR}/tests/spotify" FILES tests/spotify/retry-durations.tsv)
    if(MSVC)
        target_compile_options(TonalSpotifyRecoveryTests PRIVATE /utf-8 /W4)
    endif()
    tonal_deploy_audio(TonalSpotifyRecoveryTests)
    add_test(NAME spotify_recovery COMMAND TonalSpotifyRecoveryTests --local-only --report "${CMAKE_SOURCE_DIR}/out/research/spotify-recovery-tests.json")
    set_tests_properties(spotify_recovery PROPERTIES TIMEOUT 120 ENVIRONMENT "ALSOFT_DRIVERS=null")
    add_library(tonal_iamf_fallback_compile OBJECT src/audio/IamfDecoderAdapter.cpp)
    target_link_libraries(tonal_iamf_fallback_compile PRIVATE Qt6::Core)
    if(MSVC)
        target_compile_options(tonal_iamf_fallback_compile PRIVATE /utf-8)
    endif()
    add_executable(TonalAudioTests tests/audio/AudioTests.cpp)
    target_link_libraries(TonalAudioTests PRIVATE tonal_audio)
    if(MSVC)
        target_compile_options(TonalAudioTests PRIVATE /utf-8)
    endif()
    tonal_deploy_audio(TonalAudioTests)
    add_test(NAME audio_integration COMMAND TonalAudioTests "${CMAKE_SOURCE_DIR}/out/audio-fixtures")
    set_tests_properties(audio_integration PROPERTIES TIMEOUT 90)
    add_test(NAME audio_ui_smoke COMMAND Tonal --audio-smoke-test --local-only --audio-settings --local-file "${CMAKE_SOURCE_DIR}/out/audio-fixtures/stereo-ui-48000.wav")
    get_target_property(TONAL_QT_CORE_PATH Qt6::Core IMPORTED_LOCATION_RELEASE)
    get_filename_component(TONAL_QT_BIN "${TONAL_QT_CORE_PATH}" DIRECTORY)
    get_filename_component(TONAL_QT_ROOT "${TONAL_QT_BIN}/.." ABSOLUTE)
    set_tests_properties(audio_ui_smoke PROPERTIES TIMEOUT 20 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;ALSOFT_DRIVERS=null;QT_PLUGIN_PATH=${TONAL_QT_ROOT}/plugins;QT_QPA_FONTDIR=$ENV{WINDIR}/Fonts;QT_FORCE_STDERR_LOGGING=1")
endif()
install(TARGETS Tonal
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
