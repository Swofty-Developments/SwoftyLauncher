use super::DETAIL_W;

/// The side panel's width on a page `content` wide: wider on big windows, where settings need the room.
pub(super) fn panel_width(content: f32) -> f32 {
    match content {
        w if w >= 1550. => 480.,
        w if w >= 1200. => 440.,
        _ => DETAIL_W,
    }
}

/// Whether `text` runs past `lines` lines of body text `width` wide, by an average glyph width.
pub(super) fn overflows(text: &str, width: f32, lines: usize) -> bool {
    let per_line = (width / 6.6).floor().max(1.) as usize;
    let used: usize = text
        .lines()
        .map(|l| l.chars().count().div_ceil(per_line).max(1))
        .sum();
    used > lines
}

/// A version requirement as people read it: "≥0.2.11" for ">=0.2.11", nothing for any version.
pub(super) fn readable_req(req: &str) -> String {
    match req.trim() {
        "*" | "" => String::new(),
        r => r.replace(">=", "≥").replace("<=", "≤").replace(", ", " "),
    }
}

#[cfg(test)]
mod tests {
    use super::{overflows, panel_width, readable_req};
    use crate::features::addons::DETAIL_W;

    #[test]
    fn the_panel_widens_on_big_windows() {
        assert_eq!(panel_width(1000.), DETAIL_W);
        assert_eq!(panel_width(1199.), DETAIL_W);
        assert_eq!(panel_width(1294.), 440.);
        assert_eq!(panel_width(1496.), 440.);
        assert_eq!(panel_width(1594.), 480.);
    }

    #[test]
    fn long_descriptions_fold_and_short_ones_do_not() {
        let short = "Skips the cutscenes.";
        assert!(!overflows(short, 400., 2));
        let long = "Edit a running career from the launcher: cash, resource points, R&D, driver ratings, \
                    the calendar and the weather, in My Team and Driver Career, with backups and undo.";
        assert!(overflows(long, 400., 2));
        assert!(!overflows(long, 400., 4));
        assert!(overflows("One\nTwo\nThree", 400., 2));
    }

    #[test]
    fn requirements_read_as_people_write_them() {
        assert_eq!(readable_req(">=0.2.11"), "≥0.2.11");
        assert_eq!(readable_req(">=0.1.0, <0.3.0"), "≥0.1.0 <0.3.0");
        assert_eq!(readable_req("^1"), "^1");
        assert_eq!(readable_req("*"), "");
    }
}
