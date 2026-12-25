use std::sync::Mutex;

use swofty_addon::launcher::{ProfileTrack, ProfileTracks};

use crate::Result;

/// What one build tells its hooks about the profile's tracks: its last build's, or on a second pass the ones the
/// first pass made.
#[derive(Default)]
pub struct BuildTracks {
    made: Option<ProfileTracks>,
    told: Mutex<Option<ProfileTracks>>,
}

impl BuildTracks {
    /// The second pass of a build whose first one made `tracks`.
    pub fn second_pass(tracks: ProfileTracks) -> Self {
        Self {
            made: Some(tracks),
            told: Mutex::default(),
        }
    }

    pub fn is_second_pass(&self) -> bool {
        self.made.is_some()
    }

    /// The answer to a hook that asks, with `last` reading the profile's last build.
    pub fn answer(&self, last: impl FnOnce() -> Result<ProfileTracks>) -> Result<ProfileTracks> {
        let answer = match &self.made {
            Some(tracks) => tracks.clone(),
            None => last()?,
        };
        *self.told.lock().unwrap_or_else(|e| e.into_inner()) = Some(answer.clone());
        Ok(answer)
    }

    /// The tracks a hook of this pass was told, none when no hook asked.
    pub fn told(&self) -> Option<Vec<ProfileTrack>> {
        let told = self.told.lock().unwrap_or_else(|e| e.into_inner());
        told.as_ref().map(|t| t.tracks.clone())
    }
}
