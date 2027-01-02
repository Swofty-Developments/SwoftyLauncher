//! A car design's own page: its picture beside its name and actions, its facts, the comments, and other designs
//! like it.

use gpui_kit::assets::IconName;
use gpui_kit::component::button::Button;
use gpui_kit::component::menu::{DropdownMenu, PopupMenuItem};
use gpui_kit::component::{h_flex, v_flex};
use gpui_kit::*;
use swofty_core::games::f1_25::designs::Design;
use swofty_i18n::{tr, trf};

use super::similar::{by_same, similar};
use super::{Hand, kind_label};
use crate::features::comments::About;
use crate::shell::Shell;
use crate::ui::format;
use crate::ui::kit::{Btn, DisplayText, surface};
use crate::ui::scale::{font_px, line_px, px};
use crate::ui::theme::Palette;
use crate::ui::tokens::space::GUTTER;
use crate::ui::{Callout, back_button, back_row};

const GAP: f32 = 14.;
/// The page's width from which the picture and the actions, and the comments and the other designs, stand side by side.
const TWO_COLUMNS: f32 = 1000.;
const SIDE_W: f32 = 400.;
const PAD: f32 = 26.;
const ACTION_H: f32 = 44.;
const ROW_PICTURE_W: f32 = 148.;
const MORE_SHOWN: usize = 3;
const SIMILAR_SHOWN: usize = 6;

fn when(iso: &str) -> String {
    swofty_core::catalog::epoch(iso).map_or_else(|| "–".to_owned(), |s| format::ago_since(s as f64))
}

impl Shell {
    pub(super) fn design_detail(&mut self, id: &str, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        self.show_comments(id, cx);
        let Some(d) = self.designs.design(id).cloned() else {
            return div().into_any_element();
        };
        let width = self.layout.content_width - 2. * GUTTER;
        let wide = width >= TWO_COLUMNS;
        let back = back_row(
            back_button("design-back").on_click(cx.listener(|this, _, _, cx| this.close_design(cx))),
            [
                div().flex_shrink_0().child(tr("Car designs")).into_any_element(),
                div().child("/").into_any_element(),
                div()
                    .min_w_0()
                    .truncate()
                    .text_color(p.text)
                    .child(d.name.clone())
                    .into_any_element(),
            ],
            p,
        );
        let about = About {
            id: &d.id,
            name: &d.name,
            mine: self.owns_design(&d),
            scroll: &self.designs.detail_scroll,
        };
        let comments = self.comments_on(&about, p, cx);
        let description = (!d.description.trim().is_empty()).then(|| {
            surface(p)
                .px(px(24.))
                .py(px(20.))
                .text_size(font_px(15.))
                .line_height(line_px(24.))
                .text_color(p.text.opacity(0.84))
                .child(d.description.clone())
        });
        let reading = v_flex()
            .flex_1()
            .min_w_0()
            .gap(px(GAP))
            .children(description)
            .child(comments);
        let others = self.design_others(&d, p, cx);
        let columns = match (wide, others) {
            (_, None) => reading.into_any_element(),
            (true, Some(others)) => h_flex()
                .items_start()
                .gap(px(GAP))
                .child(reading)
                .child(others.w(px(SIDE_W)).flex_shrink_0())
                .into_any_element(),
            (false, Some(others)) => v_flex()
                .gap(px(GAP))
                .child(others.w_full())
                .child(reading.w_full())
                .into_any_element(),
        };
        let body = v_flex()
            .id("design-page")
            .px(px(GUTTER))
            .pt(px(4.))
            .pb(px(28.))
            .gap(px(GAP))
            .child(self.design_hero(&d, width, wide, p, cx))
            .children(self.design_missing(&d))
            .child(columns);
        v_flex()
            .size_full()
            .child(div().flex_shrink_0().px(px(GUTTER)).py(px(14.)).child(back))
            .child(self.designs.detail_smooth.area(
                "design-page-scroll",
                body,
                &self.designs.detail_scroll,
                cx,
            ))
            .into_any_element()
    }

    fn design_hero(&self, d: &Design, width: f32, wide: bool, p: Palette, cx: &mut Context<Self>) -> Div {
        let picture_w = match wide {
            true => width - 2. * PAD - 30. - SIDE_W + PAD,
            false => width - 2. * PAD,
        };
        let changes: Vec<&str> = d.known_kinds().into_iter().map(kind_label).collect();
        let by = d.by().to_owned();
        let title = v_flex()
            .gap(px(12.))
            .child(div().display(52.).line_height(line_px(52.)).child(d.name.clone()))
            .child(
                h_flex()
                    .gap(px(10.))
                    .items_center()
                    .min_w_0()
                    .child(crate::ui::face(None, &d.uploader.id, &by, 28., p))
                    .child(
                        div()
                            .min_w_0()
                            .truncate()
                            .text_size(font_px(15.))
                            .text_color(p.text_muted)
                            .child(trf!("by {name}", name = by)),
                    ),
            )
            .child(
                v_flex()
                    .gap(px(3.))
                    .text_size(font_px(15.))
                    .child(div().font_weight(FontWeight::MEDIUM).child(d.car.name.clone()))
                    .child(div().text_color(p.text_muted).child(changes.join(", "))),
            );
        let info = v_flex()
            .justify_between()
            .gap(px(24.))
            .child(title)
            .child(self.design_actions(d, p, cx));
        let top = match wide {
            true => h_flex()
                .items_stretch()
                .gap(px(30.))
                .child(self.design_picture(d, picture_w, p))
                .child(info.flex_1().min_w_0().py(px(4.))),
            false => v_flex()
                .gap(px(22.))
                .child(self.design_picture(d, picture_w, p))
                .child(info),
        };
        let fact = |title: &'static str, value: String| {
            v_flex()
                .gap(px(2.))
                .child(
                    div()
                        .text_size(font_px(13.))
                        .text_color(p.text_muted)
                        .child(title),
                )
                .child(div().display_bold(25.).whitespace_nowrap().child(value))
        };
        surface(p)
            .overflow_hidden()
            .child(div().p(px(PAD)).child(top))
            .child(
                h_flex()
                    .flex_wrap()
                    .justify_between()
                    .gap_x(px(28.))
                    .gap_y(px(14.))
                    .px(px(PAD))
                    .py(px(18.))
                    .bg(p.chrome.opacity(0.55))
                    .child(fact(
                        tr("Stars"),
                        format::compact(self.browser.stars.count(&d.id, d.stars)),
                    ))
                    .child(fact(tr("Downloads"), format::compact(d.downloads)))
                    .child(fact(
                        tr("Comments"),
                        format::compact(u64::from(self.browser.comments.count_of(&d.id, d.comments))),
                    ))
                    .children(d.car.season.clone().map(|season| fact(tr("Season"), season)))
                    .child(fact(tr("Size"), format::size(d.size)))
                    .child(fact(tr("Uploaded"), when(&d.uploaded)))
                    .child(fact(tr("Last updated"), when(&d.updated))),
            )
    }

    fn design_actions(&self, d: &Design, p: Palette, cx: &mut Context<Self>) -> Div {
        let working = self.designs.working.contains(&d.id);
        let (used, edited) = (d.id.clone(), d.id.clone());
        let comments = Btn::new(
            "design-comments",
            format::compact(u64::from(self.browser.comments.count_of(&d.id, d.comments))),
            p,
        )
        .height(ACTION_H)
        .full_width()
        .icon(IconName::MessageCircle)
        .tooltip(tr("Go to the comments"))
        .on_click(cx.listener(|this, _, _, cx| {
            this.browser.comments.jump = true;
            cx.notify();
        }));
        v_flex()
            .gap(px(8.))
            .child(
                Btn::new(
                    "design-use",
                    if working {
                        tr("Getting the design…")
                    } else {
                        tr("Use in the game")
                    },
                    p,
                )
                .go()
                .height(52.)
                .full_width()
                .icon(IconName::Play)
                .disabled(working)
                .on_click(
                    cx.listener(move |this, _, window, cx| this.hand_over(&used, Hand::Use, window, cx)),
                ),
            )
            .child(
                Btn::new("design-edit", tr("Open in Car Designer"), p)
                    .height(ACTION_H)
                    .full_width()
                    .icon(IconName::PencilRuler)
                    .disabled(working)
                    .on_click(cx.listener(move |this, _, window, cx| {
                        this.hand_over(&edited, Hand::Edit, window, cx)
                    })),
            )
            .child(
                h_flex()
                    .gap(px(8.))
                    .child(
                        self.star_button_of(&d.id, d.stars, "design-star".into(), Some(ACTION_H), p, cx)
                            .flex_1()
                            .justify_center(),
                    )
                    .child(div().flex_1().child(comments))
                    .child(self.design_menu(d, cx)),
            )
    }

    /// Report, and for the player who made it and staff Delete.
    fn design_menu(&self, d: &Design, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        let deletes = self.owns_design(d) || self.account.session.as_ref().is_some_and(|s| s.admin);
        let shell = cx.entity().downgrade();
        let (id, name) = (d.id.clone(), d.name.clone());
        Button::new("design-more")
            .outline()
            .size(px(ACTION_H))
            .flex_shrink_0()
            .icon(IconName::Ellipsis)
            .tooltip(tr("More"))
            .dropdown_menu_with_anchor(Anchor::TopRight, move |mut menu, _, _| {
                let (report, target) = (shell.clone(), id.clone());
                menu = menu.item(PopupMenuItem::new(tr("Report")).on_click(move |_, window, cx| {
                    report
                        .update(cx, |s, cx| s.report_design(&target, window, cx))
                        .ok();
                }));
                if deletes {
                    let (delete, target, name) = (shell.clone(), id.clone(), name.clone());
                    menu = menu.item(PopupMenuItem::new(tr("Delete")).on_click(move |_, window, cx| {
                        delete
                            .update(cx, |s, cx| s.confirm_delete_design(&target, &name, window, cx))
                            .ok();
                    }));
                }
                menu
            })
    }

    fn design_missing(&self, d: &Design) -> Option<Callout> {
        let missing: Vec<String> = d
            .addons
            .iter()
            .filter(|a| a.available && self.installed_version(&a.id).is_none())
            .map(|a| a.name.clone())
            .collect();
        (!missing.is_empty()).then(|| {
            Callout::info(missing.join(", "))
                .icon(IconName::Package)
                .title(tr("Install these addons before you use this design"))
        })
    }

    /// More by the same player, then the designs most like this one.
    fn design_others(&self, d: &Design, p: Palette, cx: &mut Context<Self>) -> Option<Div> {
        let pool: Vec<&Design> = self.designs.known().collect();
        let more = by_same(d, &pool, MORE_SHOWN);
        let like = similar(d, &pool, &more, SIMILAR_SHOWN);
        if more.is_empty() && like.is_empty() {
            return None;
        }
        let section = |title: String, designs: Vec<&Design>, cx: &mut Context<Self>| {
            (!designs.is_empty()).then(|| {
                surface(p)
                    .px(px(20.))
                    .pt(px(20.))
                    .pb(px(12.))
                    .child(div().pb(px(10.)).display_bold(28.).truncate().child(title))
                    .children(designs.into_iter().map(|d| self.design_row(d, p, cx)))
            })
        };
        let more = section(trf!("More by {name}", name = d.by().to_owned()), more, cx);
        let like = section(tr("Similar designs").to_owned(), like, cx);
        Some(v_flex().gap(px(GAP)).children(more).children(like))
    }

    fn design_row(&self, d: &Design, p: Palette, cx: &mut Context<Self>) -> Stateful<Div> {
        let id = d.id.clone();
        h_flex()
            .id(SharedString::from(format!("design-row-{}", d.id)))
            .mx(px(-8.))
            .p(px(8.))
            .gap(px(14.))
            .items_center()
            .rounded(px(8.))
            .cursor_pointer()
            .hover(move |s| s.bg(p.hover))
            .child(self.design_picture(d, ROW_PICTURE_W, p))
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .gap(px(3.))
                    .child(
                        div()
                            .truncate()
                            .text_size(font_px(15.))
                            .font_weight(FontWeight::SEMIBOLD)
                            .child(d.name.clone()),
                    )
                    .child(
                        div()
                            .truncate()
                            .text_size(font_px(13.))
                            .text_color(p.text_muted)
                            .child(d.car.name.clone()),
                    )
                    .child(
                        div()
                            .truncate()
                            .text_size(font_px(13.))
                            .text_color(p.text_placeholder)
                            .child(trf!("by {name}", name = d.by().to_owned())),
                    ),
            )
            .on_click(cx.listener(move |this, _, _, cx| this.open_design(&id, cx)))
    }
}
