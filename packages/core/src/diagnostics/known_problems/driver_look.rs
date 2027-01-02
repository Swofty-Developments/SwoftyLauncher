//! F1 25 reading a driver's look record that is not there as it opens the driver of the day screen at the end of a
//! race. The fault addresses are on Steam build 26566308 and the KB build.

use super::Diagnosis;
use super::crash_record::Fatal;

const AT: [&str; 2] = ["F1_25.exe+0x1cba2e8 ", "F1_25.exe+0x1cb86e8 "];

pub(super) fn driver_look_crash(f: &Fatal) -> bool {
    f.frames
        .first()
        .is_some_and(|fault| AT.iter().any(|at| fault.contains(at)))
        && f.record.iter().any(|l| l.trim_end().ends_with("reading 0xc540"))
}

pub(super) fn driver_look() -> Diagnosis {
    Diagnosis {
        id: "driver_of_day_look",
        title: "F1 25 crashed on the driver of the day screen".to_owned(),
        what: "F1 25 crashed as it opened the driver of the day screen at the end of a race. The screen asked for \
               the winning driver's look (helmet and overalls) and the game had none loaded for them."
            .to_owned(),
        steps: vec![
            "Update Swofty Launcher and press Play again.".to_owned(),
            "If it still crashes, turn off the addons that change the grid, the drivers or their helmets and suits."
                .to_owned(),
        ],
    }
}
