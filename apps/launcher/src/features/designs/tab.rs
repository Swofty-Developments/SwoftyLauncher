//! The top of Car Designer's own page in the Design tab: open the editor, or look through other players' designs.
//! Also what the launcher shows while the editor is opening.

use std::time::Duration;

use gpui_kit::assets::IconName;
use gpui_kit::component::switch::Switch;
use gpui_kit::component::{Disableable, Icon, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::view::{self, Art, Block, Control, Event, Row};
use swofty_i18n::{tr, trf};

use super::ADDON;
use crate::shell::Shell;
use crate::ui::kit::{Btn, DisplayText};
use crate::ui::scale::{font_px, px};
use crate::ui::theme::Palette;
use crate::ui::tokens::space::GUTTER;

const DRAW: &[u8] = include_bytes!("../../../assets/car-draw.svg");
const BROWSE: &[u8] = include_bytes!("../../../assets/car-browse.svg");
const ACTION_H: f32 = 104.;
/// The page's width under which the two actions stand one above the other.
const SIDE_BY_SIDE: f32 = 900.;
/// The columns of the player's designs. A narrow page leaves out the ones that say least, `Published` first.
const CAR_W: f32 = 170.;
const KIND_W: f32 = 112.;
const EDITED_W: f32 = 130.;
const PUBLISHED_W: f32 = 110.;
const BUTTONS_W: f32 = 216.;
const ON_W: f32 = 56.;
const COL_GAP: f32 = 18.;
const LEAD: f32 = 22.;
const ROW_H: f32 = 84.;
const FOLDER_H: f32 = 46.;

#[derive(Clone, Copy)]
struct Columns {
    car: bool,
    kind: bool,
    edited: bool,
    published: bool,
}

impl Columns {
    fn of(width: f32) -> Self {
        Self {
            car: width >= 820.,
            kind: width >= 960.,
            edited: width >= 1120.,
            published: width >= 1280.,
        }
    }
}

/// The folders of the table: a design that changes several things is a full design, any other is under the one it
/// changes.
#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub(crate) enum Group {
    Full,
    Paint,
    Parts,
    Wing,
    Wheel,
    Display,
    Driver,
    Started,
}

impl Group {
    const ALL: [Self; 8] = [
        Self::Full,
        Self::Paint,
        Self::Parts,
        Self::Wing,
        Self::Wheel,
        Self::Display,
        Self::Driver,
        Self::Started,
    ];

    fn of(kinds: &[&str]) -> Self {
        match kinds {
            [] => Self::Started,
            ["livery"] => Self::Paint,
            ["parts"] => Self::Parts,
            ["wing"] => Self::Wing,
            ["wheel"] => Self::Wheel,
            ["display"] => Self::Display,
            ["driver"] => Self::Driver,
            _ => Self::Full,
        }
    }

    fn name(self) -> &'static str {
        match self {
            Self::Full => tr("Full designs"),
            Self::Paint => tr("Liveries"),
            Self::Parts => tr("Parts"),
            Self::Wing => tr("Rear wings"),
            Self::Wheel => tr("Steering wheels"),
            Self::Display => tr("Driver displays"),
            Self::Driver => tr("Driver kits"),
            Self::Started => tr("Nothing changed yet"),
        }
    }

    /// The word in a row's box.
    fn word(self) -> &'static str {
        match self {
            Self::Full => tr("Full design"),
            Self::Paint => tr("Livery"),
            Self::Parts => tr("Parts"),
            Self::Wing => tr("Rear wing"),
            Self::Wheel => tr("Wheel"),
            Self::Display => tr("Display"),
            Self::Driver => tr("Driver kit"),
            Self::Started => tr("Started"),
        }
    }

    fn icon(self) -> IconName {
        match self {
            Self::Full => IconName::Layers,
            Self::Paint => IconName::Palette,
            Self::Parts => IconName::Package,
            Self::Wing => IconName::ChevronsUp,
            Self::Wheel => IconName::Gauge,
            Self::Display => IconName::Monitor,
            Self::Driver => IconName::User,
            Self::Started => IconName::PencilRuler,
        }
    }

    fn color(self, p: Palette) -> Hsla {
        let swatch = |c: u32| rgb(c).into();
        match self {
            Self::Full => p.accent,
            Self::Paint => swatch(0xe58fd0),
            Self::Parts => swatch(0x5fb3f9),
            Self::Wing => swatch(0x4fd1c5),
            Self::Wheel => swatch(0xf2994a),
            Self::Display => swatch(0x6bcf86),
            Self::Driver => swatch(0xf2c94c),
            Self::Started => p.text_placeholder,
        }
    }
}

fn facts<'a>(r: &'a Row, label: &'a str) -> impl Iterator<Item = &'a str> {
    r.detail
        .iter()
        .filter_map(|b| match b {
            Block::Facts(facts) => Some(facts),
            _ => None,
        })
        .flatten()
        .filter(move |f| f.label == label)
        .map(|f| f.value.as_str())
}

fn group_of(r: &Row) -> Group {
    Group::of(&facts(r, "kind").collect::<Vec<_>>())
}

fn switched_on(r: &Row) -> bool {
    matches!(r.trailing, Some(Control::Switch { on: true, .. }))
}

/// Whether `control` of an add-on's page is one of Car Designer's that opens its editor. The add-on answers such a
/// click only once the editor shows.
fn opens_editor(control: &str) -> bool {
    let mut at = control.splitn(3, '/');
    at.next() == Some(ADDON)
        && at
            .nth(1)
            .is_some_and(|id| id == "open" || id == "design" || id.ends_with("edit") || id.contains("edit:"))
}

/// A bar with no end known: a third of it runs along `w`, or stands still for players who turned motion off.
pub(super) fn opening_bar(id: &'static str, color: Hsla, cx: &App) -> Div {
    let run = div().h_full().w(relative(0.3)).rounded_full().bg(color);
    div()
        .w_full()
        .h(px(4.))
        .flex_shrink_0()
        .rounded_full()
        .overflow_hidden()
        .bg(color.opacity(0.22))
        .child(if cx.reduce_motion() {
            run.into_any_element()
        } else {
            run.with_animation(
                id,
                Animation::new(Duration::from_millis(1300)).repeat(),
                |el, t| el.ml(relative(t * 1.3 - 0.3)),
            )
            .into_any_element()
        })
}

/// One of the two actions: what it does in large type, a line on it, and its picture.
struct Action {
    id: &'static str,
    title: &'static str,
    text: &'static str,
    picture: &'static [u8],
    picture_size: (f32, f32),
    fill: Hsla,
    hover: Hsla,
    ink: Hsla,
}

impl Action {
    fn draw(self, bar: Option<Div>) -> Stateful<Div> {
        let (w, h) = self.picture_size;
        let (ink, hover, busy) = (self.ink, self.hover, bar.is_some());
        let button = h_flex()
            .id(self.id)
            .flex_1()
            .min_w_0()
            .h(px(ACTION_H))
            .px(px(26.))
            .gap(px(24.))
            .items_center()
            .overflow_hidden()
            .rounded(px(12.))
            .bg(self.fill)
            .text_color(ink)
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .gap(px(4.))
                    .child(div().display_bold(30.).truncate().child(self.title))
                    .child(
                        div()
                            .text_size(font_px(15.))
                            .text_color(ink.opacity(0.78))
                            .child(self.text),
                    )
                    .children(bar.map(|b| b.mt(px(6.)).max_w(px(300.)))),
            )
            .child(
                svg()
                    .data(self.picture)
                    .w(px(w))
                    .h(px(h))
                    .flex_shrink_0()
                    .text_color(ink),
            );
        if busy {
            button.cursor_default()
        } else {
            button.cursor_pointer().hover(move |s| s.bg(hover))
        }
    }
}

impl Shell {
    /// Whether Car Designer's editor was asked for and doesn't show yet.
    pub(crate) fn designer_opening(&self) -> bool {
        self.addon_views.busy.iter().any(|c| opens_editor(c))
    }

    /// The two actions over the player's designs. `open` is the add-on's own button, which starts the editor.
    pub(crate) fn designer_actions(
        &self,
        section: &str,
        open: &view::Button,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Div {
        let opening = self.designer_opening();
        let bar = opening.then(|| opening_bar("designer-opening", p.on_accent, cx));
        let mut start = Action {
            id: "designer-open",
            title: if opening {
                tr("Opening Car Designer…")
            } else {
                tr("Open Car Designer")
            },
            text: if opening {
                tr("The window shows in a moment")
            } else {
                tr("Paint a car, swap its parts, build its wheel and screen")
            },
            picture: DRAW,
            picture_size: (204., 58.),
            fill: p.accent_fill,
            hover: p.accent_fill_hover,
            ink: p.on_accent,
        }
        .draw(bar);
        if !opening {
            let (section, open) = (section.to_owned(), open.clone());
            start = start.on_click(cx.listener(move |this, _, window, cx| {
                let control = format!("{ADDON}/{section}/{}", open.id);
                this.press(ADDON, &section, control, &open, window, cx);
            }));
        }
        let browse = Action {
            id: "designer-browse",
            title: tr("Browse car designs"),
            text: tr("Cars other players made, ready for your game"),
            picture: BROWSE,
            picture_size: (164., 78.),
            fill: p.hover,
            hover: p.border,
            ink: p.text,
        }
        .draw(None)
        .on_click(cx.listener(|this, _, _, cx| this.open_car_designs(None, cx)));
        let row = match self.layout.content_width >= SIDE_BY_SIDE {
            true => h_flex().child(start).child(browse),
            false => v_flex()
                .child(start.flex_none().w_full())
                .child(browse.flex_none().w_full()),
        };
        row.flex_shrink_0().px(px(GUTTER)).pb(px(22.)).gap(px(14.))
    }

    /// The player's designs as the Library lists addons: a heading, folders by what a design is, and its facts in
    /// columns.
    pub(crate) fn designer_designs(
        &self,
        section: &str,
        rows: &[Row],
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Div {
        let columns = Columns::of(self.layout.content_width);
        v_flex().child(designer_heading(columns, p)).children(
            Group::ALL
                .into_iter()
                .flat_map(|group| {
                    let inside: Vec<&Row> = rows.iter().filter(|r| group_of(r) == group).collect();
                    if inside.is_empty() {
                        return Vec::new();
                    }
                    let on = inside.iter().filter(|r| switched_on(r)).count();
                    let mut out = vec![self.designer_folder(group, on, inside.len(), p, cx)];
                    if !self.designs.folded.contains(&group) {
                        out.extend(inside.into_iter().map(|r| {
                            self.designer_design(section, r, group, columns, p, cx)
                                .into_any_element()
                        }));
                    }
                    out
                })
                .collect::<Vec<_>>(),
        )
    }

    fn designer_folder(
        &self,
        group: Group,
        on: usize,
        count: usize,
        p: Palette,
        cx: &Context<Self>,
    ) -> AnyElement {
        let chevron = match self.designs.folded.contains(&group) {
            true => IconName::ChevronRight,
            false => IconName::ChevronDown,
        };
        h_flex()
            .id(SharedString::from(format!("designs-{group:?}")))
            .h(px(FOLDER_H))
            .pl(px(14.))
            .pr(px(20.))
            .gap(px(COL_GAP))
            .flex_shrink_0()
            .cursor_pointer()
            .bg(p.surface)
            .hover(move |s| s.bg(p.surface.blend(p.hover)))
            .child(div().w(px(LEAD)).flex_shrink_0())
            .child(
                h_flex()
                    .gap(px(10.))
                    .items_center()
                    .child(Icon::new(chevron).size(px(16.)).text_color(p.text_placeholder))
                    .child(Icon::new(group.icon()).size(px(18.)).text_color(group.color(p)))
                    .child(
                        div()
                            .text_size(font_px(15.))
                            .font_weight(FontWeight::SEMIBOLD)
                            .child(group.name()),
                    )
                    .child(
                        div()
                            .text_size(font_px(12.5))
                            .text_color(p.text_muted)
                            .child(trf!("{on} of {count} on", on = on, count = count)),
                    ),
            )
            .on_click(cx.listener(move |this, _, _, cx| {
                if !this.designs.folded.remove(&group) {
                    this.designs.folded.insert(group);
                }
                cx.notify();
            }))
            .into_any_element()
    }

    fn designer_press(
        section: &str,
        b: view::Button,
        cx: &Context<Self>,
    ) -> impl Fn(&ClickEvent, &mut Window, &mut App) + 'static + use<> {
        let (section, control) = (section.to_owned(), format!("{ADDON}/{section}/{}", b.id));
        let shell = cx.entity().downgrade();
        move |_, window, cx| {
            shell
                .update(cx, |this, cx| {
                    this.press(ADDON, &section, control.clone(), &b, window, cx)
                })
                .ok();
        }
    }

    fn designer_design(
        &self,
        section: &str,
        r: &Row,
        group: Group,
        columns: Columns,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Stateful<Div> {
        let opening = self.designer_opening();
        let button = |kind: &str| r.menu.iter().find(|b| b.id.starts_with(kind)).cloned();
        let (edit, publish) = (button("edit:"), button("publish_design:"));
        let key = |id: &str| format!("{ADDON}/{section}/{id}");
        let on = switched_on(r);
        let fact = |label| facts(r, label).next().unwrap_or_default();
        let changes = match (fact("car"), fact("changes")) {
            ("", _) => r.subtitle.clone(),
            (car, "") if !columns.car => car.to_owned(),
            (car, changes) if !columns.car => format!("{car}: {changes}"),
            (_, changes) => crate::ui::format::capitalised(changes),
        };
        let picture = div()
            .w(px(112.))
            .h(px(63.))
            .flex_shrink_0()
            .overflow_hidden()
            .rounded(px(6.))
            .bg(p.elevated)
            .map(|d| match &r.art {
                Art::Image(path) => d.child(img(path.clone()).size_full().object_fit(ObjectFit::Cover)),
                _ => d.flex().items_center().justify_center().child(
                    Icon::new(IconName::PencilRuler)
                        .size(px(22.))
                        .text_color(p.text_placeholder),
                ),
            });
        let switch = match &r.trailing {
            Some(Control::Switch { id, on, enabled }) => {
                let (section, control, id) = (section.to_owned(), key(id), id.clone());
                Some(
                    Switch::new(SharedString::from(format!("switch-{control}")))
                        .checked(*on)
                        .disabled(!enabled || self.addon_views.busy.contains(&control))
                        .on_change(cx.listener(move |this, on: &bool, window, cx| {
                            let event = Event::Toggle {
                                id: id.clone(),
                                on: *on,
                            };
                            this.send(ADDON, &section, control.clone(), event, window, cx);
                        })),
                )
            }
            _ => None,
        };
        let publishing = publish
            .as_ref()
            .is_some_and(|b| self.addon_views.busy.contains(&key(&b.id)));
        let action = |b: view::Button, label: &'static str, icon: IconName, off: bool| {
            div().flex_1().min_w_0().child(
                Btn::new(SharedString::from(format!("design-{}", b.id)), label, p)
                    .icon(icon)
                    .height(38.)
                    .full_width()
                    .disabled(off)
                    .on_click({
                        let press = Self::designer_press(section, b, cx);
                        move |e, window, cx| {
                            cx.stop_propagation();
                            press(e, window, cx)
                        }
                    }),
            )
        };
        let cell = |w: f32, text: String| {
            div()
                .w(px(w))
                .flex_shrink_0()
                .truncate()
                .text_size(font_px(14.))
                .text_color(p.text_muted)
                .child(text)
        };
        let edited = fact("edited")
            .parse::<f64>()
            .ok()
            .filter(|at| *at > 0.)
            .map(crate::ui::format::ago_since);
        let published = match fact("published") {
            "" => tr("No").to_owned(),
            version => trf!("Version {version}", version = version),
        };
        let color = group.color(p);
        h_flex()
            .id(SharedString::from(format!("design-{}", r.id)))
            .h(px(ROW_H))
            .pl(px(14.))
            .pr(px(20.))
            .gap(px(COL_GAP))
            .flex_shrink_0()
            .items_center()
            .child(div().w(px(LEAD)).flex_shrink_0())
            .child(
                h_flex()
                    .flex_1()
                    .min_w_0()
                    .gap(px(16.))
                    .items_center()
                    .child(picture)
                    .child(
                        v_flex()
                            .flex_1()
                            .min_w_0()
                            .gap(px(3.))
                            .child(
                                div()
                                    .truncate()
                                    .text_size(font_px(16.))
                                    .font_weight(FontWeight::SEMIBOLD)
                                    .child(r.title.clone()),
                            )
                            .child(
                                div()
                                    .truncate()
                                    .text_size(font_px(13.5))
                                    .text_color(p.text_muted)
                                    .child(changes),
                            ),
                    ),
            )
            .when(columns.car, |d| d.child(cell(CAR_W, fact("car").to_owned())))
            .when(columns.kind, |d| {
                d.child(
                    div().w(px(KIND_W)).flex_shrink_0().child(
                        div()
                            .w_full()
                            .h(px(30.))
                            .px(px(6.))
                            .flex()
                            .items_center()
                            .justify_center()
                            .bg(color.opacity(0.28))
                            .text_size(font_px(13.5))
                            .font_weight(FontWeight::SEMIBOLD)
                            .text_color(p.text)
                            .whitespace_nowrap()
                            .overflow_hidden()
                            .child(group.word()),
                    ),
                )
            })
            .when(columns.edited, |d| {
                d.child(cell(EDITED_W, edited.unwrap_or_default()))
            })
            .when(columns.published, |d| d.child(cell(PUBLISHED_W, published)))
            .child(
                h_flex()
                    .w(px(BUTTONS_W))
                    .flex_shrink_0()
                    .gap(px(8.))
                    .children(
                        edit.clone()
                            .map(|b| action(b, tr("Edit"), IconName::Pencil, opening)),
                    )
                    .children(publish.map(|b| {
                        let label = if publishing {
                            tr("Publishing…")
                        } else {
                            tr("Publish")
                        };
                        action(b, label, IconName::Upload, publishing)
                    })),
            )
            .child(
                div()
                    .id(SharedString::from(format!("design-on-{}", r.id)))
                    .w(px(ON_W))
                    .flex_shrink_0()
                    .flex()
                    .justify_end()
                    .on_click(|_, _, cx| cx.stop_propagation())
                    .children(switch),
            )
            .when(!on, |d| d.text_color(p.text.opacity(0.86)))
            .hover(move |s| s.bg(p.hover))
            .when_some(edit.filter(|_| !opening), |d, b| {
                d.cursor_pointer().on_click(Self::designer_press(section, b, cx))
            })
    }
}

fn designer_heading(columns: Columns, p: Palette) -> Div {
    let cell = |w: f32, text: &'static str| div().w(px(w)).flex_shrink_0().child(text);
    h_flex()
        .flex_shrink_0()
        .h(px(38.))
        .pl(px(14.))
        .pr(px(20.))
        .gap(px(COL_GAP))
        .items_center()
        .text_size(font_px(13.))
        .text_color(p.text_placeholder)
        .border_y_1()
        .border_color(p.border)
        .child(div().w(px(LEAD)).flex_shrink_0())
        .child(div().flex_1().min_w_0().child(tr("Design")))
        .when(columns.car, |d| d.child(cell(CAR_W, tr("Car"))))
        .when(columns.kind, |d| d.child(cell(KIND_W, tr("Category"))))
        .when(columns.edited, |d| d.child(cell(EDITED_W, tr("Last edited"))))
        .when(columns.published, |d| d.child(cell(PUBLISHED_W, tr("Published"))))
        .child(cell(BUTTONS_W, ""))
        .child(
            div()
                .w(px(ON_W))
                .flex_shrink_0()
                .flex()
                .justify_end()
                .child(tr("On")),
        )
}

#[cfg(test)]
mod tests {
    use super::{ADDON, Group, opens_editor};

    #[test]
    fn a_design_is_filed_under_the_one_thing_it_changes() {
        assert_eq!(Group::of(&["wheel"]), Group::Wheel);
        assert_eq!(Group::of(&["livery", "wing"]), Group::Full);
        assert_eq!(Group::of(&[]), Group::Started);
    }

    #[test]
    fn only_car_designers_own_ways_into_the_editor_count_as_opening() {
        for id in ["open", "design", "edit:ab12"] {
            assert!(opens_editor(&format!("{ADDON}/designs/{id}")), "{id}");
        }
        for id in ["publish", "publish_design:ab12", "ab12"] {
            assert!(!opens_editor(&format!("{ADDON}/designs/{id}")), "{id}");
        }
        assert!(!opens_editor("someone.else/designs/open"));
    }
}
