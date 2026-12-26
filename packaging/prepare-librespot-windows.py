"""Prepare the pinned upstream CLI with Tonal's queue-only command and track marker."""
import hashlib
import os
from pathlib import Path
import re
import shutil
import tarfile
from urllib.request import urlretrieve


ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "out" / "librespot-windows"
BUILD.mkdir(parents=True, exist_ok=True)
VERSION = "0.8.0"
PINS = {
    "librespot": "030c5e98cc06f20283b5948ae23bdac1de0dec58dee2c5ec4c8dafc7aaa796ab",
    "librespot-core": "168bbe1c416980ddd9a969ebd6b50fb6c924eb1a3ded194285fa8ec0e2b1c68b",
    "librespot-connect": "4b2a21e9e19b906c6676b1a515fc5529d5414f69049f5a167dfb2ea3206e5a27",
    "librespot-playback": "88258620bf3e6808ea1fadd11639648d77c06280b9f5a4c9d14ea79f6f998af6",
}


def source(name):
    filename = f"{name}-{VERSION}.crate"
    cargo = Path(os.environ.get("CARGO_HOME") or Path.home() / ".cargo")
    archive = next((cargo / "registry" / "cache").glob(f"*/{filename}"), BUILD / filename)
    if not archive.exists():
        urlretrieve(f"https://static.crates.io/crates/{name}/{filename}", archive)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != PINS[name]:
        raise RuntimeError(f"Wrong SHA-256: {archive}")
    with tarfile.open(archive, "r:gz") as package:
        package.extractall(BUILD, filter="data")
    return BUILD / f"{name}-{VERSION}"


def cut(text, start, end):
    """Removes a function that selection.rs replaces."""
    if text.count(start) != 1:
        raise RuntimeError(f"Unexpected upstream source for {start!r}")
    first = text.index(start)
    return text[:first] + text[text.index(end, first):]


def replace(text, before, after):
    if text.count(before) != 1:
        raise RuntimeError(f"Unexpected upstream source for {before!r}")
    return text.replace(before, after)


cli = source("librespot")
core = source("librespot-core")
connect = source("librespot-connect")
playback = source("librespot-playback")
VENDOR = ROOT / "android/native/vendor"
# 0.26.3: which track a Jam guest asked for and the queue several devices edit are
# plain state, so both apps build the same files. Upstream spirc.rs is patched below.
for name in ("model.rs", "context_resolver.rs", "queue_edit.rs", "selection.rs", "state.rs",
             "state/context.rs", "state/handle.rs", "state/locate.rs", "state/options.rs",
             "state/tracks.rs", "state/transfer.rs"):
    shutil.copyfile(VENDOR / "librespot-connect/src" / name, connect / "src" / name)
for name in ("deserialize_with.rs", "dealer/protocol/request.rs"):
    shutil.copyfile(VENDOR / "librespot-core/src" / name, core / "src" / name)
shutil.copyfile(ROOT / "packaging/librespot-queue-stdin.rs", cli / "src/tonal_queue.rs")

spirc = connect / "src/spirc.rs"
text = spirc.read_text(encoding="utf-8")
text = replace(text, "use tokio::{sync::mpsc, time::sleep};",
               'use tokio::{sync::mpsc, time::sleep};\n\n#[path = "queue_edit.rs"]\nmod queue_edit;'
               '\n#[path = "selection.rs"]\nmod selection;')
text = replace(text, "model::{LoadRequest, PlayingTrack, SpircPlayStatus}",
               "model::{LoadRequest, SpircPlayStatus}")
text = cut(text, "    fn handle_transfer(&mut self, mut transfer: TransferState)", "    async fn handle_disconnect")
text = cut(text, "    async fn handle_load(\n", "    fn handle_play(&mut self)")
text = cut(text, "            Play(mut play) => {", "            Pause(_) =>")
text = replace(text, "            Pause(_) =>", """            Play(play) => self.handle_play_command(*play).await?,
            Pause(_) =>""")
text = replace(text, "self.handle_transfer(transfer_state)?", "self.handle_transfer(transfer_state, false)?")
text = replace(text, """                self.handle_transfer(transfer.data.expect("by condition checked"))?;""", """                let retain = selection::retains_session(&transfer.options, &self.session.session_id());
                let data = selection::restored(transfer.data.expect("by condition checked"), &transfer.options);
                self.handle_transfer(data, retain)?;""")
text = replace(text, "SkipNext(skip_next) => self.handle_next(skip_next.track.map(|t| t.uri))?",
               "SkipNext(skip_next) => self.handle_skip_to(skip_next.track)?")
text = replace(text, """                error!("{why}");
                return false;
""", """                error!("{why}");
                return self.finish_unresolved_transfer();
""")
text = replace(text, """            Err(why) => {
                error!("{why}")
            }
        }

        let update""", """            Err(why) => {
                error!("{why}");
                self.context_resolver.remove_used_and_invalid();
                return self.finish_unresolved_transfer();
            }
        }

        let update""")
# The Android task also keeps a stalled decoder alive; this build has no such state.
text = replace(text, "    fn handle_play(&mut self) {", """    fn take_buffer_recovery(&mut self) {}

    fn restore_buffer_recovery(&mut self, _: ()) {}

    fn handle_play(&mut self) {""")
text = replace(text, "    Load(LoadRequest),", """    Load(LoadRequest),
    EditQueue(Vec<String>, tokio::sync::oneshot::Sender<bool>),""")
text = replace(text, "        match cmd {\n            SpircCommand::Shutdown", """        match cmd {
            SpircCommand::EditQueue(tracks, ack) => {
                let accepted = self.edit_queue(tracks);
                let _ = ack.send(matches!(accepted, Ok(true)));
                return accepted.map(|_| ());
            }
            SpircCommand::Shutdown""")
text = replace(text, "                self.handle_next(next_track)?", "                self.handle_next_kind(next_track, true)?")
text = replace(text, "    fn handle_next(&mut self, track_uri: Option<String>) -> Result<(), Error> {", """    fn handle_next(&mut self, track_uri: Option<String>) -> Result<(), Error> {
        self.handle_next_kind(track_uri, false)
    }

    fn handle_next_kind(&mut self, track_uri: Option<String>, natural: bool) -> Result<(), Error> {""")
text = replace(text, "            self.load_track(continue_playing, 0)", "            self.load_track_kind(continue_playing, 0, natural)")
text = replace(text, "    fn load_track(&mut self, start_playing: bool, position_ms: u32) -> Result<(), Error> {", """    fn load_track(&mut self, start_playing: bool, position_ms: u32) -> Result<(), Error> {
        self.load_track_kind(start_playing, position_ms, false)
    }

    fn load_track_kind(&mut self, start_playing: bool, position_ms: u32, natural: bool) -> Result<(), Error> {""")
text = replace(text, "        self.player.load(id, start_playing, position_ms);", """        if natural {
            self.player.load_natural(id, start_playing, position_ms);
        } else {
            self.player.load(id, start_playing, position_ms);
        }""")
# Natural end of the queue: stop without the user-stop transport event, so the
# already-read end of the last track (and of a transition) still plays out.
text = replace(text, """    fn handle_stop(&mut self) {
        self.player.stop();""", """    fn handle_stop(&mut self) {
        self.handle_stop_kind(false)
    }

    fn handle_stop_kind(&mut self, natural: bool) {
        if natural {
            self.player.stop_natural();
        } else {
            self.player.stop();
        }""")
text = replace(text, """            info!("Not playing next track because there are no more tracks left in queue.");
            self.handle_stop();""", """            info!("Not playing next track because there are no more tracks left in queue.");
            self.handle_stop_kind(natural);""")
# 0.22.2: a track added to the queue (a Jam guest's addition, add/set queue, a
# resolved context) after the player already preloaded the next one is preloaded
# too, so it arrives in time for the transition. Same rule as the Android vendor.
text = replace(text, """            AddToQueue(add_to_queue) => self.connect_state.add_to_queue(add_to_queue.track, true),
            SetQueue(set_queue) => self.connect_state.handle_set_queue(set_queue),""", """            AddToQueue(add_to_queue) if add_to_queue.track.uri.is_empty() => {
                Err(SpircError::NoUri("queued track"))?
            }
            AddToQueue(add_to_queue) => {
                self.connect_state.add_to_queue(add_to_queue.track, true);
                self.refresh_preload();
            }
            SetQueue(set_queue) => {
                self.connect_state.handle_set_queue(set_queue);
                self.refresh_preload();
            }""")
text = replace(text, """            .try_finish(&mut self.connect_state, &mut self.transfer_state)
        {
            self.add_autoplay_resolving_when_required();
            true""", """            .try_finish(&mut self.connect_state, &mut self.transfer_state)
        {
            self.add_autoplay_resolving_when_required();
            self.refresh_preload();
            true""")
text = replace(text, "    fn handle_preload_next_track(&mut self) {", """    fn refresh_preload(&mut self) {
        if matches!(self.play_status,
            SpircPlayStatus::Playing { preloading_of_next_track_triggered: true, .. }
            | SpircPlayStatus::Paused { preloading_of_next_track_triggered: true, .. })
        {
            self.handle_preload_next_track();
        }
    }

    fn handle_preload_next_track(&mut self) {""")
# 0.26.4: a failed load is tried again before another song plays, late events of the
# previous song can't end a new choice, and the request itself is logged.
text = replace(text, "    play_request_id: Option<u64>,", """    play_request_id: Option<u64>,
    attempt: selection::LoadAttempt,""")
text = replace(text, "            play_request_id: None,", """            play_request_id: None,
            attempt: Default::default(),""")
text = replace(text, """                self.handle_unavailable(&track_id)?;
                if self.connect_state.current_track(|t| &t.uri) == &track_id.to_uri()? {
                    self.handle_next(None)?
                }
""", """                self.handle_failed_load(&track_id)?;
""")
text = replace(text, """        let response = match self.handle_request(request).await {
""", """        let described = selection::describe(&request);
        let result = self.handle_request(request).await;
        if let Some(described) = described {
            info!("Tonal pedido {described} => {} tocando={}", if result.is_ok() { "ok" } else { "falha" },
                self.connect_state.current_track(|t| t.uri.clone()));
        }
        let response = match result {
""")
text = replace(text, "        if natural {\n            self.player.load_natural(", """        self.begin_load(natural);
        if natural {
            self.player.load_natural(""")
spirc.write_text(text, encoding="utf-8")

# Same start-of-track marker as android/native/vendor/librespot-playback: one
# 8-byte f32 frame written to the pipe before the first sample of each track.
# AudioEngine strips it and uses it as the exact end of the previous track.
player = playback / "src/player.rs"
text = player.read_text(encoding="utf-8")
text = replace(text, """    Load {
        track_id: SpotifyUri,
        play: bool,
        position_ms: u32,
    },""", """    Load {
        track_id: SpotifyUri,
        play: bool,
        position_ms: u32,
    },
    NaturalLoad {
        track_id: SpotifyUri,
        play: bool,
        position_ms: u32,
    },""")
text = replace(text, """    pub fn preload(&self, track_id: SpotifyUri) {""", """    pub fn load_natural(&self, track_id: SpotifyUri, start_playing: bool, position_ms: u32) {
        self.command(PlayerCommand::NaturalLoad {
            track_id,
            play: start_playing,
            position_ms,
        });
    }

    pub fn preload(&self, track_id: SpotifyUri) {""")
text = replace(text, """    Pause,
    Stop,
    Seek(u32),""", """    Pause,
    Stop,
    NaturalStop,
    Seek(u32),""")
text = replace(text, """    pub fn stop(&self) {
        self.command(PlayerCommand::Stop)
    }
""", """    pub fn stop(&self) {
        self.command(PlayerCommand::Stop)
    }

    pub fn stop_natural(&self) {
        self.command(PlayerCommand::NaturalStop)
    }
""")
text = replace(text, "            PlayerCommand::Stop => self.handle_player_stop(),",
               """            PlayerCommand::Stop => self.handle_player_stop(),
            PlayerCommand::NaturalStop => self.handle_player_stop_quiet(),""")
text = replace(text, '            PlayerCommand::Stop => f.debug_tuple("Stop").finish(),',
               """            PlayerCommand::Stop => f.debug_tuple("Stop").finish(),
            PlayerCommand::NaturalStop => f.debug_tuple("NaturalStop").finish(),""")
text = replace(text, "impl PlayerInternal {\n    fn ensure_sink_running(&mut self) {", """/// Tonal: signalling NaN on the left, quiet NaN carrying the start position
/// (ms, 22 bits) on the right. Never audio; the reader removes the frame.
pub const TONAL_TRACK_MARKER: u32 = 0x7FA0_7A1B;
fn tonal_track_marker(position_ms: u32) -> Vec<u8> {
    let mut bytes = Vec::with_capacity(8);
    bytes.extend_from_slice(&TONAL_TRACK_MARKER.to_le_bytes());
    bytes.extend_from_slice(&(0x7FC0_0000u32 | position_ms.min(0x3F_FFFF)).to_le_bytes());
    bytes
}

pub const TONAL_TRANSPORT_MARKER: u32 = 0x7FA0_7A1C;
const TONAL_USER_LOAD: u32 = 1;
const TONAL_USER_SEEK: u32 = 2;
const TONAL_USER_STOP: u32 = 3;
fn tonal_transport_marker(event: u32) -> Vec<u8> {
    let mut bytes = Vec::with_capacity(8);
    bytes.extend_from_slice(&TONAL_TRANSPORT_MARKER.to_le_bytes());
    bytes.extend_from_slice(&(0x7FC0_0000u32 | event).to_le_bytes());
    bytes
}

impl PlayerInternal {
    fn tonal_transport_event(&mut self, event: u32) {
        let _ = self.sink.write(
            AudioPacket::Raw(tonal_transport_marker(event)),
            &mut self.converter,
        );
    }

    fn ensure_sink_running(&mut self) {""")
text = replace(text, "    fn handle_player_stop(&mut self) {\n        match self.state {", """    fn handle_player_stop(&mut self) {
        self.tonal_transport_event(TONAL_USER_STOP);
        self.handle_player_stop_quiet();
    }

    fn handle_player_stop_quiet(&mut self) {
        match self.state {""")
text = replace(text, "    fn handle_command_seek(&mut self, position_ms: u32) -> PlayerResult {", """    fn handle_command_seek(&mut self, position_ms: u32) -> PlayerResult {
        self.tonal_transport_event(TONAL_USER_SEEK);""")
text = replace(text, """            PlayerCommand::Load {
                track_id,
                play,
                position_ms,
            } => self.handle_command_load(track_id, None, play, position_ms)?,""", """            PlayerCommand::Load {
                track_id,
                play,
                position_ms,
            } => {
                self.tonal_transport_event(TONAL_USER_LOAD);
                self.handle_command_load(track_id, None, play, position_ms)?
            }
            PlayerCommand::NaturalLoad {
                track_id,
                play,
                position_ms,
            } => self.handle_command_load(track_id, None, play, position_ms)?,""")
text = replace(text, "            PlayerCommand::Preload { track_id } => {", """            PlayerCommand::NaturalLoad {
                track_id,
                play,
                position_ms,
                ..
            } => f
                .debug_tuple("NaturalLoad")
                .field(&track_id)
                .field(&play)
                .field(&position_ms)
                .finish(),
            PlayerCommand::Preload { track_id } => {""")
text = replace(text, """        if start_playback {
            self.ensure_sink_running();
            self.send_event(PlayerEvent::Playing {""", """        if start_playback {
            self.ensure_sink_running();
            // Tonal: exact start of this track inside the PCM stream (transitions).
            let _ = self.sink.write(
                AudioPacket::Raw(tonal_track_marker(position_ms)),
                &mut self.converter,
            );
            self.send_event(PlayerEvent::Playing {""")
player.write_text(text, encoding="utf-8")

main = cli / "src/main.rs"
text = main.read_text(encoding="utf-8")
anchor = "    loop {\n        tokio::select! {\n            credentials = async {"
text = replace(text, anchor, """    let mut queue_edits = tonal_queue::start();
    loop {
        tokio::select! {
            command = async {
                match queue_edits.as_mut() {
                    Some(rx) => rx.recv().await,
                    None => std::future::pending().await,
                }
            } => {
                if let Some(command) = command {
                    tonal_queue::handle(&command, spirc.as_ref());
                } else {
                    queue_edits = None;
                }
            },
            credentials = async {""")
main.write_text(text + "\nmod tonal_queue;\n", encoding="utf-8")

manifest = cli / "Cargo.toml"
with manifest.open("a", encoding="utf-8") as output:
    output.write('\n[patch.crates-io]\nlibrespot-core = { path = "../librespot-core-0.8.0" }\n'
                 'librespot-connect = { path = "../librespot-connect-0.8.0" }\n'
                 'librespot-playback = { path = "../librespot-playback-0.8.0" }\n')
lock = cli / "Cargo.lock"
text = lock.read_text(encoding="utf-8")
for crate in ("librespot-core", "librespot-connect", "librespot-playback"):
    text, count = re.subn(
        rf'(name = "{crate}"\nversion = "0\.8\.0"\n)source = "[^"]+"\nchecksum = "[^"]+"\n',
        r"\1", text,
    )
    if count != 1:
        raise RuntimeError(f"Unexpected upstream {crate} lock entry")
lock.write_text(text, encoding="utf-8")
