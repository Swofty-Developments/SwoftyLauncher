//! The areas of the car a setup changes: what each one does, its values, and where it is on the model.

use swofty_preview::car::{CarScene, Part, Vec3, View};

use crate::features::online::model::{SetupRow, Unit};

pub(super) struct Area {
    pub title: &'static str,
    pub about: &'static str,
    pub rows: &'static [SetupRow],
    /// The tyre compound is listed here.
    pub compound: bool,
    /// Where its arrow points.
    pub at: Vec3,
    /// Where it is looked at from when it is picked.
    pub view: View,
    parts: &'static [Part],
}

const fn view(yaw: f32, pitch: f32, distance: f32, target: Vec3) -> View {
    View {
        yaw,
        pitch,
        distance,
        target,
    }
}

/// The whole car, from its front left.
pub(super) const WHOLE: View = view(-38., 15., 7.6, [0., -0.62, 0.3]);

pub(super) const AREAS: [Area; 10] = [
    Area {
        title: "Front wing",
        about: "More angle makes the car turn in harder and slows it on the straights.",
        rows: &[("front_wing", "Angle", Unit::Plain)],
        compound: false,
        at: [0.62, -2.8, 0.24],
        view: view(-28., 15., 4.4, [0., -2.45, 0.2]),
        parts: &[Part::FrontWing, Part::FrontFlap],
    },
    Area {
        title: "Front suspension",
        about: "Stiffer reacts faster, softer rides the kerbs better. Lower gives more grip until the floor touches the road.",
        rows: &[
            ("front_suspension", "Stiffness", Unit::Plain),
            ("front_anti_roll_bar", "Anti-roll bar", Unit::Plain),
            ("front_ride_height", "Ride height", Unit::Plain),
        ],
        compound: false,
        at: [0.4, -1.95, 0.42],
        view: view(-34., 24., 3.9, [0.1, -1.95, 0.35]),
        parts: &[Part::FrontSuspension],
    },
    Area {
        title: "Front wheels",
        about: "More negative camber grips better in long corners. More toe turns in sharper and wears the tyres faster.",
        rows: &[
            ("front_camber", "Camber", Unit::Degrees),
            ("front_toe", "Toe", Unit::Degrees),
        ],
        compound: false,
        at: [0.72, -2.05, 0.64],
        view: view(0., 9., 4.9, [0., -2.0, 0.34]),
        parts: &[Part::FrontLeft, Part::FrontRight],
    },
    Area {
        title: "Brakes",
        about: "More pressure stops harder and locks a wheel sooner. A lower bias brakes more with the rear and helps the car turn.",
        rows: &[
            ("brake_pressure", "Pressure", Unit::Percent),
            ("brake_bias", "Front bias", Unit::Percent),
        ],
        compound: false,
        at: [0.72, -2.05, 0.335],
        view: view(-64., 13., 5.6, [0.2, -1.1, 0.32]),
        parts: &[Part::Brakes],
    },
    Area {
        title: "Tyres",
        about: "Higher pressure reacts faster and heats up more. Lower pressure puts more rubber on the road.",
        rows: &[
            ("tyre_pressure_fl", "Front left", Unit::Psi),
            ("tyre_pressure_fr", "Front right", Unit::Psi),
            ("tyre_pressure_rl", "Rear left", Unit::Psi),
            ("tyre_pressure_rr", "Rear right", Unit::Psi),
        ],
        compound: true,
        at: [0.86, 1.275, 0.12],
        view: view(-78., 11., 6.6, [0., -0.45, 0.3]),
        parts: &[Part::FrontLeft, Part::FrontRight, Part::RearLeft, Part::RearRight],
    },
    Area {
        title: "Fuel",
        about: "Less fuel makes the car lighter, so it turns, stops and accelerates better.",
        rows: &[("fuel_load", "Load", Unit::Kg)],
        compound: false,
        at: [0.1, -0.22, 0.56],
        view: view(-58., 20., 5.2, [0., -0.4, 0.35]),
        parts: &[Part::Fuel],
    },
    Area {
        title: "Rear wing",
        about: "More angle holds the rear in fast corners and costs top speed.",
        rows: &[("rear_wing", "Angle", Unit::Plain)],
        compound: false,
        at: [0.0, 1.55, 0.97],
        view: view(-146., 15., 4.8, [0., 1.3, 0.6]),
        parts: &[Part::RearWing, Part::RearFlap],
    },
    Area {
        title: "Differential",
        about: "A higher value turns both rear wheels together: more drive out of a corner, and a car that turns less easily.",
        rows: &[
            ("diff_on_throttle", "On throttle", Unit::Percent),
            ("diff_off_throttle", "Off throttle", Unit::Percent),
            ("engine_braking", "Engine braking", Unit::Percent),
        ],
        compound: false,
        at: [0.0, 1.2, 0.38],
        view: view(-128., 22., 4.6, [0., 1.0, 0.35]),
        parts: &[Part::Differential],
    },
    Area {
        title: "Rear suspension",
        about: "Softer puts the power down better. A higher rear turns in more easily and can slide.",
        rows: &[
            ("rear_suspension", "Stiffness", Unit::Plain),
            ("rear_anti_roll_bar", "Anti-roll bar", Unit::Plain),
            ("rear_ride_height", "Ride height", Unit::Plain),
        ],
        compound: false,
        at: [0.42, 1.15, 0.42],
        view: view(-140., 28., 4.2, [0.1, 1.1, 0.35]),
        parts: &[Part::RearSuspension],
    },
    Area {
        title: "Rear wheels",
        about: "Toe-in keeps the rear steady when you accelerate. Less camber gives better traction.",
        rows: &[
            ("rear_camber", "Camber", Unit::Degrees),
            ("rear_toe", "Toe", Unit::Degrees),
        ],
        compound: false,
        at: [0.72, 1.275, 0.6],
        view: view(-180., 10., 4.9, [0., 1.2, 0.34]),
        parts: &[Part::RearLeft, Part::RearRight],
    },
];

impl Area {
    pub(super) fn light(&self, scene: &mut CarScene) {
        for part in self.parts {
            scene.light(*part, 1.);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::features::online::model::SETUP_GROUPS;

    #[test]
    fn every_setup_value_has_one_place_on_the_car() {
        for (key, ..) in SETUP_GROUPS.iter().flat_map(|(_, rows)| rows.iter()) {
            let places = AREAS
                .iter()
                .flat_map(|a| a.rows)
                .filter(|(k, ..)| k == key)
                .count();
            assert_eq!(places, 1, "{key}");
        }
        assert_eq!(AREAS.iter().filter(|a| a.compound).count(), 1);
    }

    #[test]
    fn every_arrow_points_into_the_picture_of_the_whole_car_and_of_its_own_view() {
        for a in &AREAS {
            for v in [WHOLE, a.view] {
                let at = v.project(2.4, a.at).unwrap();
                assert!(at.iter().all(|c| (0.02..0.98).contains(c)), "{} {at:?}", a.title);
            }
        }
    }
}
