![CrewLink 777 — offline preview of a two-seat handoff](docs/images/crewlink.png)

# CrewLink 777

Practice flying X-Plane with a second pilot. The **0.17.0-alpha.1** plugin shares selected controls over a private IPv4 connection. Each pilot keeps their own view and local audio. No additional server is required.

**Offline alpha.** All preview screens use simulated inputs. Two real FF 777 aircraft on separate computers, a physical Windows PC and VATSIM are still unverified. Use your own licenses and start parked with xPilot offline. This independent project is unaffiliated with FlightFactor and Laminar Research.

## Choose your setup

| Setup | Download | First step |
| --- | --- | --- |
| Two computers, one licensed simulator on each | [Mac](https://github.com/tickhou/CrewLink777/releases/download/v0.17.0-alpha.1/CrewLink777-v0.17.0-alpha.1-macOS-Universal.zip) · [Windows x64](https://github.com/tickhou/CrewLink777/releases/download/v0.17.0-alpha.1/CrewLink777-v0.17.0-alpha.1-Windows-x64.zip) · [Combined ZIP](https://github.com/tickhou/CrewLink777/releases/download/v0.17.0-alpha.1/CrewLink777-v0.17.0-alpha.1.zip) | [Install the plugin](#installation-and-rollback) on each computer to practice handoffs. |
| One powered FF 777 v2 and a browser | [FO station ZIP](https://github.com/tickhou/CrewLink777/releases/download/v0.17.0-alpha.1/CrewLink777-FO-v1.1-alpha.2.zip) | [Open the browser station](#use-one-ff-aircraft-for-both-pilots) for instrument access. The captain retains flight controls. |

[Release notes and checksums](https://github.com/tickhou/CrewLink777/releases/tag/v0.17.0-alpha.1) · [40-second UI preview](https://github.com/tickhou/CrewLink777/releases/download/v0.17.0-alpha.1/CrewLink777-v0.17.0-alpha.1-demo.mp4) · [Supported aircraft](#targets)

**Trying it with a friend?** Start with the [parked two-seat checklist](docs/ground-test.md). If you both have XP12 but different 777 builds, use matching stock C172s for a separate test. [Share a test result](https://github.com/tickhou/CrewLink777/issues/new?template=ground-test.yml) or [report a bug](https://github.com/tickhou/CrewLink777/issues/new?template=bug.yml). Include both versions and the first difference you saw. Keep invites, addresses and raw logs private.

**中文入门** · [繁體中文安裝與操作](docs/zh-Hant.md) · [机型与按键](docs/aircraft.md) · [数据和隐私](docs/privacy.md) · [測試紀錄](docs/iterations-zh.md)

解压插件包后，先打开 `CrewLink777-QuickStart.html` 看图解。Windows 也可以从 `START-HERE.html` 开始。用 `docs/ground-test.html` 填写和导出双机测试记录。

**Development** · [Contributing](CONTRIBUTING.md) · [Build](docs/build.md) · [Test record](docs/verification.md) · [Changes](CHANGELOG.md) · [Private security reports](https://github.com/tickhou/CrewLink777/security/advisories/new)

## Installation and rollback

Quit X-Plane on both computers. Download the plugin ZIP for each computer, verify it against [SHA256SUMS](https://github.com/tickhou/CrewLink777/releases/download/v0.17.0-alpha.1/SHA256SUMS) and extract it. Source archives contain no plugin binaries. Choose **one** installation method per computer.

- **Copy the folder.** Move any previous CrewLink777 folder outside `Resources/plugins`. Copy the extracted `CrewLink777` folder into `Resources/plugins`. To roll back, quit X-Plane and restore the previous folder.
- **Use the installer.** With Python 3 installed, run `Install-Mac.command` on macOS or `Install-Windows.cmd` on Windows. Select the X-Plane root folder. The installer updates only the current platform and saves its previous binary under `CrewLink777-backups` in the simulator root. To roll back, quit X-Plane and copy the saved binary back into the matching architecture folder.

The Mac build supports Apple Silicon and Intel. It is ad-hoc signed and has no Apple notarization. If macOS blocks it, use a [trusted local build](docs/build.md).

CrewLink's own code is under [MIT](LICENSE). See [third-party notices](THIRD_PARTY.md) for library, SDK and photo licenses.

## Use one FF aircraft for both pilots

For a single source of flight calculations, use the separate [FO station](docs/fo-station.md). The Captain runs one powered FF 777. The FO opens `CrewLink777-FO.html` in a browser and uses that aircraft’s actual remote instruments. This mode offers instrument access only. It has no second 3D cockpit, yoke control, xPilot connection or second simulator state to merge. Direct FF web controls can execute changes on the Captain’s aircraft, including EXEC. Use a trusted private network and one input path per CDU.

## Start a session

**Check both installations.** Both pilots should use 0.17.0-alpha.1, protocol 16. Under `Resources/plugins`, the file must be at `CrewLink777/mac_x64/CrewLink777.xpl` on Mac or `CrewLink777/win_x64/CrewLink777.xpl` on Windows.

1. **Park together.** Use the same trusted LAN or a private VPN. Load matching aircraft at the same stand, set the brakes and wait for initialization. Check the aircraft build, load, equipment, systems, weather, route revision and AIRAC. Use normal speed with the simulator unpaused. Pairing leaves your schedule and SimBrief times alone.
2. The **Captain** opens **Plugins → CrewLink 777** and selects **Host & copy invite** next to a private address the FO can reach. On a Mac with the [optional Tailscale adapter](#different-regions-and-vpn), its address appears as **Host via Tailscale**. Hosting replaces the clipboard contents. Send the entire invitation privately.
3. The **First Officer** copies the invitation and selects **Plugins → CrewLink 777 → Join from clipboard** within five minutes. The panel hides after pairing. Try a light switch in the 3D cockpit and confirm its effect on both aircraft. On FF, use **Move to my seat** if needed.

The Captain initially flies. The FO selects **Request, give or return control** in the plugin menu. Match your physical controls and confirm verbally. The Captain uses the same command before the 12-second request expires. If it expires, the FO must request again. The FO can return control and the Captain can reclaim it with **Captain take control**. The flying seat supplies motion, throttle, pitch trim, pedal brakes and yoke data. [Bind these commands](#bind-the-crew-controls) to fly without opening the panel.

### When to open the panel

Use **Plugins → CrewLink 777 → Open crew panel** or click the activity strip. The home screen shows who is flying and lets you hand off control or take it back. **Seat view** selects your FF seat. **Review** opens an issue or offer for inspection. You still choose whether to accept it. **Back to cockpit** hides the panel while sharing continues. **Disconnect** ends the session.

The strip appears for alerts, PTT, handoffs, offers and recent crew actions, including FO inputs. For a persistent strip, turn on **Tools → Activity → Pin activity strip** or use **Toggle activity strip** in the plugin menu. Red hides the panel, yellow minimizes it to the strip and green centers it. Drag the header to move the panel.

Use **Tools** only when you need a specific check or exercise. **Home** returns to the main screen. Ordinary cockpit controls work with the panel closed. Check both aircraft displays even if no alert appears. See the included **CrewLink777-QuickStart.html** for an illustrated guide.

**Pairing help.** The panel also offers **Captain → Host & copy invite** and **First Officer → Join from clipboard**. For manual pairing the Captain selects **Show a code instead** and the FO selects **Enter address and code manually**. Enter the Captain's IP and all 32 hexadecimal characters. If a VPN address disappears on refresh, select a reachable address again. For **Match FF**, align the aircraft versions. Create a new invitation after a failed attempt. See [how cockpit actions reach the other seat](docs/compatibility-research.md).

## Targets

| Airframe | X-Plane 11.50+ | X-Plane 12 |
| --- | --- | --- |
| FF 777-200ER / B772 | Experimental, requires an XP11-compatible FF aircraft | Targeted |
| FF 777-300ER / B77W | Blocked | Targeted |
| Laminar B738, BE58, C172 steam and C172 G1000 | Experimental | Experimental |
| Laminar A333, SR22, RV-10 | Unavailable | Experimental |
| ToLiss A321 | Partial, XP11-compatible ACF | Partial, XP12 ACF |
| Other eligible land airplanes with 1–4 engines | Unavailable | Generic, experimental |

The full package contains a macOS 11+ universal bundle (Intel and Apple Silicon) and a Windows x64 plugin. Use an OS supported by the aircraft and simulator too. XP11 uses the Intel plugin slice on Mac. For FF both pilots must load the same ICAO and identical six-digit FF v2 build. XP11 ↔ XP12 on B772 is experimental. No support for FF v1, the 777F, unrelated 777 models or mixed airframes.

Additional profiles require the same simulator major version, airframe definition fingerprint, avionics and ordered control mapping. Keep the default Laminar directory names. Stock mappings are never assigned to an add-on by ICAO alone. A modified 737 such as Zibo can only enter generic mode if it passes the aircraft checks. A321 detection requires its bundled smartcopilot.cfg as an identification marker. CrewLink ignores its contents and has no SmartCopilot dependency. Run one shared cockpit plugin at a time.

On these extra aircraft, use the native cockpit view. Shared commands vary by panel. Open **Tools → Controls** for the command list or **Tools → Shared controls** for paired counts. The A321 profile covers a subset of FCU, EFIS and system controls, with only MCDU clear keys. Weight and fuel are comparison-only on all extra aircraft. The FF seat offsets, load writes, yoke animations, rotary correction and native CDU protections apply only to FF aircraft.

### Flying other XP12 aircraft

Load the same XP12 aircraft on each computer and park at the same stand. The plugin selects its dedicated mapping first. For other eligible aircraft the pairing line shows **Generic** and the engine count. No separate profile installation is needed. A plane change ends the session, so always pair again after switching.

Generic mode requires matching aircraft definition fingerprints, engine counts, control maps and native XP AIRAC, database and CIFP digests. Compare add-on versions and custom FMS data separately. Only flyable land airplanes with an XP12 ACF, a standard ICAO and one to four supported piston, turboprop or jet engines qualify. Helicopters, VTOL, gliders, seaplanes, AI-only variants and other 777s are excluded.

Before pairing, match flaps, radios, transponder, lights, loading and controls. Valid shared values can follow the Captain at first connection. Check the beacon on both sides and try a heading step. **Tools → Activity** shows each throttle separately. **Tools → Shared controls** lists coverage. A standard command can exist even when an add-on ignores it.

Generic mode covers flight controls and up to 15 standard values and 20 selector commands. Check custom panels, gear, autopilot modes, engine systems and navigation on each aircraft. Special CDU, EFB and engine-exercise functions remain specific to FF. There is no importer for third-party config files.

## Capture a sync bug

Recording is off by default. On each participating computer open **Tools → Bug log** or **Plugins → CrewLink 777 → Bug recorder / local only**, then choose **Start local log**. Start before pairing to include connection problems. During an incident press **Mark bug now** from the menu or bind `crewlink777/mark_bug`. Keep recording for another 20 seconds when possible. Stop with **Stop and save**. Disconnect ends recording too.

Open **CrewLink777-BugReport.html** from the release folder and select one or two `Output/CrewLink777/CL777-*.log` files. Pick a marker or click the latency chart to export a 40-second window as **CrewLink777-report.txt**. Compare clocks before interpreting cross-computer timing. Review the text and add the actions, expected result and actual behavior before sharing. Nothing is submitted automatically.

A local file contains timestamps, versions, seat and control ownership, timing, PTT state, broad command categories, counters, transfer stages and mismatch labels. It omits typed text, callsigns, addresses, keys, positions, routes, images and audio. A 32 MiB cap applies to each file. Delete old logs manually. An interrupted process may lose pending rows.

## Share one Captain-side FMC terminal

On matching XP12 FF 777 v2 aircraft, park with brakes set, Captain flying, both xPilot clients offline and towing disabled. Open a supported page on the Captain’s right CDU. Both pilots select **Tools → CDU → Live FMC results → CDU R**. After both see the page, the Captain selects **Allow FO keys / CAPT flies** and the FO selects **Use CAPT FMC / CAPT flies**. Use L or C instead to share a different unit.

The FO operates the **plugin keypad**. Choose NAV, 123 or ABC. Press PROG once and verify the Captain’s right CDU changes while the left stays on its own page. The Captain’s FF instance handles accepted commands. Confirm the result on its actual display. Only one key may be pending. Acknowledgment confirms dispatch only. The Captain reads back the private scratchpad and handles EXEC, protected uplinks and masked choices locally. No unattended replay.

Ordinary key forwarding is suspended on the selected unit. The FO’s own 3D CDU stays local. The Captain retains flight control with the existing motion follower on the FO computer. Its local FMC, flight directors and autopilot still compute independently. **End shared keys** returns to read-only sharing. **Stop** ends both. Hiding the panel does not revoke access. Check the local routes, active legs and modes on both planes before any transfer of control. Pause, stale link, towing or online xPilot ends remote input.

## Optional XP12 checks

Open **Tools** and choose the relevant item. You can switch tools without returning to the home screen.

- **CDU → Live FMC results** lets the FO see one of the Captain’s supported navigation pages over the existing link. Both seats select the same L, R or C source on matching XP12 FF builds. On the Captain’s CDU, open PROG, LEGS or PERF INIT. Amber ticks flag rows whose visible text differs on the FO’s corresponding page. Each FMC still drives its own guidance. Back leaves sharing active. Stop ends it. The mirror excludes the scratchpad, but shared CDU keystrokes can still be seen by the other pilot.
- **CDU → Route coverage** compares recently viewed RTE or LEGS pages on corresponding left, right and center devices. Review each numbered page in turn. The displays may show different pages. A check covers the available fields in visited pages for 120 seconds. The stock XP FMS comparison is separate.
- **Autopilot → Modes & lamps** adds 12 XP flight director and automatic flight indications. Compatible FPA turns use 0.1 degree steps and readback. The Captain may match a difference of at most one degree manually. Auto align excludes FPA. Always check both flight mode annunciators.
- **FF situations → Live indications** watches up to 22 damage indicators, 18 lamps and 122 breakers. The offline **Watch new CLCHECK saves** option compares fresh saved flags after both seats opt in. It cannot inject or reset a spontaneous FF fault.
- **FF situations → Live indications → FF sensor damage to FO / XP effects** is a separate offline training switch. Park with brakes set, towing off and xPilot disconnected on both machines. Both pilots must enable it. New sustained FF damage on the Captain’s side can fail the corresponding writable XP12 sensor on the FO’s side. Supported cases are left or right AOA, TAT and loss of both ice detectors. No lamp can initiate a write. Check FF separately and repair any induced XP failures manually, even after disconnecting.
- **VATSIM → Voice check** reads PTT, radio selectors, power, tuning and RX indicators in Pilot plus Observer sessions. Use the manual receipt only after hearing the other person through xPilot. It makes no transmission and cannot confirm what ATC heard.
- **Ground ops → EFB → EFB touch link** is a separate opt-in browser experiment for XP12.1.1+ on the default [X-Plane Web API](https://developer.x-plane.com/article/x-plane-web-api/) port 8086. It has no access to in-cockpit 3D touch coordinates. The normal plugin needs no browser extension.

To try the last feature offline, both users can load the extracted `efb-touch` directory as an unpacked Chrome or Edge extension. It requests HTTP access to 127.0.0.1. Keep it outside the plugins folder. Park, apply brakes, disconnect xPilot and turn off tug following on both machines. Copy the same side's **local** EFB link on each computer. Open each locally and check that FF shows the same page and orientation. On both computers click **Arm for 60 seconds**, then the button on the local browser page. Use only one visible FF canvas or image. Try a harmless page change and verify both displays. Reload the bundled extension on both seats. A drag may last up to three seconds and carry two intermediate points in addition to the relative endpoints. A three-gesture queue waits for the local write and the peer browser to acknowledge dispatch. Replay does not reproduce hold timing. Synthetic events may be ignored. Avoid credentials and any operation with lasting effects. Stop if the pages differ. No router or VPN changes are required. See the [walkthrough](docs/zh-Hant.md) and [privacy details](docs/privacy.md).

## FF cockpit coverage

For 40 latching overhead controls the plugin can pair a readable resting state with a native command and check the result. It ignores transient overtravel when identifying switch position. Confirm the available interfaces in **Shared controls**.

The FF profile probes 253 value candidates and 635 command candidates, including fallbacks. These counts include multiple paths for a single control. Two-way counts include only common controls. An animation-only sender can drive a peer with the matching command. A receiver without that command displays NO COMMAND. Use **Tools → Shared controls** to compare paired controls and locally observed button motion. To inspect individual interfaces, choose **Write report to Log.txt** there. Look for `[common]`, `COMMAND + ANIMATION`, `VISUAL R/W` and missing interfaces. A detected interface does not guarantee FF accepts it. Do not publish an entire log.

- The plugin captures supported hardware commands and selected 3D animations. Coverage includes the MCP, both EFIS panels, MFD pages, radar, overhead electrical, fuel, air, hydraulic and lighting controls, trim, handles, radios and CDU keys. Each user keeps their own camera, audio and microphone. There is no video or pointer stream.
- FF animated button pulses last at least 95 ms under normal operation. When a sampled up button receives a press, a local 450 ms window checks for movement. A missing indication never triggers a retry. An indication alone cannot confirm a mode change. The SDK can report a [writable dataref](https://developer.x-plane.com/sdk/XPLMDataAccess/) even when a simulator or aircraft overrides it.
- The selector adapter looks for 75 possible sets of absolute commands covering 203 targets with stable animation feedback. Where suitable it falls back to paired up/down commands. The two native FF reverse-idle hold commands are restricted to the flying seat while both aircraft are on the ground.
- The flying pilot supplies stock control axes and six FF yoke samples. The other seat applies available writable visual channels after physics. Read-only or internally overwritten animations may stay local.
- Heading, altitude, speed and vertical speed use observed knob movement, selector targets, bounded detents and feedback. The plugin prefers valid numeric FF indications and falls back to simulator selectors. See the [community MCP interface references](https://hubhop.mobiflight.com/aircraft/xplane/flight-factor/b777v2/). Persistent mode, lamp or window differences trigger **MCP DISAGREE**. The plugin never engages modes from a lamp mismatch. Compare the FMA on both machines.
- When exposed, FF symbol colors distinguish different magenta rows on matching LEGS pages. A mismatch in the EXEC snapshot blocks the remote replay. Verify the active leg and execute only after checking both displays.
- The Captain can view LEGS on the left while the FO views PERF INIT on the right. Both computers should show that same left/right arrangement. Using the same CDU means sharing its page. The center unit has its own key mapping. Corresponding displays can also be checked for recognized IDENT, procedure, VNAV, TAKEOFF, THRUST, APPROACH, FIX and HOLD information. These checks only cover visible supported fields.
- Corresponding CDU power, top line and last line are checked if exposed. A recognized 14×24 LEGS page can also warn of different visible left-column fixes. This checks only the displayed portion. Some overhead lamps and engine N1 are monitored. Each simulator calculates its own FMC, autopilot and systems. Load the same route, weather and initial conditions. EFB pages, ground operations, failures and internal FF states are outside full replication.
- Motion and input sharing suspend at about 350 ms of stale data or 650 ms smoothed round trip. A 1.4 second timeout, stale queued controls, excessive input rate or large position error ends sharing. Be ready to fly locally. Re-pair parked.

### Autopilot checks

**Tools → Autopilot → Targets** compares four selectors. **Modes & lamps** shows available simulator indications and FF lamp states on both sides. **Auto align** is off by default. Both pilots must opt in while parked, braked and offline. It only acts under Captain control after 1.8 seconds of stable, compatible readings and no observed mode conflict. Small discrepancies can trigger a single bounded correction, with readback between detents. Heading and V/S require explicit units. Conflicting IAS and Mach indications block speed knob forwarding. Match the units manually before another turn. The feature suspends during FO control and disarms on xPilot connection or link loss. Check the PFDs independently. The adapter does not copy FF internal guidance logic.

## Share saved FF state before a flight

Use this experimental option only with a trusted partner, with xPilot offline. Both aircraft must be stationary on the ground, parking brakes set, on the same X-Plane major version and the same FF model and build. Match the engines, auxiliary tank, navdata, options, parking position, fuel and payload. Keep a separate original save. Reserve **CLCHECK** and **CLCREW** for tests.

1. Both pilots save a fresh **CLCHECK** in the FF EFB under **SIMULATION → SITUATIONS**. Pair and open **Tools → FF situations → Shared state** within five minutes.
2. To compare only, each pilot presses **Check saved FMC** within 30 seconds of the other. This compares the validated saved FMC archives and matching aircraft metadata via a digest. A difference may reflect normal differences in save timing. For a transfer the Captain selects **FMC**, **Faults only** (XP12), **AFDS, systems, faults** or **All three**, then **Offer selected state**. For the first exercise choose a situation with no active failures.
3. The FO has 60 seconds to select **Receive into memory**. Within 90 seconds of receipt, use **Review with CLCHECK**, check the group and any reported fault differences and press **Save new CLCREW**. Cancel on unexpected changes. An existing CLCREW is never overwritten.
4. Disconnect before loading. In FF Situations the Captain loads **CLCHECK** and the FO loads **CLCREW**, manually at the same time. Loading can restore other local state, change fuel and activate failures. If either entry is missing or rejected, stop and restore the original situation. Check position, fuel, LEGS, FMA, EICAS and **FAILED ONLY** before pairing again.

For a comparison alone, both pilots save CLCHECK at the same time. Repeat the offer, receive and review steps. The FO can see separate FMC and AFDS file comparisons, the Captain's nonzero fault count and the numbers of different values, timers and fault codes. Click **Cancel** after review. An existing CLCREW can stay in place. Timer differences can reflect different save times.

The XP12 **Faults only** option copies recognized failure states, countdowns and matching MCP, electrical and hydraulic fault records. The FO retains local options, loading, the route and breaker positions. Inspect cleared faults too. This copy does not propagate a spontaneous event in flight.

The other shared groups contain the saved FMC and/or AFDS archives, companion numeric data and, for systems, selected values and failure states and timers. Each FF instance continues to compute independently. Actual FF reload, internal guidance and spontaneous failures have yet to be verified in two running simulators.

During operation, compatible CDU displays support extra comparisons of visible LEGS restrictions, RTE and PERF INIT fields. The receiver skips a remote EXEC when a usable pre-press comparison is missing or differs. Check both sides before continuing. A local press can already have taken effect and hidden route legs are outside this check.

## Engine follow

**XP12 FF 777 v2, offline practice only.** Use the same variant, FF version and CrewLink release on both computers. Stop with parking brakes set after towing, disable tow mode and disconnect both xPilot clients. Open **Tools → Engine link** on each computer and enable **Engine follow / CAPT to FO**. You can also reach **Engine link** from **FF situations**. Wait for **On** on both. You can leave general XP failures off. The Captain remains the source even when the FO is flying.

- New XP power loss, flameout, fire, separation, seizure and compressor stall events can follow on the corresponding side. The FO waits at least 0.45 seconds for a local event. The channel ignores existing faults at pairing and preserves the FO's own schedules. Disconnecting or disarming attempts to clear only XP flags set by the link.
- In flight, FF separation, sustained unexpected loss of both running and combustion signals, or simulator fire intensity with matching indication can produce an XP fallback after at least 1.25 seconds. Only the observed effect is represented. Check both EICAS displays and FF **FAILED ONLY**. Hidden FF causes, exact timing and the aircraft's response to an XP flag remain unverified.
- Optional native timer exercise before arming. Both save a new, clean **CLCHECK** in FF Situations. Within five minutes the Captain chooses a side, event and minutes and clicks **Offer exercise with CAPT timers**. Review the event together. Each pilot has 90 seconds to click **Save new CLENGINE**. This uses all Captain timers with one selected delay. Verify both copies saved. Disconnect CrewLink, load **CLENGINE** in both FF aircraft together, then reconnect and enable live follow. Existing targets are never overwritten. Each FF instance evaluates its own timers. Retain the original situation and check local aircraft settings before loading.

## FF failures and switch feedback

**Tools → Shared controls** includes selector animation readback. Some bounded switches can follow one step at a time, with feedback required before another step. **Tools → Autopilot → Match targets / CAPT** sends differing, usable heading, altitude, speed and vertical speed targets. The monitor checks up to 33 X-Plane autopilot indications in addition to the FF window and lamp probes. The activity strip can show remote roll and pitch inputs independently of an FF yoke mesh. No hand or cursor is drawn.

For a coordinated offline exercise, open **Tools → FF situations → Scenarios**. Create the same condition and failure in both FF EFBs, save and choose **Compare saved files** on each computer. The comparison covers saved scenario collections and cannot identify the selected event. Verify it verbally. The Captain can give a five-second cue. Each pilot must press **ACTIVATE** in FF. The two FF systems evaluate their own triggers. Spontaneous internal failures are not automatically replicated.

After the exercise compare EICAS and **FAILED ONLY**. Each pilot may save a fresh FF situation named **CLCHECK** and click **Compare CLCHECK** within five minutes. Reserve this name for the test. It compares the recorded failure states by a normalized label fingerprint with duplicate slots preserved and displays differences for 90 seconds. CrewLink never loads, edits or transfers the full snapshot.

**Tools → FF situations → Random timers** is an experimental, parked offline exercise. Both pilots save a fresh failure-free CLCHECK. Within five minutes the Captain clicks **Send CLCHECK timers**. The FO has 90 seconds to click **Create local CLTIMERS copy**. Only this explicit local action creates a sibling FF situation from the FO's own files with the Captain's saved countdown values. Existing saves are preserved. Disconnect before loading situations. If both are available in FF, load CLCHECK on the Captain side and CLTIMERS on the FO side together, check aircraft state and pair again. Save fresh test slots simultaneously and repeat the send with **Check saved times** on the FO side to count differences within five seconds. Simulator recognition and countdown persistence are unverified. This cannot trigger arbitrary spontaneous FF failures in flight.

**Tools → Breakers** compares up to 122 physical positions. Optional pull following requires both pilots to opt in while parked with parking brakes set and xPilot offline. It can disable equipment. Only new single pulls are eligible, one per second. The Captain initiates by default after enabling pulls. For FO input both pilots must also enable **Also follow FO pulls on CAPT**. The receiving pilot checks the reason and confirms any supported reset locally. There is no automatic reset or retry. A runtime command or writable state candidate still needs live verification. Never assume that the associated FF system failed simply because a breaker moved.

**Tools → X-Plane** distinguishes ground signals, FF fault lights and common XP failures. **XP failures** and **GPU + chocks** are separate opt-ins, initially off. Enable only while both aircraft are parked and xPilot is offline. New Captain-side XP failures can affect flight. The plugin attempts to restore only failures it introduced, on disarm or disconnect. Ground commands are parked-only. The FF central CDU checks the selected label on recognized service pages. Check the actual equipment on both aircraft.

## XP12 ground operations

Start parked with both parking brakes set and xPilot offline. On **Tools → Ground ops**, compare both columns before enabling an option. Each seat runs its own FF model and scenery. The switches are off by default.

- **Jetways** uses [openSAM](https://github.com/hotbso/openSAM#readme) on both XP12 installations. Use the stand guidance with beacon on during arrival, stop on STOP and set the brake. **Find DGS here** requests local guidance only. For docking shut down engines, switch the beacon off, move stairs away and enable **Link openSAM jetways** on both ends. The Captain selects Dock when both show Ready. Alternatively, both enable **Auto dock once**. After two seconds of stable readiness, the Captain side requests docking once. The FO follows the actual transition. Check doors and both bridges. Undock and verify clearance before pushback.
- **Pushback** uses [BetterPushback's shared cockpit interface](https://github.com/skiselkov/BetterPushbackC/blob/master/src/xplane.c#L111-L142). Use the same version, matching standard tug configs and compatible scenery. Close doors, clear services, chocks, GPU and jetways. Leave FF's tug off. The Captain must have control. Both enable **Link BetterPushback** and wait for FO Ready. Only the Captain plans and starts. The FO uses BP follower mode. Check attachment and release on each side. On link loss check both simulators and let BP return to idle before reconnecting or unloading plugins. Unknown tugs and missing interfaces prevent linked tug starts.
- **Animation** compares native readings. **FO visuals** follows up to 31 writable service animations, including stairs and loaders. It does not deliver fuel, connect equipment or change FF service progress. **Systems** compares additional overhead and damage indications. Both seats can enable **Guarded inputs** to try 13 cover and switch pairs. Confirm both covers open before changing a protected switch. Disable the linked tug before testing.
- **Pushback → XP door changes / CAPT to FO** follows new single changes on compatible XP12 door switches after both pilots opt in. Stop, shut down, keep N1 below 5% and clear the tug and moving bridges. The FO checks the local XP switch and the actual FF door separately. There is no initial replay or retry.
- **Gauges** compares up to 96 XP readings at 5 Hz. A deviation beyond tolerance for two seconds highlights a row. Click the difference count to find it. No gauge values are written.
- **EFB** enables navigation keys on both sides by mutual agreement. Match pages before enabling the additional **Line keys, ENT, XFR and power** option at both seats. This expires after 60 seconds on each side. Do not use it on account pages. The 16 navigation and 42 action keys are candidates. The native key option is independent of the experimental local browser feature.
- **EFB → Share CAPT instrument links** lets the Captain share FF's starting port. Choose **All devices**, copy a link and paste it into a browser to access the Captain's own EFB, CDU or display via the native FF service. The FO aircraft still runs separately. Use a trusted LAN or encrypted VPN. FF uses HTTP outside CrewLink encryption. Keep the ports private and close the browser when done. Turning sharing off cannot invalidate previously copied links or terminate the FF service.
- Shared situations can carry 25 idle service flags and EFB power and brightness. Actual servicing stays local. The receiving pilot can explicitly confirm a matching breaker reset after a previously followed pull. Verify both systems before and after the reset.

## FF navigation check

Pairing compares the FF AIRAC, revision and both installed database files, or the packaged fallback. It also checks X-Plane AIRAC and, on the same XP major version, core file and CIFP procedure fingerprints. A failed read or mismatch blocks FF pairing before control sharing. Each pilot must install updates independently. Quit the sim before updating and pair again after restarting. Files stay local.

**Tools → Flight plan** shows FF and XP cycles separately. Identical peers can still have different FF and XP cycles on each machine. In XP12 an exported .fms must match both cycles. Native FF REQUEST uses the aircraft's own service. Cross-check CDU IDENT, active data and legs manually. A disk snapshot cannot verify an in-memory selection, later changes, custom scenery or user overrides.

## Native SimBrief REQUEST and LOAD

Generate an OFP with Detailed Navlog. On each aircraft retrieve the same OFP through FF EFB Navigraph Services. Check ACARS status in MFD → COMM → MANAGER → ACARS on page 2. Select the same CDU and the same inactive RTE page on each side. One pilot presses REQUEST. Wait for LOAD on both units before one pilot selects it. Cross-check the route and procedures before manually activating and executing. This path uses FF’s own datalink. No local file export is required.

CrewLink can recognize REQUEST and LOAD on supported 14-line RTE screens. A detected prompt mismatch, different route number or active route blocks that remote key. No delayed key is queued. Check both displays and complete any pending prompt locally. When neither display exposes recognizable prompts, the ordinary CDU key path remains, so visual confirmation matters. The plugin cannot verify EFB OFP equality or force an ACARS response. See the supplied FF manual under FMC DATALINK.

## Share an exported SimBrief route via CO ROUTE

1. Export the SimBrief X-Plane 11/12 `.fms` plan to the Captain's `Output/FMS plans` directory. Choose **Tools → Flight plan → Preview latest .fms**. Check endpoints, AIRAC and point count. This selects the newest eligible file by modification time regardless of exporter.
2. The Captain chooses **Share previewed route**. The FO opens **Tools → Flight plan**, verifies the endpoints and chooses **Save shared route**. Check the ten-character **CO ROUTE** name displayed on both sides. The plugin saves a normalized CL file using an exclusive new-file operation. It never overwrites a different file or accepts a filename over the network.
3. On the FF CDU RTE page, enter the shared name in CO ROUTE without the extension. Have one person type first to avoid duplicate keys. Check both routes independently before activation. The acknowledgement only confirms matching files. The plugin does not press EXEC.

The parser accepts airport-to-airport [X-Plane 1100 FMS routes](https://developer.x-plane.com/article/flightplan-files-v11-fms-file-format/) up to 96 KiB and 800 points. For native OFP, performance and winds use FF's EFB SimBrief and FMC datalink workflow on each aircraft. Use Detailed Navlog for route uplink. The plugin does not sign in, fetch online plans, share account credentials or replace the actual aircraft load with planned weights.

## FF weight and balance

The Captain owns the load sheet even while the FO flies. Use **Tools → Weight & fuel** to see both seats in kilograms. With both aircraft parked, stopped and braked, supported payload stations or aggregate payload and zero-fuel CG, plus tank fuel weights, flow from Captain to FO. Gross weight and empty mass are checked. Zero-fuel weight is computed from gross and fuel. The plugin never writes the aircraft definition, maximums or empty mass. Verify the load in FF itself. Passenger lists and ground animations stay local.

In flight, payload and CG writes stop. When both aircraft are airborne with matching payload and CG, only small fuel drift corrections are allowed, up to 20 kg per tank and 30 kg total difference. Both seats must have matching capacity layouts. A tug in operation holds loading. Payload distribution is read back before correcting residual ZFW CG. %MAC is monitored only. Two failed readbacks suspend loading until the failed field matches, the captain changes its target materially while parked or the pilots re-pair. A disconnect leaves applied changes in place.

## Different regions and VPN

Select a private IPv4 reachable by the other pilot, for example a mesh VPN address in 100.64.0.0/10. TCP 49777 must be reachable from the FO to that selected host address. If necessary allow this port only from that peer on the private interface. Keep the public internet port closed. An ordinary commercial exit VPN may not provide peer connectivity. No route, firewall or VPN settings are changed by the plugin.

On a Mac with the optional [userspace profile](docs/build.md#macos-userspace-tailscale), select **Plugins → CrewLink 777 → Host via Tailscale**. The local service receives client connections on behalf of its Tailscale address and forwards them to CrewLink on loopback. The Mac FO automatically uses the existing local SOCKS5 listener for Tailscale invites. Native Windows and ordinary LAN connections use their original path. A shared device can expose services beyond this plugin. Restrict access to the intended pilot and TCP 49777 before [sharing](https://tailscale.com/docs/features/sharing). You do not need exit-node access. Only the CrewLink connection uses this adapter. The native FF browser service has separate connectivity and permissions.

One-time invitations contain a 128-bit random secret. Pairing uses fresh challenges and HMAC-SHA256 proofs. Directional Monocypher XChaCha20-Poly1305 streams protect session records. Send invitations over a private authenticated channel and replace clipboard contents after use. Anyone with an invitation may impersonate a peer or read a captured session. There is no forward secrecy or independent security audit. Use a trusted encrypted tunnel for remote sessions. No central relay, account password, FF key or VATSIM credential is needed by CrewLink.

## Privacy

The plugin exchanges simulation, control, radio role and PTT data directly with the paired peer. **Back to cockpit** hides the panel and leaves sharing active. This includes available ground and breaker indications, XP door switches, guard positions and XP readings. The optional browser links use the paired private IP. The plugin does not open a browser or a web server. Explicit FF checks send a scenario digest or a normalized list fingerprint with saved failure state bytes. **Send CLCHECK timers** shares countdowns. An engine exercise offer includes the selected event, delay and all Captain countdowns. Each pilot decides whether to save **CLENGINE** locally. The separate **Shared state** feature sends selected native archives after FO consent. They may include route, flight ID, position and other saved data. The systems group also sends selected system values, failure codes and timers. The new CLCREW copy contains local data as well. Keep that directory private. Full situation folders and local paths stay on each computer. It sends CDU keypresses including letters and numbers. Keep private information off shared controls. Only a deliberate route share sends a validated .fms plan. There is no developer analytics or microphone capture in this build. Disconnect clears recent crew activity. Manual reports remain in local Log.txt. Invites can remain in clipboard history. Other online services have independent privacy rules.

## VATSIM via xPilot

After validating the exact configuration offline, the Captain connects as the visible pilot, e.g. **CPA777**. The FO uses their own account, checks **Observer** in xPilot and appends one letter, e.g. **CPA777A**. Keep these connection roles when changing the pilot flying. CrewLink reads xPilot login status and callsign when available. It sends the role and withholds the callsign by default. For automatic suffix checks both pilots can select **Tools → VATSIM → Share xPilot callsign**. The choice resets on disconnect. Sharing stops if the FO is detected as a visible pilot. It cannot disconnect either user from VATSIM. Verify xPilot directly. Audio routing, TX/RX, IDENT and transponder mode remain local. Only the transponder code is shared. The visible pilot handles the flight plan.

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
