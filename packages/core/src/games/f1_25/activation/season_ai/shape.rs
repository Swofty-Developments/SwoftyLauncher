use swofty_formats::erp::{ErpFile, Resource};
use swofty_formats::pkg::{Node, Pkg, Value};

use super::{Fit, Original, VpSet, axes, data_of, field, floats, parse_vp, pkg_of, sets, variation};

/// What decides whether AI data can be scaled at all, without the speeds, which only decide the result: scaling
/// needs an added track's data, the season's and the 2025 original's to have the same sets in the same order.
#[derive(Debug, Clone, PartialEq)]
pub struct Shape {
    variation: Option<String>,
    corners: Option<Vec<Corner>>,
    laps: Option<Vec<Vec<Lap>>>,
}

#[derive(Debug, Clone, PartialEq)]
pub(super) struct Corner {
    axes: [Option<Value>; 2],
    speeds: Option<usize>,
    radii: Option<usize>,
}

#[derive(Debug, Clone, PartialEq)]
pub(super) struct Lap {
    axes: [u8; 20],
    empty: bool,
}

impl Corner {
    fn of(set: &Node) -> Self {
        let axis = |key: &str| match field(set, key) {
            Some(Node::Val(v)) => Some(v.value.clone()),
            _ => None,
        };
        let count = |key: &str| Some(floats(field(set, key)?)?.len());
        Self {
            axes: ["grip", "weather_tyre"].map(axis),
            speeds: count("speedList"),
            radii: count("distanceList"),
        }
    }

    fn lines_up(&self, season: &Self, fit: Fit) -> bool {
        self.axes == season.axes
            && self.speeds.is_some()
            && season.speeds.is_some()
            && (self.speeds == season.speeds
                || (fit.resamples_corners() && self.radii == self.speeds && season.radii == season.speeds))
    }
}

impl Lap {
    fn of(set: &VpSet) -> Self {
        Self {
            axes: axes(set),
            empty: set.times.is_empty(),
        }
    }
}

fn corners_of(pkg: &Pkg) -> Option<Vec<Corner>> {
    Some(sets(pkg)?.iter().map(Corner::of).collect())
}

fn laps_of(data: &[u8]) -> Option<Vec<Vec<Lap>>> {
    let blocks = parse_vp(data)?;
    Some(
        blocks
            .iter()
            .map(|b| b.sets.iter().map(Lap::of).collect())
            .collect(),
    )
}

fn same_laps(added: &[Vec<Lap>], season: &[Vec<Lap>]) -> bool {
    !added.is_empty()
        && added.len() == season.len()
        && added
            .iter()
            .zip(season)
            .all(|(a, s)| a.len() == s.len() && a.iter().zip(s).all(|(a, s)| a.axes == s.axes && !a.empty))
}

impl Shape {
    pub fn of(resources: &[Resource]) -> Self {
        let data = |ext: &str| {
            let end = format!(".{ext}");
            let found = resources.iter().find(|r| r.name.ends_with(&end))?;
            found.fragments.first()?.data().ok()
        };
        let pkg = |ext: &str| Pkg::parse(&data(ext)?).ok();
        Self {
            variation: pkg("acpd").and_then(|p| variation(&p)),
            corners: pkg("copd").and_then(|p| corners_of(&p)),
            laps: data("vp_times").and_then(|d| laps_of(&d)),
        }
    }

    /// Whether renaming the team `name` in the data could change its shape.
    pub fn names(&self, name: &str) -> bool {
        let named = |axis: &Option<Value>| matches!(axis, Some(Value::Str(s)) if s == name);
        self.variation.as_deref() == Some(name)
            || self.corners.iter().flatten().any(|c| c.axes.iter().any(named))
    }

    pub(super) fn is_level_of(&self, season: &Original) -> bool {
        self.variation.is_some() && self.variation.as_ref() == season.variation()
    }

    /// False only when no 2025 original can make the season's data fit: it would have to have the same sets as
    /// both, which differ.
    pub(super) fn lines_up(&self, season: &Original, fit: Fit) -> bool {
        let corners = matches!(
            (&self.corners, season.corners()),
            (Some(a), Some(s)) if a.len() == s.len() && a.iter().zip(s).all(|(a, s)| a.lines_up(s, fit))
        );
        corners && matches!((&self.laps, season.laps()), (Some(a), Some(s)) if same_laps(a, s))
    }
}

impl Original {
    fn opened(&self) -> Option<ErpFile> {
        ErpFile::open(&self.path).ok()
    }

    fn variation(&self) -> Option<&String> {
        let read = || variation(&pkg_of(&self.opened()?, "acpd")?);
        self.read.variation.get_or_init(read).as_ref()
    }

    fn corners(&self) -> Option<&Vec<Corner>> {
        let read = || corners_of(&pkg_of(&self.opened()?, "copd")?);
        self.read.corners.get_or_init(read).as_ref()
    }

    fn laps(&self) -> Option<&Vec<Vec<Lap>>> {
        let read = || laps_of(&data_of(&self.opened()?, "vp_times")?);
        self.read.laps.get_or_init(read).as_ref()
    }
}
