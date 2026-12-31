# Rule profile tables

These tables hold which rules count in which session, and the names of all infringements and penalties. An addon changes them with [database operations](/reference/ops/database).

Every value below is the stock value of the shipping database. Meanings come from the field names, unless a row says otherwise.

::: warning Not tested in game
None of these values has been changed in game yet. A row counts for the whole game, so it also changes the modes your addon doesn't touch. For your own season add rows of its own, and leave the game's rows as they are.
:::

How hard a penalty is, and what a contact costs, is in [Race tables](/reference/gamedb/race-tables).

## The profiles

`rules.rule_manager_settings.settings_profile` has 32 rows. A row is one kind of session with one setting of the option for rules and flags, or a special event:

`Time_Trial`, `Practice`, `Qualifying`, `Race`, `OSQ`, `Practice_Rules_Off`, `Qualifying_Rules_Off`, `Race_Rules_Off`, `OSQ_Rules_Off`, `Practice_Corner_Cutting_Only`, `Qualifying_Corner_Cutting_Only`, `Race_Corner_Cutting_Only`, `OSQ_Corner_Cutting_Only`, `Formation_Lap`, `Overtake_Challenge`, `Persuit_Challenge`, `Checkpoint_Challenge`, `Time_Attack`, `Autocross_Challenge`, `Drift_Challenge`, `Average_Speed_Challenge`, `Rival_Duel_Challenge`, `Elimination`, `TR`, `Race_Red_Flag`, `Practice_eSports`, `Qualifying_eSports`, `Race_eSports`, `OSQ_eSports`, `Race_Red_Flag_eSports`, `Formation_Lap_eSports`, `Practice_WarmUp`

The rows with `Rules_Off` are for the option at off, those with `Corner_Cutting_Only` for the setting in between, and those with `eSports` for its events. `OSQ` is one-shot qualifying.

## What a profile switches

The switches of the profiles that a race weekend uses. A switch that is off in all of them is left out:

| Switch | `Practice` | `Qualifying` | `Race` | `Race_Rules_Off` | `Race_Corner_Cutting_Only` | `Race_eSports` | `Formation_Lap` | `Time_Trial` |
|---|---|---|---|---|---|---|---|---|
| `anti_griefing.blocking_pit_lane_entry_or_exit` | on | on | on | off | off | off | on | off |
| `anti_griefing.driving_the_wrong_way` | on | on | on | off | off | off | on | off |
| `anti_griefing.no_progression` | on | on | on | off | off | on | on | off |
| `anti_griefing.reversing_off_the_start_line` | on | on | on | off | off | on | on | off |
| `anti_griefing.speeding_in_the_pit_lane` | on | on | on | off | off | on | on | off |
| `blue_flags_enabled` | off | off | on | off | off | on | off | off |
| `car_to_car_collision` | `Strict` | `Strict` | `Regular` | `Off` | `Off` | `Off` | `Regular` | `Off` |
| `corner_cutting` | `Default` | `Default` | `Default` | `Off` | `Default` | `Default` | `Off` | `TimeTrial` |
| `crossing_pit_white_line` | on | on | on | off | off | off | off | on |
| `disqualify_for_accumulated_points` | on | on | on | off | on | off | off | on |
| `drive_through_penalties_enabled` | on | on | on | off | on | on | off | off |
| `ignore_blocking_under_blue_flag` | off | off | off | on | on | on | off | off |
| `ignore_illegal_overtakes.under_yellow_flag` | on | on | off | off | on | on | on | off |
| `ignore_illegal_overtakes.while_corner_cutting` | on | on | off | on | off | off | on | off |
| `illegal_blocking` | `Off` | `Strict` | `Regular` | `Off` | `Off` | `Off` | `Regular` | `Off` |
| `jump_starts_enabled` | off | off | on | off | on | on | off | off |
| `multiplayer.angle_from_racing_line` | on | on | on | on | on | on | on | on |
| `multiplayer.driving_the_wrong_way` | on | off | on | off | on | on | on | on |
| `multiplayer.expected_speed` | on | off | on | off | on | on | on | on |
| `multiplayer.failure_to_accelerate_from_start_grid` | on | off | on | off | on | on | on | on |
| `multiple_warnings.multiplayer_ranked` | off | off | off | off | off | off | off | on |
| `multiple_warnings.multiplayer_unranked` | on | on | on | off | on | on | off | on |
| `multiple_warnings.single_player` | on | on | on | off | on | on | off | on |
| `replace_drive_through` | off | off | off | off | off | on | off | off |
| `replace_stop_go` | off | off | off | off | off | on | off | off |
| `safety_car.allowed_pace.allowed_pace_enabled` | on | on | on | on | on | on | on | on |
| `safety_car.allowed_pace.below_expected_speed` | on | on | on | off | off | on | on | on |
| `safety_car.allowed_pace.exceeding_allowed_pace` | on | on | on | off | off | on | on | on |
| `safety_car.allowed_pace.falling_too_far_back` | on | on | on | off | off | on | on | on |
| `safety_car.car_to_safety_car_collision` | on | on | on | off | off | on | on | on |
| `safety_car.emergency_ghosting` | on | on | on | off | off | on | on | on |
| `stop_go_penalties_enabled` | off | off | on | off | on | on | off | off |
| `wall_riding` | off | off | off | off | off | off | off | on |
| `yellow_flags_enabled` | on | on | on | off | on | on | on | off |

A switch whose name starts with `ignore_` turns a check off, so on means the game looks away.

`multiplayer.angle_from_racing_line` is on in every profile, and `ignore_illegal_overtakes.from_car_to_car_collision_between_different_class_cars`, `ignore_illegal_overtakes.while_corner_cutting_between_different_class_cars` are off in every profile, so no stock session uses them.

## The names of the infringements

`rules.types.infringement_types.infringement_type` has 61 rows. They hold names only. A condition in another table picks from them with a field such as `infringement_types`:

| Subject | Names |
|---|---|
| Flags and blocking | `eBlockingBySlowDriving`, `eBlockingByWrongWayDriving`, `eIgnoringBlueFlags`, `eIgnoringYellowFlag`, `eBlackFlagTimer` |
| Start and safety car | `eReversingOffTheStartLine`, `eJumpStart`, `eSafetyCarToCarCollision`, `eSafetyCarIllegalOvertake`, `eSafetyCarExceedingAllowedPace`, `eVirtualSafetyCarExceedingAllowedPace`, `eFormationLapBelowAllowedSpeed`, `eFormationLapParking`, `eSafetyCarFallingTooFarBack` |
| Contact | `eBigCollision`, `eSmallCollision`, `eCollisionFailedToHandBackPositionSingle`, `eCollisionFailedToHandBackPositionMultiple` |
| Track limits | `eCornerCuttingGainedTime`, `eCornerCuttingOvertakeSingle`, `eCornerCuttingOvertakeMultiple`, `eCornerCuttingRanWideGainedTimeMinor`, `eCornerCuttingRanWideGainedTimeSignificant`, `eCornerCuttingRanWideGainedTimeExtreme`, `eIllegalTimeGain` |
| Pit lane | `eCrossedPitExitLine`, `ePitLaneSpeeding`, `eBlockingThePitLane` |
| Other | `eIgnoringDriveThrough`, `eTooManyDriveThroughs`, `eDriveThroughReminderServeWithinNLaps`, `eDriveThroughReminderServeThisLap`, `eParkedForTooLong`, `eTooManyPenalties`, `eMultipleWarnings`, `eApproachingDisqualification`, `eUnservedStopGoPenalty`, `eUnservedDriveThroughPenalty`, `eLeagueGridPenalty`, `eRetryPenalty`, `eAttributeAssigned` |
| Tyres | `eIgnoringTyreRegulations`, `eTyreRegulationsSelectSingle`, `eTyreRegulationsSelectMultiple`, `eMandatoryPitstop` |
| Lap doesn't count | `eLapInvalidatedCornerCutting`, `eLapInvalidatedRunningWide`, `eLapInvalidatedWallRiding`, `eLapInvalidatedFlashbackUsed`, `eLapInvalidatedResetToTrack` |
| Retirement | `eRetiredMechanicalFailure`, `eRetiredTerminallyDamaged` |
| Parts | `eEngineComponentChange`, `eGearboxChange`, `eParcFermeChange` |
| Pro | `eProLightCollisionCar`, `eProHeavyCollisionCar`, `eProLightCollisionEnv`, `eProHeavyCollisionEnv`, `eProLostControl`, `eProOffTrack` |

What the game uses the rows with `ePro` for hasn't been looked at.

## The names of the penalties

`rules.types.penalty_types.penalty_type`: `eDriveThrough`, `eStopGo`, `eGridPenalty`, `ePenaltyReminder`, `eTimePenalty`, `eWarning`, `eDisqualified`, `eRemovedFromFormationLap`, `eParkedTooLongTimer`, `eTyreRegulations`, `eThisLapInvalidated`, `eThisAndNextLapInvalidated`, `eThisLapInvalidatedWithoutReason`, `eThisAndNextLapInvalidatedWithoutReason`, `eThisAndPreviousLapInvalidated`, `eThisAndPreviousLapInvalidatedWithoutReason`, `eRetired`, `eBlackFlagTimer`, `eSpeedLimit`, `eIncidentPointsAccrued`.

The names probably stand in the game's code as well, so a new row alone wouldn't bring a new penalty.

## Example

Blue flags also in practice, and no penalty for the white line at the pit exit in a race:

```json
{
  "ops": [
    { "op": "set", "select": "rules.rule_manager_settings.settings_profile[_metadata_=Practice]",
      "field": "blue_flags_enabled", "value": "True" },
    { "op": "set", "select": "rules.rule_manager_settings.settings_profile[_metadata_=Race]",
      "field": "crossing_pit_white_line", "value": "False" }
  ]
}
```

Never remove a row: the game reads them all and [crashes on a missing key](/reference/gamedb/reading#missing-keys).

## See also

- [Race tables](/reference/gamedb/race-tables) for the penalties themselves.
- [Sessions](/std/systems/sessions) for rules an addon sets per box.
- [Key schema](/reference/gamedb/schema) for the fields of the main tables, and `re/db/db_keys.tsv` for the code that reads a key.
