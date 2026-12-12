//! A made-up comment thread for `SWOFTY_SOCIAL_MOCK`: ten comments, replies, a pin and an author's reply, with
//! no network, so every state of the Comments tab can be looked at.

use std::time::{SystemTime, UNIX_EPOCH};

use swofty_core::social::comments::Sort;
use swofty_core::social::{Badge, Comment, Comments, UserCard};

use super::thread::Thread;

/// The made-up id of the fake signed-in player.
pub(super) const ME: &str = "mock-me";
const AUTHOR: &str = "mock-author";

pub(super) fn now() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map_or(0, |d| d.as_secs() as i64)
}

fn person(id: &str, name: &str, handle: &str) -> UserCard {
    UserCard {
        id: id.to_owned(),
        handle: handle.to_owned(),
        name: name.to_owned(),
        ..UserCard::default()
    }
}

fn author() -> UserCard {
    UserCard {
        role: Some("publisher".to_owned()),
        badges: vec![Badge::Creator],
        ..person(AUTHOR, "Swofty", "swofty")
    }
}

fn comment(id: &str, addon: &str, by: UserCard, body: &str, ago: i64, likes: u32) -> Comment {
    Comment {
        id: id.to_owned(),
        addon: addon.to_owned(),
        author: by,
        body: body.to_owned(),
        at: now() - ago,
        likes,
        ..Comment::default()
    }
}

fn reply(id: &str, parent: &str, addon: &str, by: UserCard, body: &str, ago: i64) -> Comment {
    Comment {
        parent: Some(parent.to_owned()),
        ..comment(id, addon, by, body, ago, 0)
    }
}

/// The thread on `addon`, sorted by `sort`. `me` writes two of its comments.
pub(super) fn thread(addon: &str, me: Option<&str>, sort: Sort) -> Thread {
    let me = person(me.unwrap_or(ME), "You", "you");
    let jordi = person(swofty_core::social::mock::JORDI, "Jordi", "jordi");
    let ashton = UserCard {
        badges: vec![Badge::Supporter],
        ..person("100000000000000003", "Ashton", "ashton_r")
    };
    let staff = UserCard {
        role: Some("staff".to_owned()),
        badges: vec![Badge::Staff],
        ..person("mock-staff", "Kenny", "kenny")
    };
    let mia = person("mock-mia", "Mia Lindqvist", "mia");
    let raf = person("mock-raf", "Rafael", "raf_77");
    let pinned = Comment {
        pinned: true,
        replies: 2,
        first_replies: vec![
            reply(
                "k_r1",
                "k_pin",
                addon,
                jordi.clone(),
                "Thanks, that fixed it for me.",
                3_000,
            ),
            reply(
                "k_r2",
                "k_pin",
                addon,
                ashton.clone(),
                "Same here, works on EA too.",
                2_400,
            ),
        ],
        ..comment(
            "k_pin",
            addon,
            author(),
            "Version 0.3 is out. If the game crashes on the first race weekend, turn the addon off and on again in Library so it rebuilds. Changelog: https://launcher.swofty.net/news",
            86_400,
            42,
        )
    };
    let busy = Comment {
        replies: 6,
        first_replies: vec![
            reply(
                "k_b1",
                "k_busy",
                addon,
                raf.clone(),
                "Mine too. It happens at Monza only.",
                9_000,
            ),
            reply(
                "k_b2",
                "k_busy",
                addon,
                author(),
                "Got it, I can see it in the logs you sent. A fix goes out this week.",
                8_000,
            ),
            reply("k_b3", "k_busy", addon, mia.clone(), "Thank you!", 7_000),
        ],
        ..comment(
            "k_busy",
            addon,
            jordi.clone(),
            "The AI stops in the pit lane after the second stop. Anyone else?",
            10_800,
            17,
        )
    };
    let mut items = vec![
        pinned.clone(),
        busy,
        comment(
            "k_mine",
            addon,
            me.clone(),
            "Best career mod so far. The R&D tree finally makes sense.",
            5_400,
            9,
        ),
        Comment {
            edited_at: Some(now() - 1_200),
            ..comment(
                "k_mia",
                addon,
                mia,
                "Is there a way to keep my 2024 save when I update?\nI'd rather not start over.",
                20_000,
                6,
            )
        },
        comment(
            "k_staff",
            addon,
            staff,
            "Reminder: report crashes with Send logs so the author gets the details.",
            40_000,
            12,
        ),
        Comment {
            deleted: true,
            body: String::new(),
            replies: 1,
            first_replies: vec![reply(
                "k_d1",
                "k_gone",
                addon,
                ashton.clone(),
                "Please keep it friendly.",
                50_000,
            )],
            ..comment("k_gone", addon, raf.clone(), "", 60_000, 0)
        },
        comment(
            "k_ashton",
            addon,
            ashton,
            "Works great with the 2026 calendar.",
            90_000,
            4,
        ),
        comment(
            "k_raf",
            addon,
            raf,
            "Could you add the old Imola layout?",
            120_000,
            2,
        ),
        comment(
            "k_mine2",
            addon,
            me,
            "Small thing: the tooltip on the budget slider is cut off at 1080p.",
            200_000,
            1,
        ),
        comment(
            "k_jordi2",
            addon,
            jordi,
            "Played a full season in one weekend. 10/10.",
            400_000,
            3,
        ),
    ];
    if sort == Sort::New {
        items.sort_by_key(|c| std::cmp::Reverse(c.at));
    } else {
        items.sort_by(|a, b| b.likes.cmp(&a.likes).then(b.at.cmp(&a.at)));
    }
    Thread::from_page(Comments {
        count: 22,
        comments: items,
        next: None,
        pinned: Some(pinned),
    })
}

/// A made-up comment count for an addon whose thread isn't loaded, steady for each `addon`.
pub(super) fn count(addon: &str) -> u32 {
    addon.bytes().map(u32::from).sum::<u32>() % 48
}

/// The replies past the first three to the comment `parent`.
pub(super) fn replies(parent: &str) -> Comments {
    let raf = person("mock-raf", "Rafael", "raf_77");
    let jordi = person(swofty_core::social::mock::JORDI, "Jordi", "jordi");
    Comments {
        comments: vec![
            reply("k_b4", parent, "", raf, "Fixed in 0.3.1 for me.", 6_000),
            reply("k_b5", parent, "", author(), "0.3.1 is out now.", 5_000),
            reply("k_b6", parent, "", jordi, "Confirmed, thanks.", 4_000),
        ],
        ..Comments::default()
    }
}

/// The comment the server would send back for `body` posted by `me`.
pub(super) fn posted(addon: &str, me: Option<&str>, body: &str, parent: Option<String>) -> Comment {
    Comment {
        id: format!(
            "k_new_{}",
            SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .map_or(0, |d| d.as_nanos())
        ),
        parent,
        ..comment("", addon, person(me.unwrap_or(ME), "You", "you"), body, 0, 0)
    }
}
