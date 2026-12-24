//! Tonal: commands as the Spotify apps of a Jam send them, against the real task.
//! No network: the session only has a closed local proxy and is never connected.

use super::*;
use crate::{
    core::config::SessionConfig,
    playback::{
        audio_backend::{Sink, SinkResult},
        config::PlayerConfig,
        convert::Converter,
        decoder::AudioPacket,
        mixer::{MixerConfig, NoOpVolume, softmixer::SoftMixer},
    },
    protocol::{playback::Playback, queue::Queue, session::Session as TransferSession},
};
use serde_json::{Value, json};

struct Silence;
impl Sink for Silence {
    fn write(&mut self, _: AudioPacket, _: &mut Converter) -> SinkResult<()> {
        Ok(())
    }
}

fn uri(name: &str) -> String {
    format!("spotify:track:{name:0>22}")
}

fn names(tracks: &[ProvidedTrack]) -> Vec<String> {
    tracks
        .iter()
        .map(|t| t.uri.rsplit(':').next().unwrap().trim_start_matches('0').to_owned())
        .collect()
}

fn row(name: &str, uid: &str) -> ContextTrack {
    ContextTrack {
        uri: Some(uri(name)),
        uid: Some(uid.to_owned()),
        ..Default::default()
    }
}

struct Jam(SpircTask);

impl Jam {
    /// The host plays `tracks` (uid: `u<name>`) of `context`
    fn new(context: &str, tracks: &[&str]) -> Self {
        let session = Session::new(
            SessionConfig {
                proxy: Some("http://127.0.0.1:9".parse().unwrap()),
                ..Default::default()
            },
            None,
        );
        let player = Player::new(
            PlayerConfig::default(),
            session.clone(),
            Box::new(NoOpVolume),
            || Box::new(Silence),
        );
        let mut task = SpircTask {
            player,
            mixer: Arc::new(SoftMixer::open(MixerConfig::default()).unwrap()),
            connect_state: ConnectState::new(ConnectConfig::default(), &session),
            connect_established: true,
            play_request_id: None,
            play_status: SpircPlayStatus::Stopped,
            audio_position_ms: 0,
            audio_duration_ms: 0,
            buffer_recovery: None,
            connection_id_update: Box::pin(futures_util::stream::pending()),
            connect_state_update: Box::pin(futures_util::stream::pending()),
            connect_state_volume_update: Box::pin(futures_util::stream::pending()),
            connect_state_logout_request: Box::pin(futures_util::stream::pending()),
            playlist_update: Box::pin(futures_util::stream::pending()),
            session_update: Box::pin(futures_util::stream::pending()),
            connect_state_command: Box::pin(futures_util::stream::pending()),
            user_attributes_update: Box::pin(futures_util::stream::pending()),
            user_attributes_mutation: Box::pin(futures_util::stream::pending()),
            commands: None,
            player_events: None,
            context_resolver: ContextResolver::new(session.clone()),
            shutdown: false,
            session,
            reconnect_credentials: Credentials::default(),
            transfer_state: None,
            update_volume: false,
            update_state: false,
            spirc_id: 0,
        };
        task.connect_state.set_active(true);
        let rows = tracks.iter().map(|t| row(t, &format!("u{t}"))).collect::<Vec<_>>();
        task.connect_state
            .update_context(
                Context {
                    uri: Some(context.to_owned()),
                    pages: vec![rows.into()],
                    ..Default::default()
                },
                ContextType::Default,
            )
            .unwrap();
        task.connect_state.set_current_track(0).unwrap();
        task.connect_state.reset_playback_to_position(Some(0)).unwrap();
        task.play_status = SpircPlayStatus::Playing {
            nominal_start_time: 0,
            preloading_of_next_track_triggered: false,
        };
        task.connect_state.set_status(&task.play_status);
        Self(task)
    }

    async fn send(&mut self, mut command: Value) -> Result<(), Error> {
        // what every app sends along
        let fields = command.as_object_mut().unwrap();
        for (name, value) in [("logging_params", json!({})), ("play_origin", json!({})), ("prev_tracks", json!([]))] {
            fields.entry(name).or_insert(value);
        }
        let request = serde_json::from_value(json!({
            "message_id": 1, "sent_by_device_id": "guest", "command": command
        }))
        .unwrap();
        self.0.handle_request(request).await
    }

    async fn play(&mut self, context: &str, page: &[(&str, &str)], skip_to: Value) -> Result<(), Error> {
        let tracks = page
            .iter()
            .map(|(name, uid)| json!({"uri": uri(name), "uid": uid}))
            .collect::<Vec<_>>();
        let pages = if tracks.is_empty() { json!([]) } else { json!([{"tracks": tracks}]) };
        self.send(json!({
            "endpoint": "play", "context": {"uri": context, "pages": pages},
            "options": {"skip_to": skip_to}
        }))
        .await
    }

    async fn queue(&mut self, name: &str) {
        self.send(json!({"endpoint": "add_to_queue", "track": {"uri": uri(name)}}))
            .await
            .unwrap()
    }

    fn current(&self) -> String {
        names(&[self.0.connect_state.player().track.clone().unwrap()]).remove(0)
    }

    fn next(&self) -> Vec<String> {
        names(&self.0.connect_state.player().next_tracks)
    }

    fn uid(&self, name: &str) -> String {
        let player = self.0.connect_state.player();
        player.next_tracks.iter().find(|t| t.uri == uri(name)).unwrap().uid.clone()
    }

    fn started(&self) -> bool {
        matches!(self.0.play_status, SpircPlayStatus::LoadingPlay { .. })
    }

    /// The whole session as a Jam sends it back to the host
    fn transfer(&mut self, context: Option<&str>, tracks: &[&str], queue: &[&str], current: &str) {
        let transfer = TransferState {
            playback: MessageField::some(Playback {
                is_paused: Some(false),
                current_track: MessageField::some(ContextTrack {
                    uri: Some(uri(current)),
                    ..Default::default()
                }),
                ..Default::default()
            }),
            current_session: MessageField::some(TransferSession {
                context: MessageField::some(Context {
                    uri: context.map(str::to_owned),
                    pages: vec![tracks.iter().map(|t| row(t, &format!("jam{t}"))).collect::<Vec<_>>().into()],
                    ..Default::default()
                }),
                ..Default::default()
            }),
            queue: MessageField::some(Queue {
                tracks: queue.iter().map(|t| row(t, "")).collect(),
                ..Default::default()
            }),
            ..Default::default()
        };
        self.0.handle_transfer(transfer, true).unwrap();
    }
}

const ARTIST: &str = "spotify:artist:0000000000000000000001";
const JAM: &str = "spotify:list:jam-list:abc";
const OWN: &str = "spotify:web-api";

#[tokio::test]
async fn artist_page_plays_the_chosen_song_not_the_first_one() {
    let mut jam = Jam::new(ARTIST, &["A", "B", "C", "D"]);
    // current apps: an empty uri next to the uid of the page
    jam.play(ARTIST, &[("A", "x1"), ("C", "x3")], json!({"track_uid": "x3", "track_uri": "", "track_index": 0}))
        .await
        .unwrap();
    assert_eq!(jam.current(), "C");
    assert!(jam.started());
    assert_eq!(jam.next(), ["D"]);
}

#[tokio::test]
async fn a_song_outside_of_the_context_still_plays_exactly() {
    let mut jam = Jam::new(ARTIST, &["A", "B"]);
    jam.play(ARTIST, &[("Z", "z")], json!({"track_uid": "z", "track_uri": ""})).await.unwrap();
    assert_eq!(jam.current(), "Z");
    assert_eq!(jam.next(), ["A", "B"]);

    // the list the guest saw wins over a context without the song
    jam.play(ARTIST, &[("X", "x"), ("Y", "y"), ("W", "w")], json!({"track_uri": uri("Y")})).await.unwrap();
    assert_eq!(jam.current(), "Y");
    assert_eq!(jam.next(), ["W"]);
}

#[tokio::test]
async fn an_unknown_uid_keeps_the_running_song() {
    let mut jam = Jam::new(ARTIST, &["A", "B", "C"]);
    jam.queue("G").await;
    for context in [ARTIST, OWN, JAM] {
        assert!(jam.play(context, &[], json!({"track_uid": "gone"})).await.is_err());
        assert_eq!(jam.current(), "A");
        assert_eq!(jam.next(), ["G", "B", "C"]);
        assert!(!jam.started());
        assert_eq!(jam.0.connect_state.context_uri(), ARTIST);
    }
}

#[tokio::test]
async fn an_album_position_still_works_when_the_uids_differ() {
    let mut jam = Jam::new(ARTIST, &["A", "B", "C"]);
    jam.play(ARTIST, &[], json!({"track_uid": "other", "track_index": 2})).await.unwrap();
    assert_eq!(jam.current(), "C");
    // a zero next to an unknown uid is no choice of the first song
    assert!(jam.play(ARTIST, &[], json!({"track_uid": "other", "track_index": 0})).await.is_err());
    assert_eq!(jam.current(), "C");
    jam.play(ARTIST, &[], json!({"track_index": 0})).await.unwrap();
    assert_eq!(jam.current(), "A");
}

#[tokio::test]
async fn jam_list_selects_within_the_queue_of_the_host() {
    let mut jam = Jam::new(OWN, &["A", "B", "C", "D"]);
    jam.queue("G1").await;
    jam.queue("G2").await;
    // the uid of a Jam can be hex text once more: "uC" -> 7543
    jam.play(JAM, &[], json!({"track_uid": "7543", "track_uri": ""})).await.unwrap();
    assert_eq!(jam.current(), "C");
    assert_eq!(jam.next(), ["G1", "G2", "D"]);
    assert_eq!(jam.0.connect_state.context_uri(), OWN);

    let uid = jam.uid("G2");
    jam.play(JAM, &[], json!({"track_uid": uid})).await.unwrap();
    assert_eq!(jam.current(), "G2");
    assert_eq!(jam.next(), ["G1", "D"]);

    // a song that wasn't in the queue at all
    jam.play(JAM, &[("N", "n")], json!({"track_uid": "n"})).await.unwrap();
    assert_eq!(jam.current(), "N");
    assert_eq!(jam.next(), ["G1", "D"]);
}

#[tokio::test]
async fn a_new_list_of_songs_replaces_the_old_one() {
    let list = |names: &[&str]| names.iter().map(|t| json!({"uri": uri(t)})).collect::<Vec<_>>();
    let mut jam = Jam::new(OWN, &["A", "B", "C"]);
    jam.queue("G").await;
    for (tracks, skip_to, next) in [
        (vec!["X", "B", "Y"], json!({"track_uri": uri("B")}), vec!["G", "Y"]),
        (vec!["C", "B", "A"], json!({"track_index": 1}), vec!["G", "A"]),
        (vec!["B"], json!({"track_uri": uri("B")}), vec!["G"]),
    ] {
        jam.send(json!({"endpoint": "play", "context": {"pages": [{"tracks": list(&tracks)}]},
            "options": {"skip_to": skip_to}})).await.unwrap();
        assert_eq!(jam.current(), "B");
        assert_eq!(jam.next(), next);
    }
}

#[tokio::test]
async fn tapping_a_queue_entry_keeps_the_songs_of_the_others() {
    let mut jam = Jam::new(ARTIST, &["A", "B", "C", "D"]);
    jam.queue("G1").await;
    jam.queue("G2").await;
    let uid = jam.uid("G2");
    jam.send(json!({"endpoint": "skip_next", "track": {"uri": uri("G2"), "uid": uid}})).await.unwrap();
    assert_eq!((jam.current().as_str(), jam.next()), ("G2", vec!["G1".into(), "B".into(), "C".into(), "D".into()]));

    jam.send(json!({"endpoint": "skip_next", "track": {"uri": uri("C"), "uid": "uC"}})).await.unwrap();
    assert_eq!((jam.current().as_str(), jam.next()), ("C", vec!["G1".into(), "D".into()]));

    // unknown to the host: this used to loop forever while emptying the queue
    jam.send(json!({"endpoint": "skip_next", "track": {"uri": uri("N"), "uid": "n"}})).await.unwrap();
    assert_eq!((jam.current().as_str(), jam.next()), ("N", vec!["G1".into(), "D".into()]));

    jam.send(json!({"endpoint": "skip_next"})).await.unwrap();
    assert_eq!((jam.current().as_str(), jam.next()), ("G1", vec!["D".into()]));
}

#[tokio::test]
async fn a_pause_survives_skipping() {
    let mut jam = Jam::new(ARTIST, &["A", "B", "C"]);
    jam.send(json!({"endpoint": "pause"})).await.unwrap();
    jam.send(json!({"endpoint": "skip_next", "track": {"uri": uri("C"), "uid": "uC"}})).await.unwrap();
    assert_eq!(jam.current(), "C");
    assert!(!jam.started());
}

#[tokio::test]
async fn a_repeated_song_is_found_by_its_uid() {
    let mut jam = Jam::new(OWN, &["A", "B", "A", "C"]);
    jam.0.connect_state.set_next_uid(1, "second");
    jam.send(json!({"endpoint": "skip_next", "track": {"uri": uri("A"), "uid": "second"}})).await.unwrap();
    assert_eq!((jam.current().as_str(), jam.next()), ("A", vec!["C".into()]));
}

fn set_queue(jam: &Jam, tracks: &[ProvidedTrack], revision: &str) -> Value {
    let _ = jam;
    let rows = tracks
        .iter()
        .map(|t| json!({"uri": t.uri, "uid": t.uid, "provider": t.provider, "metadata": t.metadata}))
        .collect::<Vec<_>>();
    json!({"endpoint": "set_queue", "next_tracks": rows, "queue_revision": revision})
}

fn guest_row(name: &str) -> ProvidedTrack {
    ProvidedTrack {
        uri: uri(name),
        provider: "queue".into(),
        metadata: [("is_queued".to_owned(), "true".to_owned())].into(),
        ..Default::default()
    }
}

#[tokio::test]
async fn two_guests_adding_at_once_keep_both_songs() {
    let mut jam = Jam::new(ARTIST, &["A", "B", "C"]);
    jam.queue("G0").await;
    let seen = jam.0.connect_state.player().clone();

    let with = |name: &str| {
        let mut rows = seen.next_tracks.clone();
        rows.insert(1, guest_row(name));
        rows
    };
    let first = set_queue(&jam, &with("G1"), &seen.queue_revision);
    let second = set_queue(&jam, &with("G2"), &seen.queue_revision);
    jam.send(first).await.unwrap();
    assert_eq!(jam.next(), ["G0", "G1", "B", "C"]);
    jam.send(second).await.unwrap();
    assert_eq!(jam.next(), ["G0", "G1", "G2", "B", "C"]);

    // whoever has seen the song can still remove it
    let state = jam.0.connect_state.player().clone();
    let rows = state.next_tracks.iter().filter(|t| t.uri != uri("G1")).cloned().collect::<Vec<_>>();
    let remove = set_queue(&jam, &rows, &state.queue_revision);
    jam.send(remove).await.unwrap();
    assert_eq!(jam.next(), ["G0", "G2", "B", "C"]);
}

#[tokio::test]
async fn an_edit_in_the_app_keeps_a_song_added_meanwhile() {
    let mut jam = Jam::new(ARTIST, &["A", "B", "C"]);
    jam.queue("G").await;
    assert!(jam.0.edit_queue(["A", "C", "B"].map(uri).to_vec()).unwrap());
    assert_eq!(jam.next(), ["G", "C", "B"]);
    assert!(jam.0.edit_queue(["A", "B", "G", "C"].map(uri).to_vec()).unwrap());
    assert_eq!(jam.next(), ["B", "G", "C"]);
    // the uid of an entry stays, so a guest can still choose from the older list
    assert_eq!(jam.uid("C"), "uC");
    jam.play(OWN, &[], json!({"track_uid": "uC"})).await.unwrap();
    assert_eq!(jam.current(), "C");
}

#[tokio::test]
async fn additions_to_a_long_queue_lose_no_song() {
    let tracks = (0..200).map(|i| format!("T{i}")).collect::<Vec<_>>();
    let mut jam = Jam::new(ARTIST, &tracks.iter().map(String::as_str).collect::<Vec<_>>());
    for i in 0..90 {
        jam.queue(&format!("G{i}")).await;
    }
    let mut played = Vec::new();
    while jam.0.connect_state.next_track().unwrap().is_some() {
        played.push(jam.current());
    }
    let expected = (0..90)
        .map(|i| format!("G{i}"))
        .chain(tracks.into_iter().skip(1))
        .collect::<Vec<_>>();
    assert_eq!(played, expected);
}

#[tokio::test]
async fn a_queued_song_survives_shuffle_repeat_and_a_new_selection() {
    let mut jam = Jam::new(ARTIST, &["A", "B", "C"]);
    jam.queue("G").await;
    jam.queue("H").await;
    jam.send(json!({"endpoint": "skip_next"})).await.unwrap();
    assert_eq!(jam.current(), "G");
    jam.send(json!({"endpoint": "set_shuffling_context", "value": true})).await.unwrap();
    assert_eq!(jam.next()[0], "H");
    jam.send(json!({"endpoint": "set_shuffling_context", "value": false})).await.unwrap();
    assert_eq!(jam.current(), "G");
    assert_eq!(jam.next()[0], "H");
    jam.send(json!({"endpoint": "set_repeating_context", "value": true})).await.unwrap();
    assert_eq!((jam.current().as_str(), jam.next()[0].as_str()), ("G", "H"));
    jam.play(ARTIST, &[], json!({"track_uri": uri("B")})).await.unwrap();
    assert_eq!((jam.current().as_str(), jam.next()[0].as_str()), ("B", "H"));
}

#[tokio::test]
async fn a_jam_update_adds_the_guest_song_without_restarting() {
    let mut jam = Jam::new(ARTIST, &["A", "B", "C"]);
    jam.queue("G").await;
    // only the running song is known to the Jam: our queue is the complete one
    jam.transfer(Some(JAM), &["A"], &["G", "H"], "A");
    assert_eq!((jam.current().as_str(), jam.next()), ("A", vec!["G".into(), "H".into(), "B".into(), "C".into()]));
    assert!(matches!(jam.0.play_status, SpircPlayStatus::Playing { .. }));

    // the whole list, with the guests' songs in it and an empty queue
    jam.transfer(Some(JAM), &["A", "G", "H", "N", "C"], &[], "A");
    assert_eq!(jam.next(), ["G", "H", "N", "C"]);
    assert!(matches!(jam.0.play_status, SpircPlayStatus::Playing { .. }));

    // without any context
    jam.transfer(None, &[], &["K"], "A");
    assert_eq!(jam.next(), ["K", "G", "H", "N", "C"]);
}

#[tokio::test]
async fn a_jam_update_with_another_song_plays_it() {
    let mut jam = Jam::new(ARTIST, &["A", "B", "C"]);
    jam.transfer(Some(JAM), &["N"], &[], "N");
    assert_eq!((jam.current().as_str(), jam.next()), ("N", vec!["B".into(), "C".into()]));
    assert!(jam.started());
}

#[tokio::test]
async fn leaving_the_jam_does_not_start_a_stopped_player() {
    let mut jam = Jam::new(ARTIST, &["A", "B"]);
    jam.0.play_status = SpircPlayStatus::Stopped;
    jam.transfer(Some(JAM), &["A"], &[], "A");
    assert!(!jam.started());

    let mut jam = Jam::new(ARTIST, &["A", "B"]);
    jam.send(json!({"endpoint": "pause"})).await.unwrap();
    jam.transfer(Some(JAM), &["A"], &[], "A");
    assert!(matches!(jam.0.play_status, SpircPlayStatus::Paused { .. }));
}

#[tokio::test]
async fn an_unresolvable_context_finishes_the_transfer() {
    let mut jam = Jam::new(ARTIST, &["A", "B"]);
    jam.transfer(Some("spotify:playlist:0000000000000000000009"), &["N", "O"], &["G"], "N");
    assert!(jam.0.transfer_state.is_some());
    assert!(jam.0.handle_next_context(Err(Error::permission_denied("403"))));
    assert_eq!((jam.current().as_str(), jam.next()), ("N", vec!["G".into(), "O".into()]));
    assert!(jam.0.transfer_state.is_none());
}

#[tokio::test]
async fn later_pages_continue_after_the_chosen_song() {
    let mut jam = Jam::new(ARTIST, &["A", "B"]);
    // the song is on a page that has not arrived yet
    jam.play(ARTIST, &[], json!({"track_uri": uri("Y")})).await.unwrap();
    assert_eq!((jam.current().as_str(), jam.next()), ("Y", vec!["A".into(), "B".into()]));
    let rows = ["A", "B", "X", "Y", "Z"].map(|t| row(t, "")).to_vec();
    jam.0.context_resolver.add(ResolveContext::from_uri(ARTIST, "", ContextType::Default, ContextAction::Replace));
    assert!(jam.0.handle_next_context(Ok(Context {
        uri: Some(ARTIST.into()),
        pages: vec![rows.into()],
        ..Default::default()
    })));
    assert_eq!((jam.current().as_str(), jam.next()), ("Y", vec!["Z".into()]));
}

#[tokio::test]
async fn a_malformed_queue_entry_is_reported() {
    let mut jam = Jam::new(ARTIST, &["A", "B"]);
    assert!(jam.send(json!({"endpoint": "add_to_queue", "track": {"uid": "1"}})).await.is_err());
    assert_eq!(jam.next(), ["B"]);
}

fn command(value: Value) -> Command {
    serde_json::from_value::<Request>(json!({
        "message_id": 1, "sent_by_device_id": "guest", "command": value
    }))
    .unwrap()
    .command
}

#[test]
fn a_guest_song_survives_unexpected_fields() {
    let Command::AddToQueue(add) = command(json!({
        "endpoint": "add_to_queue",
        "track": {"uri": "spotify:track:a", "metadata": {"is_queued": true, "n": 3, "x": null}}
    })) else {
        panic!("add_to_queue without logging_params")
    };
    assert_eq!(add.track.uri, "spotify:track:a");
    assert_eq!(add.track.metadata["is_queued"], "true");
    assert_eq!(add.track.metadata["n"], "3");

    let Command::SetQueue(set) = command(json!({
        "endpoint": "set_queue", "logging_params": {"page_instance_ids": 4},
        "next_tracks": [
            {"uri": "spotify:track:a", "uid": "q0", "provider": "queue", "metadata": {"is_queued": true}},
            {"uri": "spotify:track:b", "uid": "1", "restrictions": "?", "album_uri": 7},
            {"uri": "spotify:track:c", "uid": "2", "provider": "context", "metadata": {}}
        ]
    })) else {
        panic!("set_queue without prev_tracks and queue_revision")
    };
    let uris = set.next_tracks.iter().map(|t| t.uri.as_str()).collect::<Vec<_>>();
    assert_eq!(uris, ["spotify:track:a", "spotify:track:b", "spotify:track:c"]);
    assert_eq!(set.next_tracks[1].uid, "1");
}

#[test]
fn a_selection_survives_unexpected_fields() {
    let Command::Play(play) = command(json!({
        "endpoint": "play",
        "context": {"uri": "spotify:artist:x", "pages": [{"tracks": [
            {"uri": "spotify:track:a", "uid": "7", "metadata": {"rank": 1}}]}]},
        "options": {"skip_to": {"track_uid": "7", "track_uri": "", "track_index": -1},
            "player_options_override": null, "initially_paused": "no"}
    })) else {
        panic!("play without origin and logging_params")
    };
    let skip_to = play.options.skip_to.unwrap();
    assert_eq!(skip_to.track_uid.as_deref(), Some("7"));
    assert_eq!(skip_to.track_index, None);
    assert_eq!(play.context.pages[0].tracks[0].uri.as_deref(), Some("spotify:track:a"));

    assert!(matches!(command(json!({"endpoint": "skip_next", "track": null})),
        Command::SkipNext(skip) if skip.track.is_none()));
    assert!(matches!(command(json!({"endpoint": "seek_to", "value": 9})),
        Command::SeekTo(seek) if seek.value == 9));
    assert!(matches!(command(json!({"endpoint": "resume"})), Command::Resume(_)));
    assert!(matches!(command(json!({"endpoint": "new_one"})), Command::Unknown(_)));
}
