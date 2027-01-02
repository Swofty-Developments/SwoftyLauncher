//! The dialogs of Car Designs: the publish dialog an add-on's design asks for, the report, and the delete question.

use std::sync::atomic::Ordering;
use std::sync::mpsc::Sender;
use std::sync::{Arc, Mutex};

use gpui_kit::component::WindowExt;
use gpui_kit::component::input::{Input, InputEvent, InputState, Textarea, TextareaState};
use gpui_kit::component::{Sizable, h_flex, v_flex};
use gpui_kit::*;
use swofty_core::addon_social::{ApiError, ErrorCode};
use swofty_core::games::f1_25::designs::checks;
use swofty_core::games::f1_25::designs::{DESCRIPTION_MAX, NAME_MAX};
use swofty_core::launcher_api::Published;
use swofty_i18n::{tr, trf};

use crate::shell::Shell;
use crate::shell::notices::{Notification, Notify};
use crate::ui::kit::DisplayText;
use crate::ui::scale::{font_px, px};
use crate::ui::theme::palette;

/// The width of the publish dialog and of the picture in it.
const PUBLISH_W: f32 = 1040.;
const PICTURE_W: f32 = 560.;

pub(crate) type Reply = Sender<Result<Published, ApiError>>;

/// The publish dialog: the design's picture, its name and description as the player may change them.
pub(crate) struct PublishForm {
    name: Entity<InputState>,
    description: Entity<TextareaState>,
    /// The car it replaces, in the design's words.
    car: String,
    image: Option<Arc<Image>>,
    zip: Vec<u8>,
    reply: Arc<Mutex<Option<Reply>>>,
    open: Arc<std::sync::atomic::AtomicBool>,
}

impl PublishForm {
    fn new(
        zip: Vec<u8>,
        design: &checks::Checked,
        reply: Reply,
        open: Arc<std::sync::atomic::AtomicBool>,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) -> Self {
        let image =
            checks::thumbnail_of(&zip).map(|bytes| Arc::new(Image::from_bytes(ImageFormat::Png, bytes)));
        let name = cx.new(|cx| InputState::new(window, cx).default_value(design.name.clone()));
        let description = cx.new(|cx| {
            TextareaState::new(window, cx)
                .rows(7)
                .default_value(design.description.clone())
        });
        cx.subscribe(&name, |_, _, e: &InputEvent, cx| {
            if matches!(e, InputEvent::Change) {
                cx.notify();
            }
        })
        .detach();
        Self {
            name,
            description,
            car: design.design["car"]["name"]
                .as_str()
                .unwrap_or_default()
                .to_owned(),
            image,
            zip,
            reply: Arc::new(Mutex::new(Some(reply))),
            open,
        }
    }

    pub(crate) fn name_text(&self, cx: &App) -> String {
        self.name.read(cx).value().trim().to_owned()
    }

    pub(crate) fn description_text(&self, cx: &App) -> String {
        self.description.read(cx).value().trim().to_owned()
    }
}

impl Drop for PublishForm {
    fn drop(&mut self) {
        if let Some(reply) = self.reply.lock().unwrap_or_else(|e| e.into_inner()).take() {
            reply
                .send(Err(ApiError::new(
                    ErrorCode::Cancelled,
                    "the player cancelled the publish",
                )))
                .ok();
        }
        self.open.store(false, Ordering::SeqCst);
    }
}

impl Render for PublishForm {
    fn render(&mut self, _: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
        let p = palette(cx);
        let name = self.name_text(cx);
        let shown = if name.is_empty() {
            tr("this design").to_owned()
        } else {
            name.clone()
        };
        let picture = match &self.image {
            Some(image) => div()
                .w_full()
                .aspect_ratio(16. / 9.)
                .overflow_hidden()
                .rounded(px(8.))
                .child(img(image.clone()).size_full().object_fit(ObjectFit::Cover))
                .into_any_element(),
            None => div()
                .w_full()
                .aspect_ratio(16. / 9.)
                .rounded(px(8.))
                .bg(p.elevated)
                .into_any_element(),
        };
        let field = |title: &'static str, input: AnyElement| {
            v_flex()
                .gap(px(8.))
                .child(
                    div()
                        .text_size(font_px(15.))
                        .font_weight(FontWeight::MEDIUM)
                        .child(title),
                )
                .child(input)
        };
        h_flex()
            .w_full()
            .items_start()
            .gap(px(28.))
            .child(
                v_flex()
                    .w(px(PICTURE_W))
                    .flex_shrink_0()
                    .gap(px(14.))
                    .child(picture)
                    .child(
                        div()
                            .display_bold(30.)
                            .truncate()
                            .child(shown),
                    )
                    .child(
                        div()
                            .text_size(font_px(15.))
                            .text_color(p.text_muted)
                            .child(self.car.clone()),
                    ),
            )
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .gap(px(22.))
                    .child(field(
                        tr("Name"),
                        Input::new(&self.name).large().into_any_element(),
                    ))
                    .child(field(
                        tr("Description"),
                        Textarea::new(&self.description).into_any_element(),
                    ))
                    .child(
                        div()
                            .text_size(font_px(14.))
                            .text_color(p.text_muted)
                            .child(tr(
                                "Everyone can find it under Car designs, star it, comment on it and use it. You can delete it at any time.",
                            )),
                    ),
            )
    }
}

impl Shell {
    /// An add-on's design asks to publish the zip at `path` in its data folder. The player settles the name and
    /// description in a dialog and presses Publish; the answer goes back to the add-on.
    pub(crate) fn publish_request(
        &mut self,
        addon: String,
        path: String,
        reply: Reply,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        let open = self.designs.publishing.clone();
        if open.load(Ordering::SeqCst) {
            reply
                .send(Err(ApiError::new(
                    ErrorCode::Busy,
                    "a design is already waiting for the publish dialog",
                )))
                .ok();
            return;
        }
        if !self
            .lib()
            .sections
            .iter()
            .any(|s| s.addon == addon && s.is_design())
        {
            reply
                .send(Err(ApiError::new(
                    ErrorCode::NotAllowed,
                    "only an add-on with a section on the Design tab can publish a design",
                )))
                .ok();
            return;
        }
        let file = match resolve_in(&self.store.addon_data_dir(&addon), &path) {
            Ok(file) => file,
            Err(why) => {
                reply.send(Err(ApiError::new(ErrorCode::Refused, why))).ok();
                return;
            }
        };
        let bytes = match std::fs::metadata(&file)
            .map_err(|e| e.to_string())
            .and_then(
                |m| match m.len() <= swofty_core::games::f1_25::designs::ZIP_LIMIT {
                    true => Ok(()),
                    false => Err("the design is over the 24 MB limit".to_owned()),
                },
            )
            .and_then(|()| std::fs::read(&file).map_err(|e| e.to_string()))
        {
            Ok(bytes) => bytes,
            Err(e) => {
                reply
                    .send(Err(ApiError::new(
                        ErrorCode::Refused,
                        "couldn't read the design: ".to_owned() + &e,
                    )))
                    .ok();
                return;
            }
        };
        let checked = match checks::check(&bytes, None) {
            Ok(checked) => checked,
            Err(e) => {
                reply
                    .send(Err(ApiError::new(ErrorCode::Refused, e.to_string())))
                    .ok();
                return;
            }
        };
        if self.account.session.is_none() {
            reply
                .send(Err(ApiError::new(
                    ErrorCode::SignedOut,
                    "sign in with Discord, then publish again",
                )))
                .ok();
            crate::shell::account::Account::sign_in(self, cx);
            return;
        }
        open.store(true, Ordering::SeqCst);
        let form = cx.new(|cx| PublishForm::new(bytes.clone(), &checked, reply, open.clone(), window, cx));
        let shell = cx.entity().downgrade();
        let opened = form.clone();
        window.open_alert_dialog(cx, move |alert, _, _| {
            let (shell, form) = (shell.clone(), opened.clone());
            alert
                .width(px(PUBLISH_W))
                .title(tr("Publish a car design"))
                .child(form.clone())
                .footer(crate::ui::Answers::new(tr("Publish")).large())
                .on_ok(move |_, window, cx| {
                    let (name, description, zip, reply) = {
                        let f = form.read(cx);
                        (
                            f.name_text(cx),
                            f.description_text(cx),
                            f.zip.clone(),
                            f.reply.lock().unwrap_or_else(|e| e.into_inner()).take(),
                        )
                    };
                    let Some(reply) = reply else { return true };
                    if let Err(why) = check_text(&name, &description) {
                        window.notify(Notification::error(why), cx);
                        *form.read(cx).reply.lock().unwrap_or_else(|e| e.into_inner()) = Some(reply);
                        return false;
                    }
                    let zip = match checks::with_text(&zip, &name, &description) {
                        Ok(zip) => zip,
                        Err(e) => {
                            window.notify(Notification::error(e.to_string()), cx);
                            *form.read(cx).reply.lock().unwrap_or_else(|e| e.into_inner()) = Some(reply);
                            return false;
                        }
                    };
                    shell
                        .update(cx, |s, cx| s.start_publish(zip, name, description, reply, cx))
                        .ok();
                    true
                })
        });
        cx.notify();
    }

    fn start_publish(
        &mut self,
        zip: Vec<u8>,
        name: String,
        description: String,
        reply: Reply,
        cx: &mut Context<Self>,
    ) {
        let client = self.designs_client();
        cx.spawn(async move |this, cx| {
            let sent = cx
                .background_executor()
                .spawn(async move { client.upload(&zip) })
                .await;
            this.update(cx, |_, cx| {
                match sent {
                    Ok((id, version)) => {
                        reply
                            .send(Ok(Published {
                                id,
                                version,
                                name: name.clone(),
                                description,
                            }))
                            .ok();
                        crate::shell::notices::post(
                            Notification::success(trf!("Published {name}.", name = name)),
                            cx,
                        );
                    }
                    Err(e) => {
                        crate::app::app_log::action("publish a car design").failed(&e);
                        reply
                            .send(Err(ApiError::new(ErrorCode::Failed, e.message.clone())))
                            .ok();
                        crate::shell::notices::post(
                            Notification::error(e.message).title(tr("Couldn't publish the design")),
                            cx,
                        );
                    }
                }
                cx.notify();
            })
            .ok();
        })
        .detach();
    }

    /// Report a design to the staff, with the reason the player gives.
    pub(crate) fn report_design(&mut self, id: &str, window: &mut Window, cx: &mut Context<Self>) {
        let reason = cx.new(|cx| InputState::new(window, cx).placeholder(tr("What is wrong with it?")));
        let shown = reason.clone();
        let shell = cx.entity().downgrade();
        let id = id.to_owned();
        window.open_alert_dialog(cx, move |alert, _, _| {
            let (shell, id, reason) = (shell.clone(), id.clone(), shown.clone());
            alert
                .title(tr("Report this design"))
                .description(tr("The staff read it. Say what is wrong, such as a copy of someone else's work or content that breaks the rules."))
                .child(Input::new(&reason))
                .footer(crate::ui::Answers::danger(tr("Report")))
                .on_ok(move |_, window, cx| {
                    let text = reason.read(cx).value().trim().to_owned();
                    if text.is_empty() {
                        window.notify(Notification::error(tr("Say what is wrong with the design")), cx);
                        return false;
                    }
                    let Some(client) = shell.read_with(cx, |s, _| s.designs_client()).ok() else {
                        return true;
                    };
                    let id = id.clone();
                    cx.spawn(async move |cx| {
                        let sent = cx
                            .background_executor()
                            .spawn(async move { client.report(&id, &text) })
                            .await;
                        cx.update(|cx| match sent {
                            Ok(()) => crate::shell::notices::post(
                                Notification::success(tr("Thanks, the staff will look at it")),
                                cx,
                            ),
                            Err(e) => crate::shell::notices::post(
                                Notification::error(e.message).title(tr("Couldn't send the report")),
                                cx,
                            ),
                        });
                    })
                    .detach();
                    true
                })
        });
    }

    /// Delete a design from the server, after the player says so.
    pub(crate) fn confirm_delete_design(
        &mut self,
        id: &str,
        name: &str,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        let shell = cx.entity().downgrade();
        let (id, name) = (id.to_owned(), name.to_owned());
        window.open_alert_dialog(cx, move |alert, _, _| {
            let (shell, id) = (shell.clone(), id.clone());
            alert
                .title(trf!("Delete {name} from the server?", name = name))
                .description(tr("Players can no longer find or download it. Copies already downloaded stay on their computers."))
                .footer(crate::ui::Answers::danger(tr("Delete")))
                .on_ok(move |_, window, cx| {
                    shell.update(cx, |s, cx| s.delete_design(&id, window, cx)).ok();
                    true
                })
        });
    }
}

/// The file `path` names inside the add-on's data folder `root`, with symbolic links followed: anything that lands
/// outside it is refused.
pub(crate) fn resolve_in(root: &std::path::Path, path: &str) -> Result<std::path::PathBuf, String> {
    let root = root
        .canonicalize()
        .map_err(|_| "the add-on has no data folder yet".to_owned())?;
    let file = root
        .join(path)
        .canonicalize()
        .map_err(|_| "the design file isn't in the add-on's data folder".to_owned())?;
    match file.starts_with(&root) && file.is_file() {
        true => Ok(file),
        false => Err("the design file must be inside the add-on's data folder".to_owned()),
    }
}

/// The name and description as the server takes them.
pub(crate) fn check_text(name: &str, description: &str) -> Result<(), String> {
    if name.is_empty() {
        return Err(tr("Give the design a name").to_owned());
    }
    if name.chars().count() > NAME_MAX {
        return Err(trf!("The name is over {max} characters", max = NAME_MAX));
    }
    if description.chars().count() > DESCRIPTION_MAX {
        return Err(trf!(
            "The description is over {max} characters",
            max = DESCRIPTION_MAX
        ));
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::{DESCRIPTION_MAX, NAME_MAX, check_text, resolve_in};

    #[test]
    fn a_name_and_description_keep_the_server_limits() {
        assert!(check_text("Cobalt", "").is_ok());
        assert!(check_text("", "").is_err());
        assert!(check_text(&"a".repeat(NAME_MAX), "").is_ok());
        assert!(check_text(&"a".repeat(NAME_MAX + 1), "").is_err());
        assert!(check_text("a", &"b".repeat(DESCRIPTION_MAX + 1)).is_err());
    }

    #[test]
    fn a_design_file_resolves_only_inside_the_add_on_folder() {
        let base = std::env::temp_dir().join(format!("swofty-designs-resolve-{}", std::process::id()));
        let data = base.join("data");
        let outside = base.join("outside");
        std::fs::create_dir_all(data.join("designs")).unwrap();
        std::fs::create_dir_all(&outside).unwrap();
        std::fs::write(data.join("designs/a.cardesign"), b"x").unwrap();
        std::fs::write(outside.join("b.cardesign"), b"x").unwrap();
        #[cfg(unix)]
        std::os::unix::fs::symlink(outside.join("b.cardesign"), data.join("designs/link.cardesign")).unwrap();

        assert!(resolve_in(&data, "designs/a.cardesign").is_ok());
        assert!(resolve_in(&data, "../outside/b.cardesign").is_err());
        assert!(resolve_in(&data, &outside.join("b.cardesign").to_string_lossy()).is_err());
        assert!(resolve_in(&data, "designs").is_err());
        assert!(resolve_in(&data, "missing.cardesign").is_err());
        #[cfg(unix)]
        assert!(resolve_in(&data, "designs/link.cardesign").is_err());
        std::fs::remove_dir_all(&base).ok();
    }
}
