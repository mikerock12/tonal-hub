//! Tonal: finds the exact track another device asked for, and keeps the songs
//! the guests of a Jam added while several devices change the same queue.
//!
//! Rule: a request that names a track plays that track or reports a failure.
//! It never falls back to the first track of the context, which is how a guest
//! used to hear a different song of the same artist.

use crate::{
    core::Error,
    model::RequestedTrack,
    protocol::{
        context_track::ContextTrack, player::ProvidedTrack, transfer_state::TransferState,
    },
    state::{
        ConnectState, SPOTIFY_MAX_NEXT_TRACKS_SIZE,
        context::{ContextType, StateContext},
        metadata::Metadata,
        provider::{IsProvider, Provider},
        tracks::IDENTIFIER_DELIMITER,
    },
};
use protobuf::MessageField;
use std::{
    collections::{HashMap, HashSet, VecDeque},
    time::{Duration, Instant},
};

/// An edit made on another device within this time may not know the last addition yet.
const RECENT_ADDITION: Duration = Duration::from_secs(8);
const QUEUE_HISTORY: usize = 16;
/// "Play now" of some devices is a queue edit followed by a plain skip
const WANTED_NEXT: Duration = Duration::from_secs(3);
/// Songs added by people are never cut to make room for context tracks.
const MAX_QUEUED_TRACKS: usize = 500;

fn hex_text(uid: &str) -> Option<String> {
    if uid.is_empty() || uid.len() % 2 != 0 || !uid.is_ascii() {
        return None;
    }
    let bytes = (0..uid.len())
        .step_by(2)
        .map(|i| u8::from_str_radix(&uid[i..i + 2], 16).ok())
        .collect::<Option<Vec<_>>>()?;
    String::from_utf8(bytes)
        .ok()
        .filter(|text| text.bytes().all(|b| b.is_ascii_graphic()))
}

/// In a Jam some apps send the uid once more encoded as hex text
/// (`6433…` instead of `d3…`, librespot #1849).
pub fn same_uid(a: &str, b: &str) -> bool {
    !a.is_empty()
        && (a == b
            || hex_text(a).is_some_and(|a| a == b)
            || hex_text(b).is_some_and(|b| b == a))
}

/// Contexts that only exist inside a player session. The service can't resolve
/// them: a Jam list answers 403, and the others aren't public addresses at all.
pub fn is_session_context(uri: &str) -> bool {
    matches!(uri, "" | "-" | "spotify:web-api" | "spotify:unknown") || is_jam_context(uri)
}

pub fn is_jam_context(uri: &str) -> bool {
    uri.starts_with("spotify:list:jam-list")
}

/// The uid names this very occurrence. Every device numbers its own queue `q0`, `q1`…,
/// so an uid that contradicts the uri belongs to a different song.
fn is_exactly(track: &ProvidedTrack, requested: &RequestedTrack) -> bool {
    requested.uid.as_deref().is_some_and(|uid| same_uid(&track.uid, uid))
        && requested.uri.as_deref().is_none_or(|uri| uri == track.uri)
}

/// The row that carries the uri for a request that only has an uid
pub fn find_row<'r>(rows: &'r [ContextTrack], requested: &RequestedTrack) -> Option<&'r ContextTrack> {
    let by_uid = requested.uid.as_deref().and_then(|uid| {
        rows.iter().find(|row| {
            row.uid.as_deref().is_some_and(|row| same_uid(row, uid))
                && match (requested.uri.as_deref(), row.uri.as_deref()) {
                    (Some(uri), Some(row)) => uri == row,
                    _ => true,
                }
        })
    });
    by_uid
        .or_else(|| {
            let uri = requested.uri.as_deref()?;
            rows.iter().find(|row| row.uri.as_deref() == Some(uri))
        })
        .filter(|row| row.uri.as_deref().is_some_and(|uri| !uri.is_empty()))
}

/// Position of the requested track. The index is only trusted when it doesn't
/// contradict the uri; a named track that isn't there stays unknown.
fn position_of<'t>(
    tracks: impl Iterator<Item = &'t ProvidedTrack> + Clone,
    requested: &RequestedTrack,
) -> Option<usize> {
    if let Some(uri) = requested.uri.as_deref() {
        let mut rows = tracks.enumerate().filter(|(_, track)| track.uri == uri);
        return rows
            .clone()
            .find(|(i, track)| {
                requested.uid.as_deref().is_some_and(|uid| same_uid(&track.uid, uid))
                    || (requested.uid.is_none() && requested.index == Some(*i))
            })
            .or_else(|| rows.clone().find(|(i, _)| requested.index == Some(*i)))
            .or_else(|| rows.next())
            .map(|(i, _)| i);
    }

    let uid = requested.uid.as_deref()?;
    tracks.clone().position(|track| same_uid(&track.uid, uid))
}

impl StateContext {
    pub fn position_of(&self, requested: &RequestedTrack) -> Option<usize> {
        position_of(self.tracks.iter(), requested)
    }

    /// The last resort: the uids of an album can differ between devices, its order doesn't.
    /// Next to an uid a zero only means "not given", it isn't a choice of the first track.
    pub fn index_of(&self, requested: &RequestedTrack) -> Option<usize> {
        requested.index.filter(|index| {
            requested.uri.is_none()
                && *index < self.tracks.len()
                && (requested.uid.is_none() || *index > 0)
        })
    }
}

impl ConnectState {
    /// Every track this device published recently
    fn known_tracks(&self) -> Vec<&ProvidedTrack> {
        let player = self.player();
        let contexts = [ContextType::Default, ContextType::Autoplay]
            .into_iter()
            .filter_map(|ty| self.get_context(ty).ok())
            .flat_map(|ctx| ctx.tracks.iter());
        player
            .track
            .as_ref()
            .into_iter()
            .chain(player.next_tracks.iter())
            .chain(player.prev_tracks.iter())
            .chain(contexts)
            .filter(|track| !track.uid.starts_with(IDENTIFIER_DELIMITER))
            .collect()
    }

    fn known_track(&self, requested: &RequestedTrack) -> Option<ProvidedTrack> {
        let rows = self.known_tracks();
        let position = position_of(rows.iter().copied(), requested)?;
        Some(rows[position].clone())
    }

    /// The occurrence that has the requested uid, without contradicting the uri
    pub fn known_occurrence(&self, requested: &RequestedTrack) -> Option<ProvidedTrack> {
        self.known_tracks()
            .into_iter()
            .find(|track| is_exactly(track, requested))
            .cloned()
    }

    /// Plays a track of the running session. Returns false when it isn't known and
    /// `outside` doesn't provide it; nothing has changed in that case.
    ///
    /// Songs from the queue that weren't chosen stay in the queue.
    pub fn jump_to(
        &mut self,
        requested: &RequestedTrack,
        outside: Option<ProvidedTrack>,
    ) -> Result<bool, Error> {
        let next = self.next_tracks().iter().position(|t| is_exactly(t, requested));
        let is_current = self.current_track(|t| {
            t.as_ref()
                .is_some_and(|t| position_of(std::iter::once(t), requested).is_some())
        });
        if next.is_none() && is_current {
            return Ok(true);
        }

        if let Some(position) = next.or_else(|| position_of(self.next_tracks().iter(), requested)) {
            if self.repeat_track() {
                self.set_repeat_track(false);
            }
            self.current_to_prev();
            let mut rows = std::mem::take(self.next_tracks_mut());
            let selected = rows.remove(position);
            let mut kept = Vec::with_capacity(rows.len());
            for (i, row) in rows.into_iter().enumerate() {
                if i >= position || selected.is_queue() || row.is_queue() {
                    kept.push(row)
                } else if !row.is_unavailable() {
                    self.push_prev(row)
                }
            }
            *self.next_tracks_mut() = kept;
            self.fill_up_next_tracks()?;
            self.make_current(selected);
            return Ok(true);
        }

        let index = self
            .get_context(ContextType::Default)
            .ok()
            .and_then(|ctx| position_of(ctx.tracks.iter(), requested));
        if let Some(index) = index {
            self.set_repeat_track(false);
            self.set_active_context(ContextType::Default);
            self.set_current_track(index)?;
            self.reset_playback_to_position(Some(index))?;
            return Ok(true);
        }

        let Some(track) = outside.or_else(|| self.known_track(requested)) else {
            return Ok(false);
        };
        self.set_repeat_track(false);
        self.current_to_prev();
        self.set_outside_track(track);
        self.fill_up_next_tracks()?;
        self.update_restrictions();
        Ok(true)
    }

    fn current_to_prev(&mut self) {
        if let Some(old) = self.player_mut().track.take() {
            if old.is_context() || old.is_autoplay() {
                self.push_prev(old)
            }
        }
    }

    /// Makes a track current that isn't part of the loaded context
    pub fn set_outside_track(&mut self, mut track: ProvidedTrack) {
        if !track.is_queue() {
            track.set_provider(Provider::Context);
        }
        track.remove_context_index();
        self.player_mut().index = MessageField::none();
        self.set_transferred_track(track);
    }

    /// Another device numbered this track: its uid must not stand for a song of our queue too
    pub fn set_transferred_track(&mut self, mut track: ProvidedTrack) {
        if self.next_tracks().iter().any(|t| t.uid == track.uid) {
            track.uid = self.next_queue_uid();
        }
        self.set_track(track);
    }

    /// A number for the queue that neither the current nor a following track has
    pub(super) fn next_queue_uid(&mut self) -> String {
        loop {
            let uid = format!("q{}", self.queue_count);
            self.queue_count += 1;
            let taken = self.current_track(|t| t.uid == uid)
                || self.next_tracks().iter().any(|t| t.uid == uid);
            if !taken {
                return uid;
            }
        }
    }

    /// Continues with the context without replacing a current track that isn't in it
    pub fn continue_from_context(&mut self, index: Option<usize>) -> Result<(), Error> {
        if index.is_some() || self.current_track(MessageField::is_none) {
            return self.reset_playback_to_position(index);
        }
        self.player_mut().index = MessageField::none();
        self.clear_prev_track();
        self.fill_after(0)?;
        self.unanchored = true;
        Ok(())
    }

    pub(super) fn fill_after(&mut self, next_index: usize) -> Result<(), Error> {
        self.update_context_index(self.active_context, next_index)?;
        self.fill_up_context = self.active_context;
        self.clear_next_tracks();
        self.fill_up_next_tracks()?;
        self.update_restrictions();
        Ok(())
    }

    /// Rebuilds the following tracks after shuffle or repeat changed. A guest's song
    /// from the queue has no place in the context: continue where the context stopped.
    pub fn continue_after_current(&mut self) -> Result<(), Error> {
        let ctx = self.get_context(ContextType::Default)?;
        let index = self.current_track(|current| {
            let current = current.as_ref()?;
            current
                .get_context_index()
                .filter(|i| ctx.tracks.get(*i).is_some_and(|t| t.uri == current.uri))
                .or_else(|| position_of(ctx.tracks.iter(), &current.into()))
        });
        if index.is_some() {
            return self.reset_playback_to_position(index);
        }
        let previous = self
            .prev_tracks()
            .iter()
            .rev()
            .find_map(|track| position_of(ctx.tracks.iter(), &track.into()));
        self.active_context = ContextType::Default;
        self.fill_after(previous.map_or(0, |index| index + 1))
    }

    /// Index of a directly requested track, once later pages of the context contain it
    pub fn pending_anchor(&self) -> Option<usize> {
        if !self.unanchored || self.active_context != ContextType::Default {
            return None;
        }
        let ctx = self.get_context(ContextType::Default).ok()?;
        self.current_track(|t| position_of(ctx.tracks.iter(), &t.as_ref()?.into()))
    }

    /// Removes the surplus after an insertion. The context is wound back, so the
    /// removed tracks come again later instead of being lost.
    pub(super) fn trim_next_tracks(&mut self) {
        while self.next_tracks().len() > SPOTIFY_MAX_NEXT_TRACKS_SIZE {
            let Some(last) = self.next_tracks().iter().rposition(|t| !t.is_queue()) else {
                self.next_tracks_mut().truncate(MAX_QUEUED_TRACKS);
                return;
            };
            let removed = self.next_tracks_mut().remove(last);
            let position = self
                .get_context(self.fill_up_context)
                .ok()
                .and_then(|ctx| ctx.tracks.iter().rposition(|t| t.uid == removed.uid));
            if let Some(position) = position {
                let _ = self.update_context_index(self.fill_up_context, position);
            }
        }
    }

    pub(super) fn queue_uids(&self) -> Vec<String> {
        self.next_tracks()
            .iter()
            .filter(|t| t.is_queue())
            .map(|t| t.uid.clone())
            .collect()
    }

    pub(super) fn remember_addition(&mut self, uid: &str) {
        self.recent_queue.retain(|(_, at)| at.elapsed() < RECENT_ADDITION);
        self.recent_queue.push((uid.to_owned(), Instant::now()));
    }

    pub(super) fn remember_queue_revision(&mut self) {
        let revision = self.player().queue_revision.clone();
        let uids = self.queue_uids();
        self.queue_history.retain(|(known, _)| *known != revision);
        self.queue_history.push_back((revision, uids));
        while self.queue_history.len() > QUEUE_HISTORY {
            self.queue_history.pop_front();
        }
    }

    /// Queue items the author of an edit can't have seen: added after the revision the
    /// edit is based on or, for an unknown revision, just now.
    pub(super) fn concurrent_additions(
        &self,
        revision: &str,
        edited: &[ProvidedTrack],
    ) -> Vec<ProvidedTrack> {
        if revision == self.player().queue_revision {
            return Vec::new();
        }
        let base = self
            .queue_history
            .iter()
            .find(|(known, _)| known == revision)
            .map(|(_, uids)| uids);
        self.next_tracks()
            .iter()
            .filter(|track| track.is_queue())
            .filter(|track| match base {
                Some(base) => !base.contains(&track.uid),
                None => self.recently_added(&track.uid),
            })
            .filter(|track| {
                !edited.iter().any(|e| {
                    e.uri == track.uri || (e.uri.is_empty() && e.uid == track.uid)
                })
            })
            .cloned()
            .collect()
    }

    fn recently_added(&self, uid: &str) -> bool {
        self.recent_queue
            .iter()
            .any(|(known, at)| known == uid && at.elapsed() < RECENT_ADDITION)
    }

    /// Queue items added a moment ago that an edit made in this app doesn't contain
    pub fn unseen_additions(&self, edited: &[String]) -> Vec<ProvidedTrack> {
        self.next_tracks()
            .iter()
            .filter(|t| t.is_queue() && self.recently_added(&t.uid) && !edited.contains(&t.uri))
            .cloned()
            .collect()
    }

    /// Keeps the uid of every occurrence in an edited list. The other devices still show
    /// the previous list for a moment and select from it by uid.
    pub fn with_known_uids(&self, uris: Vec<String>) -> Vec<ContextTrack> {
        let mut known: HashMap<&str, VecDeque<&str>> = HashMap::new();
        let context = self
            .get_context(ContextType::Default)
            .ok()
            .into_iter()
            .flat_map(|ctx| ctx.tracks.iter());
        let mut seen = HashSet::new();
        for track in self
            .current_track(|t| t.as_ref())
            .into_iter()
            .chain(self.next_tracks().iter())
            .chain(context)
        {
            if !track.uid.is_empty() && seen.insert(track.uid.as_str()) {
                known.entry(&track.uri).or_default().push_back(&track.uid);
            }
        }
        uris.into_iter()
            .map(|uri| ContextTrack {
                uid: known
                    .get_mut(uri.as_str())
                    .and_then(|uids| uids.pop_front())
                    .map(str::to_owned),
                uri: Some(uri),
                ..Default::default()
            })
            .collect()
    }

    #[cfg(test)]
    pub fn set_next_uid(&mut self, index: usize, uid: &str) {
        self.next_tracks_mut()[index].uid = uid.to_owned();
    }

    /// The chosen queue item is played now, so it leaves the queue
    pub fn take_queued(&mut self, requested: &RequestedTrack) {
        self.next_tracks_mut()
            .retain(|t| !(t.is_queue() && is_exactly(t, requested)));
    }

    /// Remembers what the author of a late edit put first: songs they had not seen yet are
    /// kept before it, but the skip that follows is meant for their own song.
    pub(super) fn remember_wanted_next(&mut self, known: &[String]) {
        self.wanted_next = self
            .next_tracks()
            .first()
            .filter(|t| t.is_queue() && !known.contains(&t.uid))
            .map(|t| (t.uid.clone(), Instant::now()));
    }

    pub fn take_wanted_next(&mut self) -> Option<RequestedTrack> {
        let (uid, at) = self.wanted_next.take()?;
        let track = self.next_tracks().iter().find(|t| t.uid == uid)?;
        (at.elapsed() < WANTED_NEXT).then(|| track.into())
    }

    /// An explicit choice is loaded again, even if it failed a moment ago
    pub fn forget_unavailable(&mut self) {
        let uri = self.current_track(|t| t.uri.clone());
        self.unavailable_uri.retain(|unavailable| *unavailable != uri);
    }

    /// Puts the missed additions before the item of the late edit: they came first.
    pub(super) fn insert_missed(&mut self, missed: Vec<ProvidedTrack>, known: &[String]) {
        let at = self
            .next_tracks()
            .iter()
            .take_while(|t| t.is_queue() && known.contains(&t.uid))
            .count();
        let next_tracks = self.next_tracks_mut();
        next_tracks.splice(at..at, missed);
        self.trim_next_tracks();
    }

    /// Adds the queue of a transferred session without repeating what is already queued
    pub fn merge_transfer_queue(&mut self, transfer: &TransferState) {
        let mut existing = self
            .next_tracks()
            .iter()
            .filter(|t| t.is_queue())
            .map(|t| (t.uid.clone(), t.uri.clone()))
            .collect::<Vec<_>>();
        let playing_queue = self.plays_queue_head(transfer);
        // if we are currently playing from the queue, the first item is the current track
        for track in transfer.queue.tracks.iter().skip(playing_queue.into()) {
            let queued = match self.context_to_provided_track(
                track,
                Some(self.context_uri()),
                None,
                None,
                Some(Provider::Queue),
            ) {
                Ok(queued) => queued,
                Err(why) => {
                    warn!("queued track of the transfer can't be used: {why}");
                    continue;
                }
            };
            let position = existing
                .iter()
                .position(|(uid, uri)| *uid == queued.uid && *uri == queued.uri)
                .or_else(|| existing.iter().position(|(_, uri)| *uri == queued.uri));
            if let Some(position) = position {
                existing.remove(position);
            } else {
                self.add_to_queue(queued, false);
            }
        }
    }

    /// A Jam can send its queue as part of the context, with an empty queue.
    /// The same song must not be played twice then.
    pub fn drop_queued_in(&mut self, rows: &[ContextTrack]) {
        let mut uris = rows.iter().filter_map(|t| t.uri.as_deref()).collect::<Vec<_>>();
        self.next_tracks_mut().retain(|track| {
            let position = track
                .is_queue()
                .then(|| uris.iter().position(|uri| *uri == track.uri))
                .flatten();
            if let Some(position) = position {
                uris.swap_remove(position);
            }
            position.is_none()
        });
    }
}
