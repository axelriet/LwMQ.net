#![cfg(all(feature = "runtime-tests", feature = "time"))]
use lwmq::time::{FileTime, Tick};
use std::time::Duration;

#[test]
fn filetime_units_and_reversed_intervals() {
    assert_eq!(
        FileTime::from_ticks(120).duration_since(FileTime::from_ticks(100)),
        Duration::from_nanos(2000)
    );
    assert_eq!(
        FileTime::from_ticks(100).duration_since(FileTime::from_ticks(120)),
        Duration::ZERO
    );
    assert_eq!(
        FileTime::from_ticks(u64::MAX).as_raw().dwHighDateTime,
        u32::MAX
    );
}

#[test]
fn native_tick_samples_and_reversed_differences() {
    let first = Tick::now();
    let second = Tick::now();
    assert!(second >= first);
    assert_eq!(
        Tick::from_raw(1).duration_since(Tick::from_raw(2)),
        Duration::ZERO
    );
    assert_eq!(Tick::from_raw(second.as_raw()), second);
}
