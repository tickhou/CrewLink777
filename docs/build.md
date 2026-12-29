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
python3 tests/delayed_link.py --matrix
tools/package.sh
```

To repeat the shared FMC delay and duplicate test after `tools/test.sh`, run `.build/shared_fmc-test --soak`. For the corresponding Windows test after `tools/test.sh --wine`, use `WINEPREFIX="$PWD/.build/wine" wine64 .build/shared_fmc-test.exe --soak`. These tests use simulated time and no simulator connection.

The optional offline illustrated guide requires macOS with pkg-config and Cairo. Run tools/preview.sh and python3 tools/quickstart.py before packaging. If using Intel Cairo with Rosetta, prefix the first command with PREVIEW_ARCH=x86_64. The script uses the real panel draw calls, an offline GL adapter and example values. The plugin itself uses Core Text or Windows GDI with the XPLM drawing fallback and has no Cairo dependency.

Running `python3 tools/quickstart.py` generates the general guide and the Windows introduction from `tools/windows-start.html`. When both HTML files exist, `tools/package.sh` also creates a Windows-only zip with `START-HERE.html` and its own SHA-256 checksum. Regenerate the images and guides after changing a panel or version.

Run `tools/build.sh mac` or `tools/build.sh win` for a single target. The installer archive requires both outputs. `tools/test.sh --wine` additionally compiles and runs the Windows tests via wine64 in an isolated prefix and exercises each platform as the TCP host. The latency harness uses the Python 3 standard library. After compiling the native tests, run `.build/test soak` for the longer 360-cycle two-seat exercise.

The delay test starts two local test processes and a loopback TCP proxy. Without `--matrix` it adds 65–125 ms each way. The full run includes a short path, both asymmetric directions and a 155–195 ms delay each way. The proxy preserves TCP ordering. It does not change the computer's network settings or launch X-Plane.

The repository excludes the SDK, local simulator settings and build caches. Output is under `dist/`. For the illustrated package, run `tools/preview.sh` and `python3 tools/quickstart.py` after building. Use `python3 tools/fo-station.py --package` to build the browser station separately. Run `python3 tests/install_test.py` to check temporary-folder upgrades, recovery, redirects and interruption.

After committing the intended source on main, run `python3 tools/release_assets.py stage dist/release` to collect the archives, a snapshot of HEAD and SHA256SUMS. Add `--demo path/to/preview.mp4` to include a reviewed offline demo.

For a new public repository only, `tools/publish.command --check` checks a clean main branch and prepared release assets in dist/release/ (or CREW_RELEASE_DIR). With GitHub CLI authenticated and a reviewed bundle, `tools/publish.command --publish OWNER` creates OWNER/CrewLink777, pushes main and uploads a prerelease. It will not replace an unrelated existing repository or release. Keep private planning materials outside the repository and the release folder.

## Motion benchmark

Run `tools/motion-benchmark.sh` on macOS with the SDK in place. It builds an isolated optimized executable with fake XPLM datarefs. Each run warms up 300 frames and measures five batches of 20,000 calls to sample, follow and the post-physics callback. The allocation counter covers calls to the ordinary C++ operator new in that executable during each batch. Compare builds on the same computer. The harness excludes transport, the UI, FF code, scenery and rendering, so these timings cannot predict simulator FPS.

## Check an installed Mac copy

Once the build is installed, pass each trusted simulator root to `python3 tools/check-mac-install.py`. The script verifies that the installed Mac file matches the local build, checks its signature and XPLM imports, then uses a temporary loader to resolve each available architecture and the five plugin entry points. Run on Apple Silicon with Rosetta for Intel coverage. No plugin callbacks run and no files are written into the simulator.

## Windows checks

Run `tools/simulator-test.sh --wine` to run the SDK fixture twice, natively and as a Windows x64 executable in the local Wine prefix. It substitutes SDK callbacks, rendering and clipboard functions. The test requires assertions enabled. The shipping plugin uses the native clipboard.

For a separate binary load check, compile `tests/windows_load.c` with Zig using `zig cc -target x86_64-windows-gnu -municode tests/windows_load.c -o windows-load.exe`. Pass two absolute Windows paths in order, first the simulator's trusted `Resources/plugins/XPLM_64.dll`, then the built `CrewLink777/win_x64/CrewLink777.xpl`. This process loads both binaries, checks the five plugin entry points and unloads them. In-game verification still requires X-Plane.

## Dependencies and protocol

The repository includes the unmodified C source, header and licence of [Monocypher 4.0.3](https://monocypher.org/download/). The upstream release archive was checked against its published SHA-512 digest. The installer carries its notice in `docs/Monocypher-LICENCE.md`.

Protocol 16 uses a fresh 128-bit private invitation, two random challenges, directional HMAC-SHA256 key derivation and separate join and acceptance proofs. The ordered data stream uses [Monocypher authenticated encryption](https://monocypher.org/manual/aead) with independent contexts in each direction and checked sequence numbers. Pairing and frame lengths remain visible. No forward secrecy is claimed. Do not reuse or publish invitations. A paired pilot has authority over shared cockpit inputs. Never invite a stranger.

## macOS userspace Tailscale

The macOS bundle includes a per-user adapter for an existing [userspace daemon](https://tailscale.com/docs/reference/faq/other-vpns). It does not install, launch, restart or manage a daemon. Ordinary LAN and native Tailscale users need no file.

- Opt in only on a Mac that already has this setup. The file `~/Library/Application Support/CrewLink777/tailscale.conf` holds two lines. Line one is the directory name of an existing private service under the same Application Support root, with characters A–Z, a–z, digits, underscore or hyphen. It must contain the running user's Unix socket `control.sock`. Line two is that service's loopback SOCKS5 port, decimal 1024–65535 excluding 49777. Keep each directory private to the user (0700) and the configuration at 0600. Never include this file in a release.
- A background worker reads `GET /localapi/v0/status?peers=false` through the Unix socket on initialization and refresh. It bounds the status reply to 64 KiB and network I/O to 750 ms. An installed but unavailable service does not fall back to another interface for a Tailscale invitation. The host listens on 127.0.0.1 and advertises the local service's IPv4 address. The FO uses a non-blocking SOCKS5 handshake to that private range on TCP 49777. Session records are unchanged. The profile assumes this range belongs to the configured service. Move the file aside while the sim is closed to return to native network selection.
- For offline regression, `tools/test.sh --wine` includes local dial parsing tests. Then, only on a configured Mac with the service running, `tools/test-mac-tailscale.sh --wine` checks profile loading and pairs both seats through the local device's own address. It uses simulated cockpit data with a temporary loopback listener on TCP 49777. Run separately from the other SDK tests. The local Windows binary uses Wine. No external recipient or peer network test is implied.

## Standalone FO station

`python3 tools/fo-station.py --package` builds a portable browser page, an optional Mac address helper and a separate ZIP in `dist`. No simulator SDK, browser extension or plugin installation is required. The helper requires Python 3 at `/usr/bin/python3`. The generated HTML bundles local CSS, original SVG icons and three 1920 px JPEGs from `tools/fo-photos/`. The [photo credits and licenses](fo-station.md#照片署名) are also available from the camera button inside the HTML file. The actual remote devices load from the Captain's FF service after explicit submission.

Run `node tests/fo_address_test.js` and `python3 -I -B -S tests/fo_address_mac_test.py`. For the local mock browser checks, use Node with `playwright-core` (tested with 1.56.1) on the module search path and `node tests/fo_station_test.js`. Override `CHROME_PATH` for a different local Chrome executable. The browser test uses intercepted synthetic pages and never connects to the simulator. `node tests/fo_station_preview.js` writes local UI screenshots under `.build/station/preview`. It uses the original SVG fixtures in `tests/fo_sample_instruments.js` and adds an offline label to the instrument views. No sample instruments are included in the app.

## Implementation notes

- All XPLM calls run on X-Plane's callback thread. Nonblocking TCP uses bounded send and receive queues. No arbitrary dataref names or command strings are accepted from the network.
- The paired endpoints check the aircraft identity and a BLAKE2b digest of the ordered control table before intersecting the two capability masks. Non-FF aircraft use a short ACF fingerprint normalized for CRLF. See identity.hpp, profiles.hpp, laminar.hpp and ff_controls.hpp. Up to 30 updates per second carry sequence numbers, a monotonic timestamp, an echo for delay estimates, motion, control authority, selected state changes and command events. Both supported platform families are little-endian.
- The Captain resolves simultaneous edits to a shared value. Commands have begin, end and one-shot phases. Held commands are released on disconnection and after a five-second guard interval for ordinary keys. The two FF reverse-idle holds release on a ground or authority change and have a 45-second guard. Locally replayed events are suppressed. Selected 3D button animations provide a fallback when a click bypasses X-Plane commands.
- Only the monitoring seat applies received motion. It converts geodetic position using XPLMWorldToLocal and predicts briefly using velocity. It updates the orientation quaternion while leaving the simulator's physics enabled. See [Moving the Plane](https://developer.x-plane.com/article/movingtheplane/).
- The OpenGL window draws in X-Plane callback coordinates. The SDK fixture checks callback wiring and bounds with placeholder font metrics. Actual rendering requires a simulator check.

- The weight adapter uses [X-Plane load station semantics](https://developer.x-plane.com/article/weightbalance-and-load-stations/). It treats virtual one-kilogram stations as legacy payload. It uses locally bounded tank ratios and distinct limits for the two supported airframes. These are simulator sanity checks and do not authorize dispatch or establish real flight limits.
- The monitoring seat writes FF yoke animation floats after the flight model only if writable. The MCP compares available lamps, windows and X-Plane modes. It never treats a raw autopilot flag as a target. See [X-Plane autopilot datarefs](https://developer.x-plane.com/article/accessing-the-x-plane-autopilot-from-datarefs/).

- The route adapter recognizes [X-Plane 1100 flight plans](https://developer.x-plane.com/article/flightplan-files-v11-fms-file-format/). It revalidates the route on receive, keeps it in memory until local acceptance and uses BLAKE2b to compare the normalized contents. The ten-character name is a display identifier. File reuse requires matching content. No automatic execution, directory creation or file replacement is allowed.

## Local bug reporting

The in-process tests include `tests/bug_log_test.cpp` and `tests/plugin_test.cpp`. The native test can write a synthetic example to an unused path with `.build/bug_log-test .build/example.log`. Open `tools/bug-report.html` in a browser and select that file. No server is needed. To exercise the truncated-file view, use a disposable copy and omit the last END line.

The sampler copies a small set of values into a bounded queue, with 128 entries. The file has a versioned header, elapsed times, markers, cumulative counters and a final summary. File creation and header write take place on explicit user start. The worker handles ongoing output and never calls XPLM. Recording diagnostic logs adds no wire fields. The viewer aligns logs using the recorded start epoch and monotonic elapsed time.

## Protocol 16 interface checks

- The maximum record test includes AFDS (24 bytes), FMS summaries (80 bytes), radio feedback (15 bytes) and, for FF, optional EFB touch (4 to 45 bytes) and saved flag comparison (1 to 64 bytes). ExtraSystems also contains 15 bytes for engine state. Command records pack the phase into the two high bits of the 16-bit button index. Load snapshots add a 32-bit slot-capacity digest and CDU snapshots add a one-byte magenta row. Message 15 carries only a validated 32-byte saved FMC digest and a zero-length state list. Invitations from protocols 15 and older cannot join. Use a matching build on both sides.
- Rebuild <code>tools/preview.sh</code> before <code>python3 tools/quickstart.py</code>. The guide needs the detail view images including preview-engine.png. The package includes the optional MV3 helper next to the plugin directory. No server is installed.
- Run <code>node tests/efb_browser_test.js</code> on Node 20+ to exercise the production browser scripts with synthetic input and a mocked loopback API. This runs in tools/test.sh when Node is available. No actual FF device or extension installation is required for the test.
- Run the two new XP12 cases in tests/test.cpp through tools/test.sh. They cover a full session from matching model negotiation through EFB dispatch, tow disarm, xPilot role change and pause. Individual test binaries exercise FMS, AFDS, failure flags, voice and EFB boundary checks.

- For FF the authenticated hello includes AIRAC codes, revision and three 32-byte digests. Only one bounded hello may wait for the disk worker. No control frame can be applied until these checks succeed. No SDK calls run on the worker. Test with `.build/navdata-test` or pass an absolute XP root and FF aircraft directory for a read-only check. Native text comparisons ignore CR characters.
- ExtraSystems flags 32, 64 and 128 request the BP follower, EFB navigation keys and service animations. Bridge state carries both jetway permissions separately. BP model IDs are limited to the three local standard tug names. Interface absence permits status comparison only. Both seats must be parked offline to arm these features.
- The shared situation field schema is version 3. It validates up to 26 named modules, including supported station and fuel entries, thrust management, standby instruments, radio receivers, inactive service flags and EFB power and brightness. Check structure, ranges and saved load consistency before publishing a copy.
- Record 17 authorizes an optional FO terminal for a single Captain-side FF CDU. Messages have fixed sizes of 19 bytes for the FO heartbeat, 20 for a stroke, 25 for host status or 57 for an authorized frame. Each side advertises its selected unit and echoes a recent peer sequence. Generations invalidate earlier permissions. A stroke needs a single-use grant younger than one second, a matching visible frame digest, an unchanged full local display and a fresh paired link. A key is never automatically retransmitted. A 1.5-second acknowledgment timeout disarms the input channel. Operator selection and actual dispatch independently guard against a stale screen.
- The host resolves one of 64 local commands for L, R or B (display C). It rereads the native 14 × 24 display before dispatch, verifies the prompt and rejects writes to an unrecognized scratchpad. The expected echo of FO-entered characters is checked locally. ACK means that the command was dispatched to XPLM. A native FF response must still be observed. The selected CDU bypasses the ordinary dual-command path during the session. Other units keep the standard two-seat behavior.
- Record 16 carries a request, availability status or one filtered 13 × 24 character grid with attributes (631 bytes maximum). Both seats select the same unit. A display echoes a recent FO request. Expiry is measured from that request, including link delay. Pause, stale links and disconnect revoke consent. The local comparison keeps a row mask only. These messages never change guidance or a command queue.
- ExtraSystems **options** bit 16 is separate from the **consent** mask. It arms the FF damage-to-XP sensor exercise. The FO watches new stable damage transitions, uses a fixed local failure list and verifies each eligible XP write once. See `ff_fault_follow.hpp` and `training.hpp`.
- Protocol 16 keeps one-byte value indices and supports up to 256 possible indices. ExtraSystems has separate options for guarded controls, temporary EFB actions, reverse breaker pulls and XP doors. Capability maps include both guard positions and observed door commands. The FF web service base port is sent only after host opt-in. Device paths are fixed locally. See `ff_devices.hpp`.
- The optional XP readings occupy up to 193 bytes and sample local data at 5 Hz. The receiver checks valid ranges and tracks differences persisting for two seconds. Local diagnostic lines include `xp_seen`, `xp_diff`, `xp_first` and `door_diff`. Rebuild and run `.build/system_readings-test`, `.build/ff_devices-test` and the twin SDK fixtures after changing these fields.

- The ordered schema includes the breaker identifiers, ground states, fault lights, XP failure keys and autopilot mode identifiers. Capability 2 indicates a button animation source without a local command. An observation-only endpoint never actuates it.
- The FF comparison accepts a named CLCHECK slot for the loaded model and simulator version. It compares at most 2,048 saved state codes using normalized labels, preserving duplicate positions. Only saved scenario collections contribute to the scenario digest. Record types 5 and 6 carry comparison data. Type 7 is a time cue. It cannot trigger a failure.
- The 832 XP failure candidates are a union of public scalar writable failure_enum identifiers. Regenerate with tools/failure-list.py and the XP11 and XP12 Resources/plugins/DataRefs.txt files when changing the protocol. Only fault states 0 and 6 are written in offline training. The Captain's scheduled event becomes a fault only when it fires. The FO skips locally scheduled switches. Each poll is approximately 250 ms apart. More than eight changes in one incoming batch stops generic FO failure training.
- FF breaker channels probe physical position and optional discrete controls. Only a discovered directional set command or writable status with matching resting state is eligible. No breaker animation is written. Position feedback alone cannot establish system failure.

- Engine follow uses the fixed map in `engine_faults.hpp`. The receiver validates all masks, ownership and per-side state. The role remains CAPT to FO across flight-control handoffs. Both peers explicitly activate while parked. Exact XP events wait 450 ms and indirect in-flight indicators wait 1,250 ms. More than four new engine flags in one frame suppresses the batch. The general channel defers those keys during arming and for 600 ms after the dedicated channel closes. Test interrupted pairing, schedules, independent local events and refusal of duplicate triggers. Check actual FF response separately.
- Record type 8 transports a two-byte exercise selection, the timer layout digest and up to 320 fixed-point microsecond values per frame from Captain to FO. The operation is limited to parked, offline FF peers and 2,048 records. An empty selection allows the FO to create CLTIMERS. XP12 engine selections carry a fixed one-based event and an allowed delay. Each seat must review the offer before saving a separate CLENGINE. The selected FF entry must be unique, enabled and have the agreed timer. Only fresh, clean CLCHECK inputs are eligible. Source files and previous targets are preserved. Type 7 and Compare CLCHECK stay independent of timer sharing.
- Types 9 through 14 handle an offer, consent, chunks, receipt, saved confirmation and cancellation. Only matching XP major versions, matching FF models and builds, stopped on the ground with parking brakes set and xPilot offline, can exchange state. The offer expires in 60 seconds. Payloads are capped at 2 MiB and chunks at 3,072 bytes. The receiver reviews a fresh CLCHECK and has 90 seconds after receipt to finish saving a new CLCREW. A file or session change invalidates the save. Native text archives are checked for supported shape and types. FF interpretation remains external.
- The live CDU check adds four bytes per unit. A local EXEC uses a pre-press sample. When stable display fields or the required sample are unavailable, verify the operation locally at both seats. No full screen image is sent.
- `tools/test.sh` builds `.build/ff_cdu-test`, `.build/ff_exchange-test`, `.build/ff_state_fields-test` and `.build/ff_checkpoint-test`. Run `tools/test.sh --wine` first, then `WINEPREFIX="$PWD/.build/wine" WINEDEBUG=-all python3 tests/mixed_link.py --repeat 3` for three cross-platform runs per direction of both the standard seat and shared situation tests. The host reports readiness before its peer connects. In-process loopback pairs use OS-assigned listening ports.
- ExtraSystems bit 16 is Auto align consent. Both peers must opt in. A flag on an automatic turn distinguishes it from a physical selection. Consent, authority, compatibility, range and local activity are rechecked before actuation. Earlier protocol sessions cannot join this build.
