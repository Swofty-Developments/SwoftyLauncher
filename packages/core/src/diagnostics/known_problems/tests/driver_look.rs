use super::*;

fn fault_log(at: &str, read: &str) -> String {
    format!(
        "2027-01-03 17:23:28.760 [2] [crash] #1 first-chance (the game may still handle it) ACCESS_VIOLATION (0xc0000005) on thread 2, 951 s after load, at {at}
2027-01-03 17:23:28.760 [2] [crash]   {read}
2027-01-03 17:23:28.760 [2] [crash]   stack:
2027-01-03 17:23:28.760 [2] [crash]   #0  {at}
2027-01-03 17:23:30.000 [2] [crash] unhandled ACCESS_VIOLATION (0xc0000005) at {at} reached the top-level filter; passing it to the game's filter
"
    )
}

#[test]
fn the_driver_of_the_day_look_fault_is_named() {
    for at in [
        "F1_25.exe+0x1cba2e8 .xtls fn base+0x1cb7710+0x2bd8",
        "F1_25.exe+0x1cb86e8 .xtls fn base+0x1cb5b10+0x2bd8",
    ] {
        let d = diagnose(&ev(&fault_log(at, "reading 0xc540"), &[])).unwrap();
        assert_eq!(d.id, "driver_of_day_look", "{at}");
    }
}

#[test]
fn another_read_or_address_is_not_named() {
    for (at, read) in [
        (
            "F1_25.exe+0x1cba2e8 .xtls fn base+0x1cb7710+0x2bd8",
            "reading 0x10",
        ),
        (
            "F1_25.exe+0x1cba2f0 .xtls fn base+0x1cb7710+0x2be0",
            "reading 0xc540",
        ),
    ] {
        let found = diagnose(&ev(&fault_log(at, read), &[])).map(|d| d.id);
        assert_ne!(found, Some("driver_of_day_look"), "{at} {read}");
    }
}
