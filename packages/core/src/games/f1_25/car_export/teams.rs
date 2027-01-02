//! The stock cars of the game: each team's own car archive in the 2026 and 2025 vehicle packages.

use std::path::{Path, PathBuf};

/// A stock car: the season it is from, its team folder, and its car archive.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Car {
    pub season: u32,
    pub team: String,
    pub erp: PathBuf,
}

impl Car {
    /// The folder the editor reads the car from: the team's name and the season's last two digits.
    pub fn id(&self) -> String {
        format!("{}{:02}", self.team, self.season % 100)
    }
}

/// The seasons whose stock cars are exported, newest first.
pub const SEASONS: [u32; 2] = [2026, 2025];

/// The team folders that are not a stock car: the shared archives, the fallback model and My Team's cars.
fn is_team(name: &str) -> bool {
    !matches!(name, "common" | "fom_car" | "ai" | "tyrecompounds")
        && !name.starts_with("myteam_")
        && !name.ends_with(".erp")
}

/// The stock cars of `game`, newest season first and by team name within a season. Only a team with its car archive
/// at `wep/<team>.erp` is listed.
pub fn stock_cars(game: &Path) -> Vec<Car> {
    let mut out = Vec::new();
    for season in SEASONS {
        let root = game
            .join("2025_asset_groups")
            .join(format!("f1_{season}_vehicle_package"))
            .join("teams");
        let Ok(dir) = std::fs::read_dir(&root) else {
            continue;
        };
        let mut teams: Vec<String> = dir
            .filter_map(|e| e.ok())
            .filter(|e| e.file_type().is_ok_and(|t| t.is_dir()))
            .filter_map(|e| e.file_name().into_string().ok())
            .filter(|name| is_team(name))
            .collect();
        teams.sort();
        for team in teams {
            let erp = root.join(&team).join("wep").join(format!("{team}.erp"));
            if erp.is_file() {
                out.push(Car { season, team, erp });
            }
        }
    }
    out
}
