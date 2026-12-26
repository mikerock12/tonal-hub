use crate::{
    core::{Error, dealer::protocol::SetQueueCommand},
    state::{
        ConnectState,
        context::{ContextType, ResetContext},
    },
};
use protobuf::MessageField;

impl ConnectState {
    pub fn handle_shuffle(&mut self, shuffle: bool) -> Result<(), Error> {
        self.set_shuffle(shuffle);

        if shuffle {
            return self.shuffle_new();
        }

        self.reset_context(ResetContext::DefaultIndex);

        if self.current_track(MessageField::is_none) {
            return Ok(());
        }

        self.continue_after_current()
    }

    /// Tonal: `set_queue` replaces the whole list, but it was written by a device that may
    /// not have seen the last addition yet. In a Jam that silently removed a guest's song.
    pub fn handle_set_queue(&mut self, set_queue: SetQueueCommand) {
        let missed = self.concurrent_additions(&set_queue.queue_revision, &set_queue.next_tracks);
        let known = self.queue_uids();
        self.set_next_tracks(set_queue.next_tracks);
        for uid in self.queue_uids() {
            if !known.contains(&uid) {
                self.remember_addition(&uid);
            }
        }
        self.remember_wanted_next(&known);
        self.insert_missed(missed, &known);
        if !set_queue.prev_tracks.is_empty() {
            self.set_prev_tracks(set_queue.prev_tracks);
        }
        self.update_queue_revision();
    }

    pub fn handle_set_repeat_context(&mut self, repeat: bool) -> Result<(), Error> {
        self.set_repeat_context(repeat);

        if repeat {
            if let ContextType::Autoplay = self.fill_up_context {
                self.fill_up_context = ContextType::Default;
            }
        }

        self.continue_after_current()
    }
}
