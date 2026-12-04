param([switch]$Zip,[ValidatePattern('^[A-Za-z0-9._-]+$')][string]$PackageName='Tonal-Hub-0.22.0-local')
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$build=Join-Path $root 'out\build\release'
$stage=Join-Path $root ('out\release-local\'+$PackageName)
foreach($name in @('TonalHub.exe','IndieTonal.exe','Tonal.exe','TonalJam.exe','librespot.exe')){
    if(-not (Test-Path -LiteralPath (Join-Path $build $name))){throw "Compile primeiro: falta $name"}
}
New-Item -ItemType Directory -Force -Path $stage | Out-Null
Get-ChildItem -LiteralPath $build -File | Where-Object { $_.Extension -eq '.dll' -or $_.Name -in @('TonalHub.exe','IndieTonal.exe','TonalJam.exe','librespot.exe') } | Copy-Item -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $build 'Tonal.exe') -Destination (Join-Path $stage 'Tonalify.exe') -Force
# WebP comes from the optional qtimageformats module; without it the Christmas theme is blank.
if(-not (Test-Path -LiteralPath (Join-Path $build 'imageformats\qwebp.dll'))){throw 'Falta imageformats\qwebp.dll (módulo qtimageformats do Qt)'}
foreach($name in @('qml','platforms','imageformats','iconengines','networkinformation','sqldrivers','tls','generic','licenses')){
    $source=Join-Path $build $name
    if(Test-Path -LiteralPath $source){Copy-Item -LiteralPath $source -Destination $stage -Recurse -Force}
}
# Include Qt's offscreen platform only for reproducible local UI verification.
$qtRoot=if($env:QTDIR){$env:QTDIR}else{Join-Path $root 'out\tools\Qt\6.8.3\msvc2022_64'}
$offscreen=Join-Path $qtRoot 'plugins\platforms\qoffscreen.dll'
if(Test-Path -LiteralPath $offscreen){Copy-Item -LiteralPath $offscreen -Destination (Join-Path $stage 'platforms') -Force}
@'
[Paths]
Prefix=.
Plugins=.
QmlImports=qml
Binaries=.
'@ | Set-Content -LiteralPath (Join-Path $stage 'qt.conf') -Encoding ascii
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'licenses') -Destination $stage -Recurse -Force
Copy-Item -LiteralPath (Join-Path $root 'LICENSE') -Destination (Join-Path $stage 'licenses\Tonal-LICENSE.txt') -Force
Copy-Item -LiteralPath (Join-Path $root 'CREDITS.md') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'third_party/PLAYLISTSPOTIFY-PORT.md') -Destination (Join-Path $stage 'licenses/PLAYLISTSPOTIFY-PORT.md') -Force
Copy-Item -LiteralPath (Join-Path $root 'native/jam-transport/LICENSE') -Destination (Join-Path $stage 'licenses/JAM-TRANSPORT-LICENSE.txt') -Force
foreach($docName in @('PERSONAL_LIBRARY_V4_0184.md','PLAYS_SORT_ARTIST_0181.md','LIBRARY_POPULARITY_SILENCE_0180.md','WINDOWS_GRAPHICS_0172.md','TRANSITIONS_0170.md','COLLECTIONS_ROUTING_01512.md','CATALOG_RATE_LIMITS.md','TEXT_REVIEW_0158.md','NATAL_PLAYER_0157.md','HALLOWEEN.md','READER_RESUME_0152.md','HOME_QUEUE_AUDIO_0151.md','LOCAL_STORIES_QUALITY_0151.md','JAM_RESEARCH.md')){Copy-Item -LiteralPath (Join-Path $root ('docs/'+$docName)) -Destination $stage -Force}
foreach($docName in @('STATISTICS_STORIES_0150.md','VOLUME_WINDOWS_0141.md','SONG_PAGES_SHARE_SETLISTS_0140.md','PERSONAL_LIBRARY_050.md','RARE_RECORDINGS_LOCAL.md','WINDOWS_INSTALLER_LOCAL.md','SONG_PAGE_060.md','TONAL_MUSE_070.md','PLAYER_POLISH_080.md')){Copy-Item -LiteralPath (Join-Path $root ('docs/'+$docName)) -Destination $stage -Force}
& (Join-Path $PSScriptRoot 'collect-audio-notices.ps1') -Destination (Join-Path $stage 'licenses\audio')
Copy-Item -LiteralPath (Join-Path $root 'docs\TONAL_HUB_LOCAL.md') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'docs\INDIE_SEARCH_FIX_LOCAL.md') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'docs\TONALIFY_RECOVERY_LOCAL.md') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'docs\AUDIO_PCM_081.md') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'docs\TEXT_TO_TONALIFY_090.md') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'docs/LISTENING_MIX_0100.md') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'docs/TEMAS_SEEK_FILA_0130.md') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'docs/REPETICAO_MODOS_0131.md') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'docs/NOTIFICACAO_ICONE_0132.md') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'docs/DISCOVERY_ENRICHMENT_0120.md') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'docs/DISCOVERY_PLAYBACK_0111.md') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'docs/MIX_QUEUE_LYRICS_0110.md') -Destination $stage -Force
Get-ChildItem -LiteralPath $stage -Filter '*.exe' | ForEach-Object {
    $hash=Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256
    "$($hash.Hash.ToLower())  $($_.Name)"
} | Set-Content -LiteralPath (Join-Path $stage 'SHA256SUMS.txt') -Encoding ascii
if($Zip){Compress-Archive -Path (Join-Path $stage '*') -DestinationPath ($stage+'.zip') -Force}
Write-Host "Pacote LOCAL: $stage"
