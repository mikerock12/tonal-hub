use crate::{
    core::Error,
    model::RequestedTrack,
    protocol::{
        context_track::ContextTrack, player::ProvidedTrack, transfer_state::TransferState,
    },
    state::{
        context::ContextType,
        locate::find_row,
        metadata::Metadata,
        options::ShuffleState,
        provider::{IsProvider, Provider},
        {ConnectState, StateError},
    },
};
use protobuf::MessageField;

fn has_id(track: &ContextTrack) -> bool {
    track.uri.as_deref().is_some_and(|uri| !uri.is_empty())
        || track.gid.as_deref().is_some_and(|gid| !gid.is_empty())
}

fn queue_head(transfer: &TransferState) -> Option<&ContextTrack> {
    let head = transfer.queue.tracks.first().filter(|head| has_id(head));
    head.filter(|_| transfer.queue.is_playing_queue.unwrap_or_default())
}

impl ConnectState {
    /// The song the other device named. A Jam sends the whole session for every action of a
    /// guest, and the head of its queue isn't always the song that was chosen.
    pub fn current_track_from_transfer(
        &self,
        transfer: &TransferState,
    ) -> Result<ProvidedTrack, Error> {
        let mut track = self.named_by_transfer(transfer)?;
        if self.plays_queue_head(transfer) {
            track.set_provider(Provider::Queue)
        }
        Ok(track)
    }

    fn named_by_transfer(&self, transfer: &TransferState) -> Result<ProvidedTrack, Error> {
        let convert = |track: &ContextTrack| {
            let context_uri = transfer.current_session.context.uri.as_deref();
            self.context_to_provided_track(track, context_uri, None, None, None)
        };
        let current = transfer.playback.current_track.as_ref();
        if let Some(current) = current.filter(|t| has_id(t)) {
            return convert(current);
        }

        // only an uid: it counts in the lists of the transfer, then in our own
        let requested = current.map(RequestedTrack::from).filter(|r| r.names_track());
        if let Some(ref requested) = requested {
            let pages = transfer.current_session.context.pages.iter();
            let rows = pages.flat_map(|page| page.tracks.iter());
            let row = transfer
                .queue
                .tracks
                .iter()
                .chain(rows)
                .find(|row| has_id(row) && find_row(std::slice::from_ref(row), requested).is_some());
            if let Some(row) = row {
                return convert(row);
            }
            if let Some(track) = self.known_occurrence(requested) {
                return Ok(track);
            }
        }
        // the head of the queue may only stand in when it doesn't have a name of its own
        queue_head(transfer)
            .filter(|head| requested.is_none() || head.uid.as_deref().unwrap_or_default().is_empty())
            .ok_or(StateError::CouldNotResolveTrackFromTransfer.into())
            .and_then(convert)
    }

    /// Whether the first track of the transferred queue is the one that plays
    pub(super) fn plays_queue_head(&self, transfer: &TransferState) -> bool {
        let uri = |track| self.context_to_provided_track(track, None, None, None, None).map(|t| t.uri);
        let head = queue_head(transfer).and_then(|head| uri(head).ok());
        head.is_some_and(|head| {
            self.named_by_transfer(transfer)
                .is_ok_and(|track| track.uri == head)
        })
    }

    /// handles the initially transferable data
    pub fn handle_initial_transfer(
        &mut self,
        transfer: &mut TransferState,
        ctx_uri: Option<String>,
    ) {
        let current_context_metadata = self.context.as_ref().map(|c| c.metadata.clone());
        let player = self.player_mut();

        player.is_buffering = false;

        if let Some(options) = transfer.options.take() {
            player.options = MessageField::some(options.into());
        }
        player.is_paused = transfer.playback.is_paused.unwrap_or_default();
        player.is_playing = !player.is_paused;

        match transfer.playback.playback_speed {
            Some(speed) if speed != 0. => player.playback_speed = speed,
            _ => player.playback_speed = 1.,
        }

        let mut shuffle_seed = None;
        let mut initial_track = None;
        if let Some(session) = transfer.current_session.as_mut() {
            player.play_origin = session.play_origin.take().map(Into::into).into();
            player.suppressions = session.suppressions.take().map(Into::into).into();

            // maybe at some point we can use the shuffle seed provided by spotify,
            // but I doubt it, as spotify doesn't use true randomness but rather an algorithm
            // based shuffle
            trace!(
                "shuffle_seed: <{:?}> (spotify), <{:?}> (own)",
                session.shuffle_seed,
                session.context.get_shuffle_seed()
            );

            shuffle_seed = session
                .context
                .get_shuffle_seed()
                .and_then(|seed| seed.parse().ok());

            initial_track = session.context.get_initial_track().cloned();

            if let Some(mut ctx) = session.context.take() {
                player.restrictions = ctx.restrictions.take().map(Into::into).into();
                for (key, value) in ctx.metadata {
                    player.context_metadata.insert(key, value);
                }
            }
        }

        const UNKNOWN_URI: &str = "spotify:unknown";
        // it's important to always set the url/uri to a value
        // so that the player doesn't go into an inactive state
        let uri = ctx_uri.unwrap_or(UNKNOWN_URI.into());

        player.context_url = format!("context://{uri}");
        player.context_uri = uri;

        if let Some(metadata) = current_context_metadata {
            for (key, value) in metadata {
                player.context_metadata.insert(key, value);
            }
        }

        self.transfer_shuffle = match (shuffle_seed, initial_track) {
            (Some(seed), Some(initial_track)) => Some(ShuffleState {
                seed,
                initial_track,
            }),
            _ => None,
        };

        self.clear_prev_track();
        self.clear_next_tracks();
        self.update_queue_revision()
    }

    /// completes the transfer, loading the queue and updating metadata
    pub fn finish_transfer(&mut self, transfer: TransferState) -> Result<(), Error> {
        let track = match self.player().track.as_ref() {
            None => self.current_track_from_transfer(&transfer)?,
            Some(track) => track.clone(),
        };

        let context_ty = if self.current_track(|t| t.is_from_autoplay())
            && self.get_context(ContextType::Autoplay).is_ok()
        {
            ContextType::Autoplay
        } else {
            ContextType::Default
        };

        self.set_active_context(context_ty);
        self.fill_up_context = context_ty;

        let ctx = self.get_context(self.active_context)?;

        // a song from the queue has no place in the context, which continues at `current_uid`
        let from_queue = track.is_queue();
        let current_index = match transfer.current_session.current_uid.as_ref() {
            Some(uid) if from_queue => Self::find_index_in_context(ctx, |c| &c.uid == uid),
            // the uid tells repeated tracks apart, so it goes first
            _ => Self::find_index_in_context(ctx, |c| c.uid == track.uid && c.uri == track.uri)
                .or_else(|_| Self::find_index_in_context(ctx, |c| c.uri == track.uri)),
        };

        debug!(
            "active track is <{}> with index {current_index:?} in {:?} context, has {} tracks",
            track.uri,
            self.active_context,
            ctx.tracks.len()
        );

        if self.player().track.is_none() {
            self.set_track(track);
        }

        let current_index = current_index.ok();
        if let Some(current_index) = current_index.filter(|_| !from_queue) {
            self.update_current_index(|i| i.track = current_index as u32);
        }

        debug!(
            "setting up next and prev: index is at {current_index:?} while shuffle {}",
            self.shuffling_context()
        );

        self.merge_transfer_queue(&transfer);

        if self.shuffling_context() {
            // Tonal: a track outside of the context stays; it isn't swapped for another one
            if let Some(current_index) = current_index.filter(|_| !from_queue) {
                self.set_current_track(current_index)?;
            }
            self.set_shuffle(true);

            let shuffled = match self.transfer_shuffle.take() {
                None => self.shuffle_new(),
                Some(state) => self.shuffle_restore(state),
            };
            if let Err(why) = shuffled {
                // the order is of no importance compared to the song that was chosen
                warn!("the transferred context isn't shuffled: {why}");
                self.continue_from_context(None)?;
            }
        } else if let Some(resume_at) = current_index.filter(|_| from_queue) {
            self.player_mut().index = MessageField::none();
            self.clear_prev_track();
            self.fill_after(resume_at)?;
        } else {
            self.continue_from_context(current_index.filter(|_| !from_queue))?;
        }

        self.update_restrictions();

        Ok(())
    }
}
