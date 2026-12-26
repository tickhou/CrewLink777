# CrewLink 777

Two-seat shared cockpit for FlightFactor 777 v2 and selected X-Plane aircraft. **0.6.0-alpha.1 • offline test build**. The two simulators share selected controls over a private IPv4 connection. Each pilot keeps an independent camera and local audio. There is no separate server application.

[机型与按键检查](docs/aircraft.md) · [数据和隐私](docs/privacy.md) · [繁體中文安裝與操作](docs/zh-Hant.md) · [Test plan and limits](docs/verification.md) · [Build instructions](docs/build.md)

No live two-simulator flight or VATSIM flight has been verified. Do the parked tests first and keep the first flights offline. Use appropriate individual licenses for both simulators and aircraft.

## Targets

| Airframe | X-Plane 11.50+ | X-Plane 12 |
| --- | --- | --- |
| FF 777-200ER / B772 | Experimental, requires an XP11-compatible FF aircraft | Targeted |
| FF 777-300ER / B77W | Blocked | Targeted |
| Laminar B738, BE58, C172 steam and C172 G1000 | Experimental | Experimental |
| Laminar A333 | Unavailable | Experimental |
| ToLiss A321 | Partial, XP11-compatible ACF | Partial, XP12 ACF |

The package contains a macOS 11+ universal bundle (Intel and Apple Silicon) and a Windows x64 plugin. Use an OS supported by the aircraft and simulator too. XP11 uses the Intel plugin slice on Mac. For FF both pilots must load the same ICAO and identical six-digit FF v2 build. XP11 ↔ XP12 on B772 is experimental. No support for FF v1, the 777F, unrelated 777 models or mixed airframes.

Additional profiles require the same simulator major version, airframe definition fingerprint, avionics and ordered control mapping. Keep the default Laminar directory names. Floatplanes, AI aircraft, Zibo and LevelUp are excluded. A321 detection requires its bundled smartcopilot.cfg as an identification marker. CrewLink ignores its contents and has no SmartCopilot dependency. Run one shared cockpit plugin at a time.

On these extra aircraft, use the native cockpit view. Shared commands vary by panel. Try **Controls** for a paged list and **Shared controls** for paired counts. The A321 profile covers a subset of FCU, EFIS and system controls, with only MCDU clear keys. Weight and fuel are comparison-only on all extra aircraft. The FF seat offsets, load writes, yoke animations, rotary correction and native CDU protections apply only to FF aircraft.

## Start a session

1. Quit X-Plane. Extract the release ZIP. Copy the **CrewLink777** folder to **Resources/plugins/** on each computer. The paths should end in `CrewLink777/mac_x64/CrewLink777.xpl` and `CrewLink777/win_x64/CrewLink777.xpl`. Remove the folder to uninstall. The Mac bundle is ad-hoc signed and has no notarization. Use a trusted local build if macOS blocks the download.
2. Join the same trusted LAN or private VPN. Load matching aircraft at the same stand, stationary with parking brakes set. Match fuel, payload, equipment, system state, navdata, weather and route. Wait for aircraft initialization. Pair offline at normal speed.
3. Captain selects **Plugins → CrewLink 777 → Host & copy invite** on the correct private IP, then sends the entire invitation privately. This replaces the clipboard contents. The FO copies it and selects **Join from clipboard / FO**. Use matching 0.6.0-alpha.1 builds. Invitations expire after five minutes. After a failed attempt create a new one.
4. On FF, use **Move to my seat** in a 3D view. Manipulate the aircraft directly. The activity strip and crew panel are optional. The panel also has a manual pairing route with the IP and 32 hexadecimal characters.
5. The Captain initially flies. The FO requests control. Match physical controls and verbally confirm before the Captain grants it within 12 seconds. The flying seat supplies motion, throttle, pitch trim, pedal brakes and yoke data. The Captain can always reclaim control. **Disconnect** ends the session.

Open **Plugins → CrewLink 777 → Open crew panel** for the new sidebar. The Captain can choose a private address and copy an invitation here. The FO can join from the clipboard or enter a code. Red hides the panel, yellow reduces it to the activity strip and green centers it. Drag the header to move the window. **Disconnect** ends sharing. The release bundle includes an offline illustrated guide in Traditional Chinese.

## FF cockpit coverage

The FF profile probes 168 value candidates and 549 command candidates, including fallbacks. These counts include multiple paths for a single control. Two-way counts include only common controls. An animation-only sender can drive a peer with the matching command. A receiver without that command displays NO COMMAND. Open **Check shared controls** to compare paired controls and locally observed button motion. The activity strip starts enabled and can be toggled from the menu. Select **Write interface report to Log.txt** after pairing to inspect runtime availability. Look for `[common]`, `COMMAND + ANIMATION`, `VISUAL R/W` and missing interfaces. A detected interface does not guarantee FF accepts it. Do not publish an entire log.

- The plugin captures supported hardware commands and selected 3D animations. Coverage includes the MCP, both EFIS panels, MFD pages, radar, overhead electrical, fuel, air, hydraulic and lighting controls, trim, handles, radios and CDU keys. Each user keeps their own camera, audio and microphone. There is no video or pointer stream.
- FF animated button pulses last at least 95 ms under normal operation. When a sampled up button receives a press, a local 450 ms window checks for movement. A missing indication never triggers a retry. An indication alone cannot confirm a mode change. The SDK can report a [writable dataref](https://developer.x-plane.com/sdk/XPLMDataAccess/) even when a simulator or aircraft overrides it.
- The selector adapter looks for 71 possible sets of absolute commands with stable animation feedback. Where suitable it falls back to paired up/down commands. The two native FF reverse-idle hold commands are restricted to the flying seat while both aircraft are on the ground.
- The flying pilot supplies stock control axes and six FF yoke samples. The other seat applies available writable visual channels after physics. Read-only or internally overwritten animations may stay local.
- Heading, altitude, speed and vertical speed use observed knob movement, selector targets, bounded detents and feedback. The plugin prefers valid numeric FF indications and falls back to simulator selectors. See the [community MCP interface references](https://hubhop.mobiflight.com/aircraft/xplane/flight-factor/b777v2/). Persistent mode, lamp or window differences trigger **MCP DISAGREE**. The plugin never engages modes from a lamp mismatch. Compare the FMA on both machines.
- Corresponding CDU power, top line and last line are checked if exposed. A recognized 14×24 LEGS page can also warn of different visible left-column fixes. This checks only the displayed portion. Some overhead lamps and engine N1 are monitored. Each simulator calculates its own FMC, autopilot and systems. Load the same route, weather and initial conditions. EFB pages, ground operations, failures and internal FF states are outside full replication.
- Motion and input sharing suspend at about 350 ms of stale data or 650 ms smoothed round trip. A 1.4 second timeout, stale queued controls, excessive input rate or large position error ends sharing. Be ready to fly locally. Re-pair parked.

### Autopilot checks

**Autopilot → Targets** compares four selectors. **Modes & lamps** shows raw simulator codes and FF lamp states on both sides. **Auto align** is off by default. Both pilots must opt in while parked, braked and offline. It only acts under Captain control after 1.8 seconds of stable, compatible readings and no observed mode conflict. Small discrepancies can trigger a single bounded correction, with readback between detents. Heading and V/S require explicit units. The feature suspends during FO control and disarms on xPilot connection or link loss. Check the PFDs independently. The adapter does not copy FF internal guidance logic.

## FF failures and switch feedback

Use matching protocol 8 builds. **Check shared controls** includes selector animation readback. Some bounded switches can follow one step at a time, with feedback required before another step. **Match MCP targets / CAPT** sends differing, usable heading, altitude, speed and vertical speed targets. The monitor checks up to 33 X-Plane autopilot indications in addition to the FF window and lamp probes. The activity strip can show remote roll and pitch inputs independently of an FF yoke mesh. No hand or cursor is drawn.

**FF failure scenarios and saved states** is an offline coordination tool. Create the same condition and failure in both FF EFBs, save and choose **Compare saved files** on each computer. The comparison covers saved scenario collections and cannot identify the selected event. Verify it verbally. The Captain can give a five-second cue. Each pilot must press **ACTIVATE** in FF. The two FF systems evaluate their own triggers. Spontaneous internal failures are not automatically replicated.

After the exercise compare EICAS and **FAILED ONLY**. Each pilot may save a fresh FF situation named **CLCHECK** and click **Compare CLCHECK** within five minutes. Reserve this name for the test. It compares the recorded failure states by ordered label fingerprint and displays differences for 90 seconds. CrewLink never loads, edits or transfers the full snapshot.

**FF failures → Random timers** is an experimental, parked offline exercise. Both pilots save a fresh failure-free CLCHECK. Within five minutes the Captain clicks **Send CLCHECK timers**. The FO has 90 seconds to click **Create local CLTIMERS copy**. Only this explicit local action creates a sibling FF situation from the FO's own files with the Captain's saved countdown values. Existing saves are preserved. Disconnect before loading situations. If both are available in FF, load CLCHECK on the Captain side and CLTIMERS on the FO side together, check aircraft state and pair again. Save fresh test slots simultaneously and repeat the send with **Check saved times** on the FO side to count differences within five seconds. Simulator recognition and countdown persistence are unverified. This cannot trigger arbitrary spontaneous FF failures in flight.

**FF circuit breakers** compares up to 122 physical positions. Optional pull following requires both pilots to opt in while parked with parking brakes set and xPilot offline. It can disable equipment. Only new single Captain pulls are eligible, one per second, with no automatic reset or retry. A runtime command or writable state candidate still needs live verification. Never assume that the associated FF system failed simply because a breaker moved.

**Compare systems and offline training** distinguishes ground signals, FF fault lights and common XP failures. **XP failures** and **GPU + chocks** are separate opt-ins, initially off. Enable only while both aircraft are parked and xPilot is offline. New Captain-side XP failures can affect flight. The plugin attempts to restore only failures it introduced, on disarm or disconnect. Ground commands are parked-only. The FF central CDU checks the selected label on recognized service pages. Check the actual equipment on both aircraft.

## Native SimBrief REQUEST and LOAD

Generate an OFP with Detailed Navlog. On each aircraft retrieve the same OFP through FF EFB Navigraph Services. Check ACARS status in MFD → COMM → MANAGER → ACARS on page 2. Select the same CDU and the same inactive RTE page on each side. One pilot presses REQUEST. Wait for LOAD on both units before one pilot selects it. Cross-check the route and procedures before manually activating and executing. This path uses FF’s own datalink. No local file export is required.

CrewLink can recognize REQUEST and LOAD on supported 14-line RTE screens. A detected prompt mismatch, different route number or active route blocks that remote key. No delayed key is queued. Check both displays and complete any pending prompt locally. When neither display exposes recognizable prompts, the ordinary CDU key path remains, so visual confirmation matters. The plugin cannot verify EFB OFP equality or force an ACARS response. See the supplied FF manual under FMC DATALINK.

## Share an exported SimBrief route via CO ROUTE

1. Export the SimBrief X-Plane 11/12 `.fms` plan to the Captain's `Output/FMS plans` directory. In **Plugins → CrewLink 777** choose **Preview latest SimBrief .fms**. Check endpoints, AIRAC and point count. This selects the newest eligible file by modification time regardless of exporter.
2. The Captain chooses **Share previewed route**. The FO verifies the endpoints and chooses **Save shared route**. **Show CO ROUTE** displays a ten-character name on both sides. The plugin saves a normalized CL file using an exclusive new-file operation. It never overwrites a different file or accepts a filename over the network.
3. On the FF CDU RTE page, enter the shared name in CO ROUTE without the extension. Have one person type first to avoid duplicate keys. Check both routes independently before activation. The acknowledgement only confirms matching files. The plugin does not press EXEC.

The parser accepts airport-to-airport [X-Plane 1100 FMS routes](https://developer.x-plane.com/article/flightplan-files-v11-fms-file-format/) up to 96 KiB and 800 points. For native OFP, performance and winds use FF's EFB SimBrief and FMC datalink workflow on each aircraft. Use Detailed Navlog for route uplink. The plugin does not sign in, fetch online plans, share account credentials or replace the actual aircraft load with planned weights.

## FF weight and balance

The Captain owns the load sheet even while the FO flies. Use **Compare weight and fuel** to see both seats in kilograms. With both aircraft parked, stopped and braked, supported payload stations or aggregate payload and zero-fuel CG, plus tank fuel weights, flow from Captain to FO. Gross weight and empty mass are checked. Zero-fuel weight is computed from gross and fuel. The plugin never writes the aircraft definition, maximums or empty mass. Verify the load in FF itself. Passenger lists and ground animations stay local.

In flight, payload and CG writes stop. When both aircraft are airborne with matching payload and CG, only small fuel drift corrections are allowed, up to 20 kg per tank and 30 kg total difference. Two failed readbacks suspend further loading until the discrepancy resolves or the pilots re-pair. A disconnect leaves applied changes in place.

## Different regions and VPN

Select a private IPv4 reachable by the other pilot, for example a mesh VPN address in 100.64.0.0/10. TCP 49777 must be reachable from the FO to that selected host address. If necessary allow this port only from that peer on the private interface. Keep the public internet port closed. An ordinary commercial exit VPN may not provide peer connectivity. No route, firewall or VPN settings are changed by the plugin.

One-time invitations contain a 128-bit random secret. Pairing uses fresh challenges and HMAC-SHA256 proofs. Directional Monocypher XChaCha20-Poly1305 streams protect session records. Send invitations over a private authenticated channel and replace clipboard contents after use. Anyone with an invitation may impersonate a peer or read a captured session. There is no forward secrecy or independent security audit. Use a trusted encrypted tunnel for remote sessions. No central relay, account password, FF key or VATSIM credential is needed by CrewLink.

## Privacy

The plugin exchanges simulation, control, radio role and PTT data directly with the paired peer. This includes available ground and breaker indications. Explicit FF checks send a scenario digest or an ordered list fingerprint with saved failure state bytes. Only **Send CLCHECK timers** sends scheduled countdown values. File paths and full situations stay local. It sends CDU keypresses including letters and numbers. Keep private information off shared controls. Only a deliberate route share sends a validated .fms plan. There is no developer analytics or microphone capture in this build. Disconnect clears recent crew activity. Manual reports remain in local Log.txt. Invites can remain in clipboard history. Other online services have independent privacy rules.

## VATSIM via xPilot

After validating the exact configuration offline, the Captain connects as the visible pilot, e.g. **CPA777**. The FO uses their own account, checks **Observer** in xPilot and appends one letter, e.g. **CPA777A**. Keep these connection roles when changing the pilot flying. CrewLink reads xPilot login status and callsign when available. It sends the role and withholds the callsign by default. For automatic suffix checks both pilots can select **Share xPilot callsign with crew**. The choice resets on disconnect. Sharing stops if the FO is detected as a visible pilot. It cannot disconnect either user from VATSIM. Verify xPilot directly. Audio routing, TX/RX, IDENT and transponder mode remain local. Only the transponder code is shared. The visible pilot handles the flight plan.

## Bind the crew controls

In X-Plane's joystick or keyboard settings, search **CrewLink 777**. Both pilots can bind Radio PTT, handoff and disconnect. The Captain also binds two different priority buttons.

| Command | Effect |
| --- | --- |
| `crewlink777/radio_ptt` | Hold to request the shared radio, release to stop. The FO waits for a grant. An occupied radio requires a fresh press. |
| `crewlink777/captain_priority_ptt` | Captain only. Hold to preempt an FO transmission. The Captain waits for the other plugin to acknowledge release. The FO must release and press again after an interruption. |
| `crewlink777/captain_takeover` | Captain only. Press once to reclaim flight control immediately without FO approval. Does not key the mic. |
| `crewlink777/handoff` | Request, grant or return flight control. |
| `crewlink777/disconnect` | Both seats can immediately disconnect locally and release plugin-owned held inputs and PTT. |

The ordinary and priority keys coordinate one shared transmission at a time, even with two COM radios. This is a CrewLink convention. No claim of automatic priority logic on a real 777 is intended. Wait for the local PTT indication before speaking, especially over a VPN. A 45-second guard releases a stuck key. The plugin releases its own PTT on link loss, pause, pilot status change or shutdown.

With **both clients offline** the same keys show **DRY** for a silent practice drill. No xPilot command is sent in that mode. Online, CrewLink drives the local xPilot PTT command only while the local pilot holds a crew key. It never captures audio, changes microphone settings or transmits voice data between computers. The panel indicates the requested PTT state and simulator TX selector. Confirm actual transmission in xPilot.

A direct xPilot button, another client, hardware outside X-Plane or voice activation bypasses arbitration. Do not double-bind the same physical button. Retain a separate direct xPilot PTT for independent operation after a link failure. Priority cannot mute another computer's system mic or guarantee that a VATSIM voice server has stopped playback.

See [xPilot PTT](https://docs.xpilot-project.org/docs/xplane/ptt), [xPilot shared cockpit](https://docs.xpilot-project.org/docs/client/shared-cockpit), [voice](https://docs.xpilot-project.org/docs/client/communication) and [VATSIM Code of Conduct B11](https://vatsim.net/docs/policy/code-of-conduct/).

Independent simulator utility. No aircraft assets, account files or activation material are included. See the [FlightFactor license terms](https://forums.x-plane.org/announcement/24-flightfactor-terms-of-use-serial-numbers-please-read/) and [store account policy](https://store.x-plane.org/4-Piracy-Protection_df_15.html).
