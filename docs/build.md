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

The optional offline illustrated guide requires macOS with pkg-config and Cairo. Run tools/preview.sh and python3 tools/quickstart.py before packaging. If using Intel Cairo with Rosetta, prefix the first command with PREVIEW_ARCH=x86_64. The script uses the real panel draw calls, an offline GL adapter and example values. The plugin itself uses Core Text or Windows GDI with the XPLM drawing fallback and has no Cairo dependency.

Run `tools/build.sh mac` or `tools/build.sh win` for a single target. The installer archive requires both outputs. `tools/test.sh --wine` additionally compiles and runs the Windows tests via wine64 in an isolated prefix and exercises each platform as the TCP host. The latency harness uses the Python 3 standard library. After compiling the native tests, run `.build/test soak` for the longer 360-cycle two-seat exercise.

The repository excludes SDK files and build caches. Package output is under `dist/`. The optional `tools/publish.command` is a maintainer command for preparing a new private repository in the currently authenticated GitHub user's account. It expects the original clean main branch, a verified local archive and GitHub CLI. It does not install the plugin.

## Dependencies and protocol

The repository includes the unmodified C source, header and licence of [Monocypher 4.0.3](https://monocypher.org/download/). The upstream release archive was checked against its published SHA-512 digest. The installer carries its notice in `docs/Monocypher-LICENCE.md`.

Protocol 8 uses a fresh 128-bit private invitation, two random challenges, directional HMAC-SHA256 key derivation and separate join and acceptance proofs. The ordered data stream uses [Monocypher authenticated encryption](https://monocypher.org/manual/aead) with independent contexts in each direction and checked sequence numbers. Pairing and frame lengths remain visible. No forward secrecy is claimed. Do not reuse or publish invitations. A paired pilot has authority over shared cockpit inputs. Never invite a stranger.

## Implementation notes

- All XPLM calls run on X-Plane's callback thread. Nonblocking TCP uses bounded send and receive queues. No arbitrary dataref names or command strings are accepted from the network.
- The paired endpoints check the aircraft identity and a BLAKE2b digest of the ordered control table before intersecting the two capability masks. Non-FF aircraft use a short ACF fingerprint normalized for CRLF. See identity.hpp, profiles.hpp, laminar.hpp and ff_controls.hpp. Up to 30 updates per second carry sequence numbers, a monotonic timestamp, an echo for delay estimates, motion, control authority, selected state changes and command events. Both supported platform families are little-endian.
- The Captain resolves simultaneous edits to a shared value. Commands have begin, end and one-shot phases. Held commands are released on disconnection and after a five-second guard interval for ordinary keys. The two FF reverse-idle holds release on a ground or authority change and have a 45-second guard. Locally replayed events are suppressed. Selected 3D button animations provide a fallback when a click bypasses X-Plane commands.
- Only the monitoring seat applies received motion. It converts geodetic position using XPLMWorldToLocal and predicts briefly using velocity. It updates the orientation quaternion while leaving the simulator's physics enabled. See [Moving the Plane](https://developer.x-plane.com/article/movingtheplane/).
- The OpenGL window draws in X-Plane callback coordinates. The SDK fixture checks callback wiring and bounds with placeholder font metrics. Actual rendering requires a simulator check.

- The weight adapter uses [X-Plane load station semantics](https://developer.x-plane.com/article/weightbalance-and-load-stations/). It treats virtual one-kilogram stations as legacy payload. It uses locally bounded tank ratios and distinct limits for the two supported airframes. These are simulator sanity checks and do not authorize dispatch or establish real flight limits.
- The monitoring seat writes FF yoke animation floats after the flight model only if writable. The MCP compares available lamps, windows and X-Plane modes. It never treats a raw autopilot flag as a target. See [X-Plane autopilot datarefs](https://developer.x-plane.com/article/accessing-the-x-plane-autopilot-from-datarefs/).

- The route adapter recognizes [X-Plane 1100 flight plans](https://developer.x-plane.com/article/flightplan-files-v11-fms-file-format/). It revalidates the route on receive, keeps it in memory until local acceptance and uses BLAKE2b to compare the normalized contents. The ten-character name is a display identifier. File reuse requires matching content. No automatic execution, directory creation or file replacement is allowed.

## Protocol 8 interface checks

- The ordered schema includes the breaker identifiers, ground states, fault lights, XP failure keys and autopilot mode identifiers. Capability 2 indicates a button animation source without a local command. An observation-only endpoint never actuates it.
- The FF comparison accepts a named CLCHECK slot for the loaded model and simulator version. It compares at most 2,048 ordered state codes. Only saved scenario collections contribute to the scenario digest. Record types 5 and 6 carry comparison data. Type 7 is a time cue. It cannot trigger a failure.
- The 832 XP failure candidates are a union of public scalar writable failure_enum identifiers. Regenerate with tools/failure-list.py and the XP11 and XP12 Resources/plugins/DataRefs.txt files when changing the protocol. Only fault states 0 and 6 are written in offline training. The Captain's scheduled event becomes a fault only when it fires. The FO skips locally scheduled switches. Each poll is approximately 250 ms apart. More than eight changes in one incoming batch stops generic FO failure training.
- FF breaker channels probe physical position and optional discrete controls. Only a discovered directional set command or writable status with matching resting state is eligible. No breaker animation is written. Position feedback alone cannot establish system failure.

- Record type 8 transports only the timer layout digest and up to 320 fixed-point microsecond values per frame from Captain to FO. The operation is limited to parked, offline FF peers and 2,048 records. The FO must explicitly choose to create CLTIMERS. Only fresh, clean CLCHECK inputs are eligible. Source files and previous targets are preserved. Type 7 and Compare CLCHECK stay independent of timer sharing.
- ExtraSystems bit 16 is Auto align consent. Both peers must opt in. A flag on an automatic turn distinguishes it from a physical selection. Consent, authority, compatibility, range and local activity are rechecked before actuation. Protocol 7 sessions cannot join this build.
