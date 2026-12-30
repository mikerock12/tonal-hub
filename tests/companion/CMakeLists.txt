cmake_minimum_required(VERSION 3.21)
project(TonalPersonalChecks LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Sql Qml)
qt_standard_project_setup(REQUIRES 6.8)
get_filename_component(ROOT "../.." ABSOLUTE)
qt_add_executable(TonalCompanionChecks CompanionTests.cpp
    "${ROOT}/src/LyricsProviders.cpp" "${ROOT}/src/lyrics/LyricsEngine.cpp" "${ROOT}/src/lyrics/LyricsTranslation.cpp" "${ROOT}/src/lyrics/LyricsService.cpp" "${ROOT}/src/TokenStore.cpp" "${ROOT}/src/companion/GenreNormalizer.cpp" "${ROOT}/src/companion/RepertoireReport.cpp"
    "${ROOT}/src/companion/LocalStories.h" "${ROOT}/src/companion/LocalStories.cpp" "${ROOT}/src/companion/MusicCompanion.h" "${ROOT}/src/companion/MusicCompanion.cpp" "${ROOT}/src/companion/ArtistNotes.cpp"
    "${ROOT}/src/companion/PersonalDatabase.h" "${ROOT}/src/companion/PersonalDatabase.cpp" "${ROOT}/src/companion/PersonalInsights.cpp" "${ROOT}/src/insights/TinyMusicModel.cpp")
target_include_directories(TonalCompanionChecks PRIVATE "${ROOT}/src")
target_link_libraries(TonalCompanionChecks PRIVATE Qt6::Core Qt6::Network Qt6::Sql)
# Compile transport reconciliation in CI without requiring the native audio SDK.
# Full linked PCM/process regressions run in the local top-level CTest build.
add_library(TonalPlayerCompileCheck OBJECT "${ROOT}/src/Player.cpp")
set_target_properties(TonalPlayerCompileCheck PROPERTIES AUTOMOC OFF)
target_include_directories(TonalPlayerCompileCheck PRIVATE "${ROOT}/src")
target_link_libraries(TonalPlayerCompileCheck PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml)
add_library(TonalJamCompileCheck OBJECT "${ROOT}/src/jam/JamController.cpp")
set_target_properties(TonalJamCompileCheck PROPERTIES AUTOMOC OFF)
target_include_directories(TonalJamCompileCheck PRIVATE "${ROOT}/src")
target_link_libraries(TonalJamCompileCheck PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml)
if(MSVC)
    target_compile_options(TonalCompanionChecks PRIVATE /utf-8)
    target_compile_options(TonalPlayerCompileCheck PRIVATE /utf-8)
    target_compile_options(TonalJamCompileCheck PRIVATE /utf-8)
endif()
qt_add_resources(TonalCompanionChecks "rules" PREFIX "/companion" BASE "${ROOT}" FILES "${ROOT}/resources/music-rules.json")
enable_testing()
add_test(NAME personal_library COMMAND TonalCompanionChecks)
add_executable(TonalTextPlaylistChecks ../playlist/ImportChecks.cpp
    "${ROOT}/src/playlist/TextPlaylistCore.cpp" "${ROOT}/src/playlist/SearchSuggest.cpp" "${ROOT}/src/playlist/TextPlaylistImport.cpp"
    "${ROOT}/src/playlist/TextPlaylistImport.hpp"
    "${ROOT}/src/playlist/PlaylistExport.cpp" "${ROOT}/src/playlist/SearchLog.cpp" "${ROOT}/src/playlist/PlaylistDetails.cpp" "${ROOT}/src/playlist/PlaylistFiles.h" "${ROOT}/src/playlist/PlaylistFiles.cpp"
    "${ROOT}/src/LyricsProviders.cpp" "${ROOT}/src/lyrics/LyricsEngine.cpp" "${ROOT}/src/lyrics/LyricsTranslation.cpp" "${ROOT}/src/lyrics/LyricsService.cpp" "${ROOT}/src/TokenStore.cpp" "${ROOT}/src/companion/GenreNormalizer.cpp" "${ROOT}/src/companion/RepertoireReport.cpp"
    "${ROOT}/src/companion/MusicCompanion.cpp" "${ROOT}/src/companion/ArtistNotes.cpp" "${ROOT}/src/companion/LocalStories.h" "${ROOT}/src/companion/LocalStories.cpp" "${ROOT}/src/companion/MusicCompanion.h"
    "${ROOT}/src/companion/PersonalDatabase.cpp" "${ROOT}/src/companion/PersonalInsights.cpp"
    "${ROOT}/src/insights/TinyMusicModel.cpp")
target_include_directories(TonalTextPlaylistChecks PRIVATE "${ROOT}/src")
target_link_libraries(TonalTextPlaylistChecks PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::Sql)
if(MSVC)
    target_compile_options(TonalTextPlaylistChecks PRIVATE /utf-8)
endif()
qt_add_resources(TonalTextPlaylistChecks "text_rules" PREFIX "/companion" BASE "${ROOT}" FILES "${ROOT}/resources/music-rules.json")
add_test(NAME text_playlist_import COMMAND TonalTextPlaylistChecks)
if(WIN32)
    add_executable(TonalPcmPipeChecks ../audio/PcmPipeChecks.cpp
        "${ROOT}/src/audio/NativePcmPipe.cpp")
    target_include_directories(TonalPcmPipeChecks PRIVATE "${ROOT}/src")
    add_test(NAME pcm_pipe_alignment COMMAND TonalPcmPipeChecks)
endif()

add_executable(TonalMixCoreChecks ../mix/CoreChecks.cpp "${ROOT}/src/playback/ListeningMixCore.cpp" "${ROOT}/src/playlist/TextPlaylistCore.cpp")
target_include_directories(TonalMixCoreChecks PRIVATE "${ROOT}/src")
if(MSVC)
 target_compile_options(TonalMixCoreChecks PRIVATE /utf-8)
endif()
add_test(NAME listening_mix_core COMMAND TonalMixCoreChecks)

add_executable(TonalPlaylistExportChecks ../playlist/ExportChecks.cpp "${ROOT}/src/playlist/PlaylistExport.cpp" "${ROOT}/src/playlist/SearchLog.cpp" "${ROOT}/src/playlist/PlaylistDetails.cpp" "${ROOT}/src/playlist/TextPlaylistCore.cpp")
target_include_directories(TonalPlaylistExportChecks PRIVATE "${ROOT}/src")
if(MSVC)
 target_compile_options(TonalPlaylistExportChecks PRIVATE /utf-8 /W4)
endif()
add_test(NAME playlist_export_queue_limit COMMAND TonalPlaylistExportChecks)

foreach(sync_check SyncMergeChecks SyncCodecChecks SyncBackupChecks)
 add_executable(Tonal${sync_check} ../sync/${sync_check}.cpp "${ROOT}/src/sync/SyncMerge.cpp" "${ROOT}/src/sync/SyncCodec.cpp" "${ROOT}/src/sync/SyncBackup.cpp")
 target_include_directories(Tonal${sync_check} PRIVATE "${ROOT}/src")
 if(MSVC)
  target_compile_options(Tonal${sync_check} PRIVATE /utf-8 /W4)
 endif()
endforeach()
add_test(NAME sync_merge COMMAND TonalSyncMergeChecks)
add_test(NAME sync_codec COMMAND TonalSyncCodecChecks)
add_test(NAME sync_backup COMMAND TonalSyncBackupChecks)

add_executable(TonalDiscoveryEnrichmentChecks ../mix/EnrichmentChecks.cpp
    "${ROOT}/src/playback/DiscoveryLyrics.cpp" "${ROOT}/src/insights/TinyMusicModel.cpp")
target_include_directories(TonalDiscoveryEnrichmentChecks PRIVATE "${ROOT}/src")
target_link_libraries(TonalDiscoveryEnrichmentChecks PRIVATE Qt6::Core Qt6::Network)
if(MSVC)
 target_compile_options(TonalDiscoveryEnrichmentChecks PRIVATE /utf-8)
endif()
add_test(NAME discovery_lyrics_enrichment COMMAND TonalDiscoveryEnrichmentChecks)

qt_add_executable(TonalThemeCatalogChecks ../themes/ThemeCatalogChecks.cpp
    "${ROOT}/src/ThemeCatalog.h" "${ROOT}/src/ThemeCatalog.cpp")
target_include_directories(TonalThemeCatalogChecks PRIVATE "${ROOT}/src")
target_link_libraries(TonalThemeCatalogChecks PRIVATE Qt6::Core Qt6::Qml)
if(MSVC)
 target_compile_options(TonalThemeCatalogChecks PRIVATE /utf-8)
endif()
qt_add_resources(TonalThemeCatalogChecks "themes" PREFIX "/themes" BASE "${ROOT}" FILES "${ROOT}/resources/themes.json")
add_test(NAME theme_catalog COMMAND TonalThemeCatalogChecks)

qt_add_executable(TonalHistoryChecks HistoryChecks.cpp
 "${ROOT}/src/LyricsProviders.cpp" "${ROOT}/src/lyrics/LyricsEngine.cpp" "${ROOT}/src/lyrics/LyricsTranslation.cpp" "${ROOT}/src/lyrics/LyricsService.cpp" "${ROOT}/src/TokenStore.cpp" "${ROOT}/src/companion/GenreNormalizer.cpp" "${ROOT}/src/companion/RepertoireReport.cpp"
 "${ROOT}/src/companion/MusicCompanion.h" "${ROOT}/src/companion/MusicCompanion.cpp"
 "${ROOT}/src/companion/LocalStories.h" "${ROOT}/src/companion/LocalStories.cpp"
 "${ROOT}/src/companion/PersonalDatabase.cpp" "${ROOT}/src/companion/PersonalInsights.cpp"
 "${ROOT}/src/companion/ArtistNotes.cpp" "${ROOT}/src/insights/TinyMusicModel.cpp")
target_include_directories(TonalHistoryChecks PRIVATE "${ROOT}/src")
target_link_libraries(TonalHistoryChecks PRIVATE Qt6::Core Qt6::Network Qt6::Sql)
if(MSVC)
 target_compile_options(TonalHistoryChecks PRIVATE /utf-8)
endif()
qt_add_resources(TonalHistoryChecks "history_rules" PREFIX "/companion" BASE "${ROOT}" FILES "${ROOT}/resources/music-rules.json")
add_test(NAME history_stories COMMAND TonalHistoryChecks)
add_executable(TonalLibraryV4Checks LibraryV4Checks.cpp
    "${ROOT}/src/LyricsProviders.cpp" "${ROOT}/src/lyrics/LyricsEngine.cpp" "${ROOT}/src/lyrics/LyricsTranslation.cpp" "${ROOT}/src/lyrics/LyricsService.cpp" "${ROOT}/src/TokenStore.cpp" "${ROOT}/src/companion/GenreNormalizer.cpp" "${ROOT}/src/companion/RepertoireReport.cpp"
    "${ROOT}/src/companion/MusicCompanion.cpp" "${ROOT}/src/companion/MusicCompanion.h"
    "${ROOT}/src/companion/ArtistNotes.cpp" "${ROOT}/src/companion/LocalStories.cpp"
    "${ROOT}/src/companion/LocalStories.h" "${ROOT}/src/companion/PersonalDatabase.cpp"
    "${ROOT}/src/companion/PersonalInsights.cpp" "${ROOT}/src/insights/TinyMusicModel.cpp")
target_include_directories(TonalLibraryV4Checks PRIVATE "${ROOT}/src")
target_link_libraries(TonalLibraryV4Checks PRIVATE Qt6::Core Qt6::Network Qt6::Sql)
if(MSVC)
    target_compile_options(TonalLibraryV4Checks PRIVATE /utf-8)
endif()
add_test(NAME library_v4 COMMAND TonalLibraryV4Checks)

add_executable(TonalLivingDataChecks LivingDataChecks.cpp
    "${ROOT}/src/companion/GenreNormalizer.cpp" "${ROOT}/src/companion/RepertoireReport.cpp")
target_include_directories(TonalLivingDataChecks PRIVATE "${ROOT}/src")
if(MSVC)
    target_compile_options(TonalLivingDataChecks PRIVATE /utf-8 /W4)
endif()
add_test(NAME living_data COMMAND TonalLivingDataChecks)

add_executable(TonalLivingSceneChecks ../visual/LivingSceneChecks.cpp
    "${ROOT}/src/visual/LivingSceneEngine.cpp")
target_include_directories(TonalLivingSceneChecks PRIVATE "${ROOT}/src")
if(MSVC)
    target_compile_options(TonalLivingSceneChecks PRIVATE /utf-8 /W4)
endif()
add_test(NAME living_scene COMMAND TonalLivingSceneChecks)

add_executable(TonalTransitionChecks ../playback/TransitionChecks.cpp
    "${ROOT}/src/playback/TransitionMixer.cpp")
target_include_directories(TonalTransitionChecks PRIVATE "${ROOT}/src")
if(MSVC)
    target_compile_options(TonalTransitionChecks PRIVATE /utf-8 /W4)
endif()
add_test(NAME transition_mixer COMMAND TonalTransitionChecks)

add_executable(TonalPlaybackMemoryChecks ../playback/PlaybackMemoryChecks.cpp
    "${ROOT}/src/playback/PlaybackMemory.cpp")
target_include_directories(TonalPlaybackMemoryChecks PRIVATE "${ROOT}/src")
if(MSVC)
    target_compile_options(TonalPlaybackMemoryChecks PRIVATE /utf-8 /W4)
endif()
add_test(NAME playback_memory COMMAND TonalPlaybackMemoryChecks)

qt_add_executable(TonalLyricsProvidersChecks ../lyrics/LyricsProvidersChecks.cpp
    "${ROOT}/src/LyricsProviders.cpp" "${ROOT}/src/lyrics/LyricsEngine.cpp" "${ROOT}/src/lyrics/LyricsTranslation.cpp" "${ROOT}/src/lyrics/LyricsService.cpp" "${ROOT}/src/TokenStore.cpp" "${ROOT}/src/companion/GenreNormalizer.cpp" "${ROOT}/src/companion/RepertoireReport.cpp"
    "${ROOT}/src/companion/MusicCompanion.h" "${ROOT}/src/companion/MusicCompanion.cpp"
    "${ROOT}/src/companion/ArtistNotes.cpp" "${ROOT}/src/companion/LocalStories.h" "${ROOT}/src/companion/LocalStories.cpp"
    "${ROOT}/src/companion/PersonalDatabase.cpp" "${ROOT}/src/companion/PersonalInsights.cpp"
    "${ROOT}/src/insights/TinyMusicModel.cpp")
target_include_directories(TonalLyricsProvidersChecks PRIVATE "${ROOT}/src")
target_link_libraries(TonalLyricsProvidersChecks PRIVATE Qt6::Core Qt6::Network Qt6::Sql)
if(MSVC)
    target_compile_options(TonalLyricsProvidersChecks PRIVATE /utf-8)
endif()
qt_add_resources(TonalLyricsProvidersChecks "lyrics_rules" PREFIX "/companion" BASE "${ROOT}" FILES "${ROOT}/resources/music-rules.json")
add_test(NAME lyrics_providers COMMAND TonalLyricsProvidersChecks)
if(WIN32 AND CMAKE_VERSION VERSION_GREATER_EQUAL "3.22")
    get_target_property(TONAL_CI_QT_CORE Qt6::Core IMPORTED_LOCATION_RELEASE)
    if(NOT TONAL_CI_QT_CORE)
        get_target_property(TONAL_CI_QT_CORE Qt6::Core IMPORTED_LOCATION_DEBUG)
    endif()
    if(TONAL_CI_QT_CORE)
        get_filename_component(TONAL_CI_QT_BIN "${TONAL_CI_QT_CORE}" DIRECTORY)
        get_filename_component(TONAL_CI_QT_ROOT "${TONAL_CI_QT_BIN}/.." ABSOLUTE)
        set_tests_properties(
            personal_library text_playlist_import discovery_lyrics_enrichment
            theme_catalog history_stories library_v4 lyrics_providers
            PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${TONAL_CI_QT_BIN}"
            ENVIRONMENT "QT_PLUGIN_PATH=${TONAL_CI_QT_ROOT}/plugins;QT_QPA_PLATFORM=offscreen"
        )
    endif()
endif()

add_executable(TonalLyricsEngineChecks ../lyrics/LyricsEngineChecks.cpp "${ROOT}/src/lyrics/LyricsEngine.cpp" "${ROOT}/src/lyrics/LyricsTranslation.cpp")
target_include_directories(TonalLyricsEngineChecks PRIVATE "${ROOT}/src")
if(MSVC)
    target_compile_options(TonalLyricsEngineChecks PRIVATE /utf-8 /W4)
endif()
add_test(NAME lyrics_engine COMMAND TonalLyricsEngineChecks)
