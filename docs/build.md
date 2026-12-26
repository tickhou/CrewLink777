# Building CrewLink 777

The reference build uses macOS, Apple Command Line Tools, [X-Plane SDK 4.3.0](https://developer.x-plane.com/sdk/plugin-sdk-downloads/) and Zig 0.13.0 for the Windows cross-build. The SDK target is XPLM 3.0.3. Required platform tools include Apple clang++, codesign, lipo, zip and shasum. There are no runtime packages to install in X-Plane.

Place the extracted SDK at `.build/SDK` or point `XPLANE_SDK` at the directory containing CHeaders and Libraries. Set `ZIG` to an absolute path to the Zig executable. Only macOS builds and the SDK fixture test require Apple tools. Windows is cross-compiled from this same checkout.

```sh
mkdir -p .build
curl -fL https://developer.x-plane.com/wp-content/plugins/code-sample-generation/sdk_zip_files/XPSDK430.zip -o .build/sdk.zip
echo 'b9875ab27b593927b4f9b3e0ddfffe7401ee5dce6d86b50aea0da65f70ff7816  .build/sdk.zip' | shasum -a 256 -c -
unzip -oq .build/sdk.zip -d .build
export ZIG="$(command -v zig)"
tools/build.sh
tools/test.sh
tools/simulator-test.sh
python3 tests/delayed_link.py
tools/package.sh
```

Run `tools/build.sh mac` or `tools/build.sh win` for a single target. The installer archive requires both outputs. `tools/test.sh --wine` additionally compiles and runs the Windows tests via wine64 in an isolated prefix and exercises each platform as the TCP host. The latency harness uses the Python 3 standard library.

The repository excludes SDK files and build caches. Package output is under `dist/`. The optional `tools/publish.command` is a maintainer command for preparing a new private repository in the currently authenticated GitHub user's account. It expects the original clean main branch, a verified local archive and GitHub CLI. It does not install the plugin.

## Implementation notes

- All XPLM calls run on X-Plane's callback thread. Nonblocking TCP uses bounded send and receive queues. No arbitrary dataref names or command strings are accepted from the network.
- The paired endpoints send a common control mask and matching aircraft version before exchanging state. Up to 30 updates per second carry sequence numbers, a monotonic timestamp, an echo for delay estimates, motion, control authority, selected state changes and command events. Both supported platform families are little-endian.
- The Captain resolves simultaneous edits to a shared value. Commands have begin, end and one-shot phases. Held commands are released on disconnection and after a five-second guard interval. Locally replayed events are suppressed. Selected 3D button animations provide a fallback when a click bypasses X-Plane commands.
- Only the monitoring seat applies received motion. It converts geodetic position using XPLMWorldToLocal and predicts briefly using velocity. It updates the orientation quaternion while leaving the simulator's physics enabled. See [Moving the Plane](https://developer.x-plane.com/article/movingtheplane/).
- The OpenGL window draws in X-Plane callback coordinates. The SDK fixture checks callback wiring and bounds with placeholder font metrics. Actual rendering requires a simulator check.
