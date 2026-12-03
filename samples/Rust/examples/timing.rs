use lwmq::time::{FileTime, Tick};

fn main() {
    println!("\nLwMQ Rust Time Example\n");
    let now = Tick::now();
    println!("Tick sample: {}", now.as_raw());
    let earlier = FileTime::from_ticks(100);
    let later = FileTime::from_ticks(120);
    println!("FILETIME difference: {:?}", later.duration_since(earlier));
}
