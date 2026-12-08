use librespot::connect::{
    LoadContextOptions, LoadRequest, LoadRequestOptions, Options, PlayingTrack, Spirc,
};
use std::io::{BufRead, Read};
use tokio::sync::mpsc;

pub fn start() -> Option<mpsc::Receiver<String>> {
    if std::env::var("TONAL_QUEUE_STDIN").as_deref() != Ok("1") {
        return None;
    }
    let (tx, rx) = mpsc::channel(4);
    std::thread::spawn(move || {
        let mut input = std::io::stdin().lock();
        let mut line = String::new();
        // One header and at most 500 Spotify track URIs.
        while input.by_ref().take(500 * 37 + 256).read_line(&mut line).unwrap_or(0) != 0 {
            if !line.ends_with('\n') {
                break;
            }
            if tx.blocking_send(std::mem::take(&mut line)).is_err() {
                break;
            }
        }
    });
    eprintln!("tonal-queue-ready-v3");
    Some(rx)
}

fn valid_track_uri(uri: &str) -> bool {
    uri.strip_prefix("spotify:track:")
        .or_else(|| uri.strip_prefix("spotify:episode:"))
        .is_some_and(|id| id.len() == 22 && id.bytes().all(|b| b.is_ascii_alphanumeric()))
}

fn valid_context_uri(uri: &str) -> bool {
    if let Some(id) = uri
        .strip_prefix("spotify:album:")
        .or_else(|| uri.strip_prefix("spotify:playlist:"))
        .or_else(|| uri.strip_prefix("spotify:artist:"))
        .or_else(|| uri.strip_prefix("spotify:show:"))
    {
        return id.len() == 22 && id.bytes().all(|b| b.is_ascii_alphanumeric());
    }
    uri.starts_with("spotify:user:") && uri.ends_with(":collection") && uri.len() <= 160
}

fn repeat_options(shuffle: bool, repeat: &str) -> Options {
    Options {
        shuffle,
        repeat: repeat == "context",
        repeat_track: repeat == "track",
    }
}

pub fn handle(line: &str, spirc: Option<&Spirc>) {
    let trimmed = line.trim_end();
    if let Some(rest) = trimmed.strip_prefix("playqueue_at|") {
        let mut parts = rest.splitn(4, '|');
        let Some(pos) = parts.next().and_then(|s| s.parse::<u32>().ok()) else { return; };
        let Some(index) = parts.next().and_then(|s| s.parse::<u32>().ok()) else { return; };
        let repeat = parts.next().unwrap_or("off");
        let Some(tracks) = parts.next() else { return; };
        let uris: Vec<String> = tracks.split(',').take(501).map(str::to_owned).collect();
        if !uris.is_empty() && uris.len() <= 500 && (index as usize) < uris.len()
            && uris.iter().all(|uri| valid_track_uri(uri))
        {
            if let Some(spirc) = spirc {
                let _ = spirc.load(LoadRequest::from_tracks(
                    uris,
                    LoadRequestOptions {
                        start_playing: true,
                        seek_to: pos,
                        playing_track: Some(PlayingTrack::Index(index)),
                        context_options: Some(LoadContextOptions::Options(repeat_options(false, repeat))),
                        ..Default::default()
                    },
                ));
            }
        }
        return;
    }
    if let Some(rest) = trimmed.strip_prefix("playcontext_at|") {
        let mut parts = rest.splitn(6, '|');
        let Some(pos) = parts.next().and_then(|s| s.parse::<u32>().ok()) else { return; };
        let shuffle = parts.next() == Some("1");
        let repeat = parts.next().unwrap_or("off");
        let offset_kind = parts.next().unwrap_or("");
        let offset_value = parts.next().unwrap_or("");
        let context_uri = parts.next().unwrap_or("");
        if !valid_context_uri(context_uri) {
            return;
        }
        let playing_track = match offset_kind {
            "index" => offset_value.parse::<u32>().ok().map(PlayingTrack::Index),
            "uri" if valid_track_uri(offset_value) => Some(PlayingTrack::Uri(offset_value.to_owned())),
            _ => None,
        };
        if let Some(spirc) = spirc {
            let _ = spirc.load(LoadRequest::from_context_uri(
                context_uri.to_owned(),
                LoadRequestOptions {
                    start_playing: true,
                    seek_to: pos,
                    playing_track,
                    context_options: Some(LoadContextOptions::Options(repeat_options(shuffle, repeat))),
                    ..Default::default()
                },
            ));
        }
        return;
    }
    if let Some(tracks) = trimmed.strip_prefix("playqueue|") {
        let uris: Vec<String> = tracks.split(',').take(501).map(str::to_owned).collect();
        if !uris.is_empty() && uris.len() <= 500
            && uris.iter().all(|uri| uri.strip_prefix("spotify:track:").is_some_and(|id|
                id.len() == 22 && id.bytes().all(|byte| byte.is_ascii_alphanumeric())))
        {
            if let Some(spirc) = spirc {
                let _ = spirc.load(LoadRequest::from_tracks(uris, LoadRequestOptions {
                    start_playing: true,
                    context_options: Some(LoadContextOptions::Options(Options::default())),
                    ..Default::default()
                }));
            }
        }
        return;
    }
    let Some((serial, tracks)) = trimmed.strip_prefix("editqueue|")
        .and_then(|fields| fields.split_once('|')) else { return; };
    let Ok(serial) = serial.parse::<u64>() else { return; };
    let result = spirc.and_then(|spirc| {
        spirc.edit_queue(tracks.split(',').take(501).map(str::to_owned).collect()).ok()
    });
    tokio::spawn(async move {
        let accepted = match result {
            Some(reply) => reply.await.unwrap_or(false),
            None => false,
        };
        let status = if accepted { "ok" } else { "rejected" };
        eprintln!("tonal-queue-result|{serial}|{status}");
    });
}
