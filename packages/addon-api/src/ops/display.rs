use std::collections::BTreeMap;

use serde::{Deserialize, Serialize};

use crate::asset::Source;

/// The picture the steering wheel's LCD is drawn at, in pixels.
pub const PICTURE_WIDTH: u32 = 1024;
pub const PICTURE_HEIGHT: u32 = 576;

/// The largest number of elements a layout may hold, the 64 children one group of the LCD's scene takes.
pub const MAX_ELEMENTS: usize = 64;

/// A `car.display` op, which takes no car: it sets the steering wheel's LCD for every car, the screen of the stock
/// template the cars share. `layout` is the editor's display object. A version 1 layout takes one `picture`, the
/// 1024 x 576 static art that the editor draws (the background, boxes, bar tracks and static words). A version 2
/// layout holds screens and takes `pictures`: each file name a page of the layout names maps to its source.
#[derive(Debug, Clone, Serialize, Deserialize, PartialEq)]
#[serde(tag = "op", rename_all = "kebab-case", deny_unknown_fields)]
pub enum DisplayOp {
    Display {
        layout: Source,
        #[serde(default, skip_serializing_if = "Option::is_none")]
        picture: Option<Source>,
        #[serde(default, skip_serializing_if = "Option::is_none")]
        pictures: Option<BTreeMap<String, Source>>,
    },
}

impl DisplayOp {
    /// The add-on sources the op reads.
    pub fn sources(&self) -> Vec<&Source> {
        match self {
            DisplayOp::Display {
                layout,
                picture,
                pictures,
            } => std::iter::once(layout)
                .chain(picture.as_ref())
                .chain(pictures.iter().flat_map(|p| p.values()))
                .collect(),
        }
    }

    /// Whether the op takes the pictures of a version 2 layout, which needs the launcher that reads them.
    pub fn takes_pictures(&self) -> bool {
        matches!(
            self,
            DisplayOp::Display {
                pictures: Some(_),
                ..
            }
        )
    }
}
