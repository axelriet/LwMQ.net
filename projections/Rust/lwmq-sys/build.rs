use std::{env, path::PathBuf};

fn main() {
    println!("cargo:rerun-if-env-changed=LWMQ_LIB_DIR");
    println!("cargo:rerun-if-env-changed=LMQ_SDK_LIB");
    let library_dir = env::var_os("LWMQ_LIB_DIR").or_else(|| env::var_os("LMQ_SDK_LIB"));
    if let Some(directory) = library_dir {
        let directory = PathBuf::from(directory);
        assert!(
            directory.is_dir(),
            "LwMQ library directory does not exist: {}",
            directory.display()
        );
        println!("cargo:rustc-link-search=native={}", directory.display());
    }
}
