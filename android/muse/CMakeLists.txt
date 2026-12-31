cmake_minimum_required(VERSION 3.21)
project(tonal_muse LANGUAGES CXX)
add_library(tonal_muse SHARED MuseJni.cpp TextPlaylistJni.cpp DevLogJni.cpp ../../src/diagnostics/DevLog.cpp LivingCoreJni.cpp ../../src/insights/TinyMusicModel.cpp ../../src/playlist/TextPlaylistCore.cpp ../../src/playlist/SearchSuggest.cpp ../../src/playlist/PlaylistExport.cpp ../../src/playlist/SearchLog.cpp ../../src/playlist/PlaylistDetails.cpp PlaylistJni.cpp QueueSearchJni.cpp ../../src/queue/QueueSearch.cpp ../../src/playback/ListeningMixCore.cpp PlaybackMemoryJni.cpp ../../src/playback/PlaybackMemory.cpp TransitionJni.cpp ../../src/playback/TransitionMixer.cpp ../../src/companion/GenreNormalizer.cpp ../../src/companion/RepertoireReport.cpp ../../src/visual/LivingSceneEngine.cpp SyncJni.cpp ../../src/sync/SyncMerge.cpp ../../src/sync/SyncCodec.cpp ../../src/sync/SyncBackup.cpp LyricsJni.cpp ../../src/lyrics/LyricsEngine.cpp ../../src/lyrics/LyricsTranslation.cpp)
target_compile_features(tonal_muse PRIVATE cxx_std_20)
target_include_directories(tonal_muse PRIVATE ../../src/insights ../../src)
target_compile_options(tonal_muse PRIVATE -O2 -fvisibility=hidden)
target_link_options(tonal_muse PRIVATE -Wl,-z,max-page-size=16384)
add_executable(tonal_playlist_core_checks ../../tests/playlist/CoreChecks.cpp ../../src/playlist/TextPlaylistCore.cpp ../../src/playlist/SearchSuggest.cpp)
target_include_directories(tonal_playlist_core_checks PRIVATE ../../src)
target_compile_features(tonal_playlist_core_checks PRIVATE cxx_std_20)

add_executable(tonal_mix_core_checks ../../tests/mix/CoreChecks.cpp ../../src/playback/ListeningMixCore.cpp ../../src/playlist/TextPlaylistCore.cpp)
target_include_directories(tonal_mix_core_checks PRIVATE ../../src)
target_compile_features(tonal_mix_core_checks PRIVATE cxx_std_20)

add_executable(tonal_transition_checks ../../tests/playback/TransitionChecks.cpp ../../src/playback/TransitionMixer.cpp)
target_include_directories(tonal_transition_checks PRIVATE ../../src)
target_compile_features(tonal_transition_checks PRIVATE cxx_std_20)

add_executable(tonal_playlist_export_checks ../../tests/playlist/ExportChecks.cpp ../../src/playlist/PlaylistExport.cpp ../../src/playlist/SearchLog.cpp ../../src/playlist/PlaylistDetails.cpp ../../src/playlist/TextPlaylistCore.cpp)
target_include_directories(tonal_playlist_export_checks PRIVATE ../../src)
target_compile_features(tonal_playlist_export_checks PRIVATE cxx_std_20)

add_executable(tonal_queue_search_checks ../../tests/queue/QueueSearchChecks.cpp ../../src/queue/QueueSearch.cpp)
target_include_directories(tonal_queue_search_checks PRIVATE ../../src)
target_compile_features(tonal_queue_search_checks PRIVATE cxx_std_20)

add_executable(tonal_playback_memory_checks ../../tests/playback/PlaybackMemoryChecks.cpp ../../src/playback/PlaybackMemory.cpp)
target_include_directories(tonal_playback_memory_checks PRIVATE ../../src)
target_compile_features(tonal_playback_memory_checks PRIVATE cxx_std_20)

add_executable(tonal_dev_log_checks ../../tests/diagnostics/DevLogChecks.cpp ../../src/diagnostics/DevLog.cpp)
target_include_directories(tonal_dev_log_checks PRIVATE ../../src)
target_compile_features(tonal_dev_log_checks PRIVATE cxx_std_20)

add_executable(tonal_lyrics_engine_checks ../../tests/lyrics/LyricsEngineChecks.cpp ../../src/lyrics/LyricsEngine.cpp ../../src/lyrics/LyricsTranslation.cpp)
target_include_directories(tonal_lyrics_engine_checks PRIVATE ../../src)
target_compile_features(tonal_lyrics_engine_checks PRIVATE cxx_std_20)
