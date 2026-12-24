//! Tonal: how a play, skip or transfer request selects its track. Shared by the
//! Android and the Windows build (see packaging/prepare-librespot-windows.py).

use super::*;
use crate::{
    core::dealer::protocol::{PlayCommand, TransferOptions},
    model::RequestedTrack,
    protocol::{context_track::ContextTrack, player::ProvidedTrack},
    state::locate::{find_row, is_jam_context, is_session_context},
};

const WEB_API_URI: &str = "spotify:web-api";
/// Further pages that are loaded for a track that is only known by its uid
const MAX_EXTRA_PAGES: usize = 6;
const PAGE_TIMEOUT: Duration = Duration::from_secs(4);

/// `retain_original` is what a Jam sends when only its queue or members changed
pub(super) fn retains_session(options: &TransferOptions, session_id: &str) -> bool {
    options
        .retain_session
        .as_deref()
        .is_some_and(|s| s == "true" || s == "retain_original" || s == session_id)
}

fn page_rows(context: &Context) -> Vec<ContextTrack> {
    context
        .pages
        .iter()
        .flat_map(|page| page.tracks.iter())
        .filter(|t| {
            t.uri.as_deref().is_some_and(|uri| !uri.is_empty())
                || t.gid.as_deref().is_some_and(|gid| !gid.is_empty())
        })
        .cloned()
        .collect()
}

/// Position of the transferred track right now
fn transfer_position(position: Option<i32>, paused: bool, timestamp: i64, now: i64) -> u32 {
    let position = i64::from(position.unwrap_or_default()).max(0);
    // a missing or skewed clock must not reject the track or start it far off
    let elapsed = now.saturating_sub(timestamp);
    let elapsed = if paused || position == 0 || timestamp <= 0 || !(0..=3_600_000).contains(&elapsed) {
        0
    } else {
        elapsed
    };
    (position + elapsed).try_into().unwrap_or_default()
}

impl SpircTask {
    pub(super) async fn handle_play_command(&mut self, play: PlayCommand) -> Result<(), Error> {
        if !self.connect_state.is_active() {
            self.handle_activate()
        }

        let rows = page_rows(&play.context);
        let requested = play
            .options
            .skip_to
            .map(RequestedTrack::from)
            .filter(|requested| !requested.is_empty());

        let context = match play.context.uri.filter(|uri| !uri.is_empty() && uri != "-") {
            Some(uri) => PlayContext::Uri(uri),
            // a new list of songs, for example from the web api
            None if !rows.is_empty() => {
                PlayContext::Tracks(rows.iter().filter_map(|t| t.uri.clone()).collect())
            }
            None => match requested.as_ref().and_then(|r| r.uri.clone()) {
                Some(uri) => PlayContext::Tracks(vec![uri]),
                None => Err(SpircError::NoUri("context"))?,
            },
        };

        let context_options = play
            .options
            .player_options_override
            .map(Into::into)
            .map(LoadContextOptions::Options);

        self.handle_load(
            LoadRequest {
                context,
                options: LoadRequestOptions {
                    start_playing: true,
                    seek_to: play.options.seek_to.unwrap_or_default(),
                    playing_track: None,
                    context_options,
                    keep_playing_track: false,
                },
            },
            (!rows.is_empty()).then(|| rows.into()),
            requested,
        )
        .await?;

        self.connect_state.set_origin(play.play_origin);
        Ok(())
    }

    /// `skip_next` with a track is a tap on an entry of the queue
    pub(super) fn handle_skip_to(&mut self, track: Option<ProvidedTrack>) -> Result<(), Error> {
        let requested = track
            .as_ref()
            .map(RequestedTrack::from)
            .filter(RequestedTrack::names_track);
        let Some(requested) = requested else {
            return self.handle_next(None);
        };
        let start_playing = matches!(
            self.play_status,
            SpircPlayStatus::Playing { .. } | SpircPlayStatus::LoadingPlay { .. }
        );
        let outside = track.filter(|t| SpotifyUri::from_uri(&t.uri).is_ok());
        if !self.connect_state.jump_to(&requested, outside)? {
            debug!("skip: unknown track, continuing with the next one");
            return self.handle_next(None);
        }
        self.play_selected(start_playing, 0)
    }

    fn play_selected(&mut self, start_playing: bool, position_ms: u32) -> Result<(), Error> {
        let _ = self.take_buffer_recovery();
        self.add_autoplay_resolving_when_required();
        self.load_track(start_playing, position_ms)
    }

    pub(super) async fn handle_load(
        &mut self,
        cmd: LoadRequest,
        page: Option<ContextPage>,
        requested: Option<RequestedTrack>,
    ) -> Result<(), Error> {
        let rows = page.as_ref().map(|p| p.tracks.clone()).unwrap_or_default();
        let mut requested = requested
            .or_else(|| cmd.options.playing_track.clone().map(Into::into))
            .filter(|requested| !requested.is_empty());

        // an uid says nothing outside of the list it was made for: look up its uri in the
        // tracks of the command and in our own queue before anything is replaced
        let mut known_uid = false;
        if let Some(requested) = requested.as_mut().filter(|r| r.names_track()) {
            if let Some(row) = find_row(&rows, requested) {
                requested.uri = row.uri.clone();
            }
            let known = self.connect_state.known_track(&RequestedTrack {
                uri: None,
                index: None,
                ..requested.clone()
            });
            known_uid = known.is_some();
            if requested.uri.is_none() {
                requested.uri = known.map(|track| track.uri);
            }
        }

        if let PlayContext::Uri(ref uri) = cmd.context {
            if is_session_context(uri) {
                let same_list = self.connect_state.context_uri() == uri;
                // the list of the session is the queue of this device: just move within it
                if (same_list || is_jam_context(uri))
                    && self.connect_state.is_active()
                    && self.connect_state.get_context(ContextType::Default).is_ok()
                {
                    let selected = match requested.as_ref() {
                        Some(requested) if requested.names_track() => {
                            let outside = self.outside_track(requested, &rows).ok();
                            (known_uid || rows.len() <= 1)
                                && self.connect_state.jump_to(requested, outside)?
                        }
                        // a position only means something in the list it was counted in
                        Some(requested) => {
                            same_list && rows.is_empty() && self.select_index(requested.index)?
                        }
                        None => rows.is_empty() && self.select_index(Some(0))?,
                    };
                    if selected {
                        return self
                            .play_selected(cmd.options.start_playing, cmd.options.seek_to);
                    }
                }
            }
        }

        // nothing below may leave the player without its queue when the request fails
        let previous = (self.connect_state.clone(), self.transfer_state.take());
        let audible_uri = self.connect_state.current_track(|t| t.uri.clone());
        let pending_recovery = self.take_buffer_recovery();

        let options = cmd.options;
        if let Err(why) = self
            .select_from_context(cmd.context, page, rows, requested, &options)
            .await
        {
            (self.connect_state, self.transfer_state) = previous;
            self.restore_buffer_recovery(pending_recovery);
            return Err(why);
        }

        let keep_audible = options.keep_playing_track
            && !audible_uri.is_empty()
            && self.connect_state.current_track(|t| t.uri == audible_uri)
            && matches!(
                self.play_status,
                SpircPlayStatus::Playing { .. } | SpircPlayStatus::Paused { .. }
            );
        if keep_audible {
            // Tonal: a reordered queue must not stop, refetch or seek the
            // track that is already audible. Only the following order changes.
            self.restore_buffer_recovery(pending_recovery);
            let position = self.position();
            self.connect_state
                .update_position(position, self.now_ms());
            self.refresh_preload();
            if options.start_playing {
                self.handle_play();
            }
            self.connect_state.set_status(&self.play_status);
            Ok(())
        } else if self.connect_state.current_track(MessageField::is_some) {
            self.load_track(options.start_playing, options.seek_to)
        } else {
            info!("No active track, stopping");
            self.handle_stop();
            Ok(())
        }
    }

    async fn select_from_context(
        &mut self,
        context: PlayContext,
        page: Option<ContextPage>,
        rows: Vec<ContextTrack>,
        requested: Option<RequestedTrack>,
        options: &LoadRequestOptions,
    ) -> Result<(), Error> {
        self.connect_state.reset_context(match context {
            PlayContext::Uri(ref uri) => ResetContext::WhenDifferent(uri),
            _ => ResetContext::Completely,
        });
        self.connect_state.reset_options();

        let autoplay = matches!(options.context_options, Some(LoadContextOptions::Autoplay));
        match context {
            PlayContext::Uri(uri) if is_session_context(&uri) => {
                self.context_resolver.clear();
                self.load_context_from_request(&rows, requested.as_ref())?
            }
            PlayContext::Uri(uri) => {
                self.load_context_from_uri(uri, requested.as_ref(), page.as_ref(), autoplay)
                    .await?;
                if self.connect_state.get_context(ContextType::Default).is_err() {
                    // the page of the command or the track itself still plays
                    self.load_context_from_request(&rows, requested.as_ref())?
                }
            }
            PlayContext::Tracks(tracks) => {
                self.context_resolver.clear();
                self.load_context_from_tracks(tracks)?
            }
        }

        self.connect_state.set_active_context(ContextType::Default);

        // for play commands with skip by uid, the context of the command contains
        // tracks with uri and uid, so we merge the new context with the resolved/existing context
        self.connect_state.merge_context(page);

        let position = match requested {
            None => None,
            Some(ref requested) => {
                let position = self.locate_requested(requested, &rows).await?;
                if position.is_none() && requested.uri.is_none() {
                    warn!("requested track {requested:?} is not part of the context");
                    return Err(Error::not_found("requested track is not part of the context"));
                }
                position
            }
        };

        // load here, so that we clear the queue only after we definitely retrieved a new context
        self.connect_state.clear_next_tracks();
        self.connect_state.clear_restrictions();
        if let Some(ref requested) = requested {
            self.connect_state.take_queued(requested);
        }

        let mut shuffle = false;
        if let Some(LoadContextOptions::Options(ref options)) = options.context_options {
            debug!(
                "loading with shuffle: <{}>, repeat track: <{}> context: <{}>",
                options.shuffle, options.repeat, options.repeat_track
            );
            shuffle = options.shuffle;
            self.connect_state.set_shuffle(options.shuffle);
            self.connect_state.set_repeat_context(options.repeat);
            self.connect_state.set_repeat_track(options.repeat_track);
        }

        debug!("play track <{requested:?}> at {position:?}");
        match (position, requested.as_ref()) {
            (Some(index), _) => self.connect_state.set_current_track(index)?,
            (None, Some(requested)) => {
                // exactly the chosen song, even if this context (or its first page) lacks it
                let track = self.outside_track(requested, &rows)?;
                self.connect_state.set_outside_track(track)
            }
            (None, None) if shuffle => self.connect_state.set_current_track_random()?,
            (None, None) => self.connect_state.set_current_track(0)?,
        }

        if !shuffle {
            let index = position.or(requested.is_none().then_some(0));
            self.connect_state.continue_from_context(index)?;
        } else if self.context_resolver.has_next() {
            self.connect_state.update_queue_revision();
            return Ok(());
        } else {
            self.connect_state.shuffle_new()?;
        }
        self.add_autoplay_resolving_when_required();
        Ok(())
    }

    /// Looks for the track in the context, in its next pages and in the page of the command
    async fn locate_requested(
        &mut self,
        requested: &RequestedTrack,
        rows: &[ContextTrack],
    ) -> Result<Option<usize>, Error> {
        let position = |task: &Self| {
            task.connect_state
                .get_context(ContextType::Default)
                .map(|ctx| ctx.position_of(requested))
        };
        let mut index = position(self)?;
        // without an uri there is nothing to play until the page with the uid arrived
        for _ in 0..MAX_EXTRA_PAGES {
            if index.is_some() || requested.uri.is_some() || !self.context_resolver.has_next() {
                break;
            }
            let next = self.context_resolver.get_next_context(Vec::new);
            let Ok(next) = tokio::time::timeout(PAGE_TIMEOUT, next).await else {
                break;
            };
            self.handle_next_context(next);
            index = position(self)?;
        }
        // the controller showed another list than the one we got: play the list it showed
        if index.is_none()
            && rows.len() > 1
            && !self.context_resolver.has_next()
            && find_row(rows, requested).is_some()
        {
            self.load_context_from_tracks(rows.to_vec())?;
            index = position(self)?;
        }
        if index.is_none() {
            index = self
                .connect_state
                .get_context(ContextType::Default)?
                .index_of(requested);
        }
        Ok(index)
    }

    fn select_index(&mut self, index: Option<usize>) -> Result<bool, Error> {
        let len = self
            .connect_state
            .get_context(ContextType::Default)
            .map(|ctx| ctx.tracks.len())?;
        let Some(index) = index.filter(|index| *index < len) else {
            return Ok(false);
        };
        self.connect_state.set_active_context(ContextType::Default);
        self.connect_state.set_current_track(index)?;
        self.connect_state.reset_playback_to_position(Some(index))?;
        Ok(true)
    }

    fn outside_track(
        &self,
        requested: &RequestedTrack,
        rows: &[ContextTrack],
    ) -> Result<ProvidedTrack, Error> {
        let row = find_row(rows, requested)
            .cloned()
            .unwrap_or_else(|| ContextTrack {
                uri: requested.uri.clone(),
                uid: requested.uid.clone(),
                ..Default::default()
            });
        self.connect_state.context_to_provided_track(
            &row,
            Some(self.connect_state.context_uri()),
            None,
            None,
            None,
        )
    }

    fn load_context_from_request(
        &mut self,
        rows: &[ContextTrack],
        requested: Option<&RequestedTrack>,
    ) -> Result<(), Error> {
        if !rows.is_empty() {
            self.load_context_from_tracks(rows.to_vec())
        } else if let Some(uri) = requested.and_then(|requested| requested.uri.clone()) {
            self.load_context_from_tracks(vec![uri])
        } else {
            Err(SpircError::NoData)?
        }
    }

    async fn load_context_from_uri(
        &mut self,
        context_uri: String,
        requested: Option<&RequestedTrack>,
        page: Option<&ContextPage>,
        autoplay: bool,
    ) -> Result<(), Error> {
        if !self.connect_state.is_active() {
            self.handle_activate();
        }

        let update_context = if autoplay {
            ContextType::Autoplay
        } else {
            ContextType::Default
        };

        self.connect_state.set_active_context(update_context);

        // a search can't be resolved, but the chosen result can
        let fallback = ConnectState::valid_resolve_uri(&context_uri)
            .or(requested.and_then(|requested| requested.uri.as_deref()))
            .or(ConnectState::find_valid_uri(None, page));
        let Some(fallback) = fallback else {
            return Err(SpircError::InvalidUri(context_uri).into());
        };

        if self.connect_state.context_uri() == &context_uri
            && fallback == context_uri
            && self.connect_state.get_context(update_context).is_ok()
        {
            debug!("context <{context_uri}> didn't change, no resolving required")
        } else {
            debug!("resolving context for load command");
            self.context_resolver.clear();
            self.context_resolver.add_requested(ResolveContext::from_uri(
                &context_uri,
                fallback,
                update_context,
                ContextAction::Replace,
            ));
            let context = self.context_resolver.get_next_context(Vec::new).await;
            self.handle_next_context(context);
        }

        Ok(())
    }

    fn load_context_from_tracks(&mut self, tracks: impl Into<ContextPage>) -> Result<(), Error> {
        let ctx = Context {
            // by providing values for uri/url the player in the official client's isn't frozen
            uri: Some(WEB_API_URI.into()),
            url: Some(format!("context://{WEB_API_URI}")),
            pages: vec![tracks.into()],
            ..Default::default()
        };

        let _ = self
            .connect_state
            .update_context(ctx, ContextType::Default)?;

        Ok(())
    }

    /// A transfer hands over a whole session: another device gives us the playback, or
    /// a Jam sends its changed queue back to the host (`retain_session`).
    pub(super) fn handle_transfer(
        &mut self,
        transfer: TransferState,
        retain_session: bool,
    ) -> Result<(), Error> {
        let active = self.connect_state.is_active();
        let old_uri = self.connect_state.current_track(|t| t.uri.clone());
        let incoming = self
            .connect_state
            .current_track_from_transfer(&transfer)
            .inspect_err(|why| warn!("didn't find initial track: {why}"))
            .ok();
        let same_track = !old_uri.is_empty()
            && incoming.as_ref().is_some_and(|track| track.uri == old_uri);
        let retained = retain_session && active;
        // The uids of a Jam change with every update, so the uri decides.
        let keep = retained && same_track && !matches!(self.play_status, SpircPlayStatus::Stopped);
        let kept_position = if keep { self.position() } else { 0 };
        // the update a Jam sends when somebody leaves must not start a stopped player
        let is_playing = !transfer.playback.is_paused() && !(retained && same_track);
        let position = transfer_position(
            transfer.playback.position_as_of_timestamp,
            transfer.playback.is_paused(),
            transfer.playback.timestamp.unwrap_or_default(),
            self.now_ms(),
        );

        let rows = page_rows(&transfer.current_session.context);
        let ctx_uri = transfer
            .current_session
            .context
            .uri
            .clone()
            .filter(|uri| !is_session_context(uri));

        let own_list = ctx_uri.is_none()
            && active
            && (retain_session || same_track)
            && rows.len() <= 1
            && self.connect_state.get_context(ContextType::Default).is_ok();

        if own_list {
            // The Jam only knows its current track. Our queue is the complete one.
            self.connect_state.merge_transfer_queue(&transfer);
            if let Some(track) = incoming.filter(|_| !same_track) {
                self.connect_state
                    .jump_to(&RequestedTrack::from(&track), Some(track))?;
            }
        } else {
            self.replace_with_transfer(transfer, ctx_uri, rows, incoming, retained)?;
        }

        if keep {
            // The current pause/play state wins over the transferred snapshot.
            // Updating the following tracks never seeks or restarts this decoder.
            self.connect_state
                .update_position(kept_position, self.now_ms());
            self.connect_state.set_status(&self.play_status);
            // A Jam guest's track may now be next: preload it instead of the old one.
            self.refresh_preload();
            self.update_state = true;
            Ok(())
        } else {
            let _ = self.take_buffer_recovery();
            self.load_track(is_playing, position)
        }
    }

    fn replace_with_transfer(
        &mut self,
        mut transfer: TransferState,
        mut ctx_uri: Option<String>,
        rows: Vec<ContextTrack>,
        incoming: Option<ProvidedTrack>,
        retained: bool,
    ) -> Result<(), Error> {
        if ctx_uri.is_none() && rows.is_empty() && incoming.is_none() {
            Err(SpircError::NoData)?
        }

        self.transfer_state = None;
        self.connect_state.reset_context(
            ctx_uri
                .as_deref()
                .map(ResetContext::WhenDifferent)
                .unwrap_or(ResetContext::Completely),
        );
        if let Some(track) = incoming {
            debug!("found initial track <{}>", track.uri);
            self.connect_state.set_track(track)
        }

        let autoplay = self.connect_state.current_track(|t| t.is_autoplay());
        if autoplay {
            ctx_uri = ctx_uri.map(|c| c.replace("station:", ""));
        }
        let fallback = self.connect_state.current_track(|t| t.uri.clone());

        match ctx_uri {
            Some(ref uri) => self
                .context_resolver
                .add_requested(ResolveContext::from_uri(
                    uri.clone(),
                    &fallback,
                    ContextType::Default,
                    ContextAction::Replace,
                )),
            None => {
                self.context_resolver.clear();
                if retained {
                    // the songs of the guests can arrive as part of this list
                    self.connect_state.drop_queued_in(&rows);
                }
                self.load_transferred_rows(rows.clone())?;
            }
        }

        self.handle_activate();
        let label = ctx_uri.clone().unwrap_or(WEB_API_URI.to_owned());
        self.connect_state
            .handle_initial_transfer(&mut transfer, Some(label));
        // the tracks of the session are the fallback if its context can't be resolved
        if let Some(session) = transfer.current_session.as_mut() {
            session.context = MessageField::some(Context {
                pages: vec![rows.into()],
                ..Default::default()
            });
        }

        let Some(ctx_uri) = ctx_uri else {
            self.connect_state.active_context = ContextType::Default;
            self.connect_state.finish_transfer(transfer)?;
            self.add_autoplay_resolving_when_required();
            return Ok(());
        };

        // adjust active context, so resolve knows for which context it should set up the state
        self.connect_state.active_context = if autoplay {
            debug!("currently in autoplay context, async resolving autoplay for {ctx_uri}");
            self.context_resolver
                .add_requested(ResolveContext::from_uri(
                    ctx_uri,
                    fallback,
                    ContextType::Autoplay,
                    ContextAction::Replace,
                ));
            ContextType::Autoplay
        } else {
            ContextType::Default
        };
        self.transfer_state = Some(transfer);
        Ok(())
    }

    fn load_transferred_rows(&mut self, rows: Vec<ContextTrack>) -> Result<(), Error> {
        if rows.is_empty() {
            let current = self.connect_state.current_track(|t| t.uri.clone());
            self.load_context_from_tracks(vec![current])
        } else {
            self.load_context_from_tracks(rows)
        }
    }

    /// A context that can't be resolved (a private list, a lost connection) used to leave
    /// the transfer unfinished: the transferred queue never appeared.
    pub(super) fn finish_unresolved_transfer(&mut self) -> bool {
        if self.context_resolver.has_next() {
            return false;
        }
        let Some(transfer) = self.transfer_state.take() else {
            return false;
        };
        if self.connect_state.get_context(ContextType::Default).is_err() {
            let rows = page_rows(&transfer.current_session.context);
            if let Err(why) = self.load_transferred_rows(rows) {
                error!("no tracks left for the transfer: {why}");
                return false;
            }
        }
        self.connect_state.active_context = ContextType::Default;
        if let Err(why) = self.connect_state.finish_transfer(transfer) {
            error!("finishing the transfer failed: {why}");
        }
        self.refresh_preload();
        true
    }
}

#[cfg(test)]
#[path = "jam_tests.rs"]
mod jam_tests;

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_skewed_clock_never_rejects_a_transfer() {
        assert_eq!(transfer_position(Some(5_000), false, 1_000_000, 1_002_000), 7_000);
        assert_eq!(transfer_position(Some(5_000), true, 1_000_000, 1_002_000), 5_000);
        assert_eq!(transfer_position(Some(5_000), false, 1_002_000, 1_000_000), 5_000);
        assert_eq!(transfer_position(Some(5_000), false, 0, i64::MAX), 5_000);
        assert_eq!(transfer_position(Some(-1), false, 1, 2), 0);
        assert_eq!(transfer_position(None, false, 1, 2), 0);
    }

    #[test]
    fn only_a_session_update_retains_the_session() {
        let options = |value: &str| TransferOptions {
            retain_session: Some(value.to_owned()),
            ..Default::default()
        };
        assert!(retains_session(&options("retain_original"), "own"));
        assert!(retains_session(&options("true"), "own"));
        assert!(retains_session(&options("own"), "own"));
        assert!(!retains_session(&options("other"), "own"));
        assert!(!retains_session(&TransferOptions::default(), "own"));
    }
}
