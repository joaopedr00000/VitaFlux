#!/usr/bin/env bash
set -euo pipefail
# Same Vita Rust toolchain image used by GreenVita. No external crates.
export RUSTFLAGS="-C target-feature=-neon -C relocation-model=static"
rustc --version
cargo --version
cargo build --manifest-path rust-core/Cargo.toml --target armv7-sony-vita-newlibeabihf -Z build-std=core --release
test -s rust-core/target/armv7-sony-vita-newlibeabihf/release/libvitachat_core.a
