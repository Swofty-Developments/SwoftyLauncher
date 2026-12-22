//! Whether this computer's copy of F1 Manager 2024 can go into a room, told before the player joins or opens one: an
//! exe that isn't the store's own file and the community multiplayer mod keep it out, and UE4SS is only named.

use std::path::Path;
use std::time::{Duration, Instant};

use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::h_flex;
use gpui_kit::*;
use swofty_core::game::GameId;
use swofty_core::games::f1_manager_24::multiplayer::block::{self, Block, Found};
use swofty_core::games::f1_manager_24::multiplayer::report::Unfit;
use swofty_i18n::{tr, trf};

use crate::app::app_log::note;
use crate::shell::{Page, Shell};
use crate::ui::Callout;
use crate::ui::scale::Hit;

/// How often the copy is looked at again while the page shows, so a repaired game is let in without a restart.
const LOOK_EVERY: Duration = Duration::from_secs(20);

/// The last look at the copy.
#[derive(Debug, Default)]
pub(crate) struct CopyCheck {
    found: Found,
    looking: bool,
    looked: Option<Instant>,
}

impl CopyCheck {
    pub(crate) fn block(&self) -> Option<Block> {
        self.found.block
    }

    /// Looks again at the page's next second.
    pub(crate) fn look_again(&mut self) {
        self.looked = None;
    }
}

pub(super) fn block_title(block: Block) -> &'static str {
    match block {
        Block::ChangedExe { .. } => tr("Your game file was changed"),
        Block::OnlineMod => tr("Another multiplayer mod is installed"),
    }
}

pub(super) fn block_text(block: Block) -> &'static str {
    match block {
        Block::ChangedExe { epic: false } => tr(
            "F1Manager24.exe isn't the original file any more, so rooms can't use your game. Remove any mod that replaces it. Then open your Steam Library, right-click F1 Manager 2024 and choose Properties, Installed Files, Verify integrity of game files.",
        ),
        Block::ChangedExe { epic: true } => tr(
            "F1Manager24.exe isn't the original file any more, so rooms can't use your game. Remove any mod that replaces it. Then open your Epic Games Library, click the three dots on F1 Manager 2024 and choose Manage, Verify.",
        ),
        Block::OnlineMod => tr(
            "The F1M24OnlineNative multiplayer mod is in your game, and rooms can't run next to it. Move it aside or remove it to use rooms.",
        ),
    }
}

/// Why the game's build keeps this computer out of rooms, as the player reads it.
pub(super) fn unfit_text(unfit: &Unfit) -> String {
    match unfit {
        Unfit::NoNative => {
            tr("This launcher is missing files that rooms need. Update the launcher, then try again.")
                .to_owned()
        }
        Unfit::Build { build, .. } => trf!(
            "Your version of F1 Manager 2024 ({build}) can't be used in rooms yet. Update the game and this launcher, then try again.",
            build = build
        ),
    }
}

/// Refuses a copy that can't go into a room, with the technical reason in the log. Off the UI thread: it may hash the
/// game's exe.
pub(super) fn check(root: &Path, copy: &Path) -> Result<(), String> {
    let found = block::find(root, copy);
    match found.block {
        None => Ok(()),
        Some(block) => {
            log(&found);
            Err(block_text(block).to_owned())
        }
    }
}

fn log(found: &Found) {
    if let Some(detail) = &found.detail {
        note(&format!(
            "multiplayer: F1 Manager 2024: this copy can't go into a room: {detail}"
        ));
    }
}

impl Shell {
    /// Looks at the copy off the UI thread while the Multiplayer page shows and the game doesn't run.
    pub(super) fn manager_look_at_copy(&mut self, cx: &mut Context<Self>) {
        let shown = self.games.active == GameId::F1Manager24 && self.navigation.page == Page::Multiplayer;
        let check = &self.manager.copy_check;
        let due = check.looked.is_none_or(|t| t.elapsed() >= LOOK_EVERY);
        if !shown || !due || check.looking || self.manager_running() {
            return;
        }
        let Some(copy) = self.manager_copy() else {
            self.manager.copy_check = CopyCheck::default();
            return;
        };
        self.manager.copy_check.looking = true;
        self.manager.copy_check.looked = Some(Instant::now());
        let root = self.store.root.clone();
        let looked_at = copy.clone();
        cx.spawn(async move |this, cx| {
            let found = cx
                .background_executor()
                .spawn(async move { block::find(&root, &copy) })
                .await;
            this.update(cx, |this, cx| {
                let current = this.manager_copy() == Some(looked_at);
                let check = &mut this.manager.copy_check;
                check.looking = false;
                if !current {
                    check.look_again();
                    return;
                }
                if check.found != found {
                    log(&found);
                    check.found = found;
                    cx.notify();
                }
            })
            .ok();
        })
        .detach();
    }

    /// What the page says of the copy: why it can't go into a room, or that UE4SS may keep it out.
    pub(super) fn manager_copy_notice(&self, cx: &mut Context<Self>) -> Option<Callout> {
        let found = &self.manager.copy_check.found;
        if let Some(block) = found.block {
            let notice = Callout::error(block_text(block)).title(block_title(block));
            return Some(match block {
                Block::ChangedExe { .. } => notice,
                Block::OnlineMod => notice.actions(
                    h_flex().child(
                        Button::new("f1m-mp-mod-aside")
                            .outline()
                            .tap_sm()
                            .label(tr("Move it aside"))
                            .on_click(cx.listener(|this, _, window, cx| this.move_mod_aside(window, cx))),
                    ),
                ),
            });
        }
        found.ue4ss.map(|dll| {
            Callout::info(trf!(
                "UE4SS is in your game. Rooms usually work with it, but it can keep your game from going live. If that happens, turn it off: close the game and move {dll} out of the folder that has F1Manager24.exe.",
                dll = dll
            ))
        })
    }
}

#[cfg(test)]
mod tests {
    use super::{Block, Unfit, block_text, unfit_text};

    #[test]
    fn what_a_player_reads_names_no_internals() {
        let texts = [
            block_text(Block::ChangedExe { epic: false }).to_owned(),
            block_text(Block::ChangedExe { epic: true }).to_owned(),
            block_text(Block::OnlineMod).to_owned(),
            unfit_text(&Unfit::NoNative),
            unfit_text(&Unfit::Build {
                build: "Epic 1.10.0".into(),
                missing: vec!["career.live".into(), "race.puppet".into()],
            }),
        ];
        for text in &texts {
            for word in ["career.", "race.", "sha256", "capabilit", "native files"] {
                assert!(!text.contains(word), "{text:?} says {word:?}");
            }
        }
        assert!(texts[0].contains("Steam") && !texts[0].contains("Epic"));
        assert!(texts[1].contains("Epic") && !texts[1].contains("Steam"));
        assert!(texts[2].contains("F1M24OnlineNative") && texts[4].contains("Epic 1.10.0"));
    }
}
