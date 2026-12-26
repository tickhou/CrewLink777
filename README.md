# CrewLink 777

Two-seat shared cockpit for FlightFactor 777 v2. **0.1.0-alpha.1 • offline test build**. The two simulators share selected controls over a private IPv4 connection. Each pilot keeps an independent camera and local audio. There is no separate server application.

[繁體中文安裝與操作](docs/zh-Hant.md) · [Test plan and limits](docs/verification.md) · [Build instructions](docs/build.md)

No live two-simulator flight or VATSIM flight has been verified. Do the parked tests first and keep the first flights offline. Use appropriate individual licenses for both simulators and aircraft.

## Targets

| Airframe | X-Plane 11.50+ | X-Plane 12 |
| --- | --- | --- |
| FF 777-200ER / B772 | Experimental, requires an XP11-compatible FF aircraft | Targeted |
| FF 777-300ER / B77W | Blocked | Targeted |

The package contains a macOS 11+ universal bundle (Intel and Apple Silicon) and a Windows x64 plugin. Use an OS supported by the aircraft and simulator too. XP11 uses the Intel plugin slice on Mac. Both pilots must load the same ICAO and identical six-digit FF v2 build. XP11 ↔ XP12 on B772 is experimental. No support for FF v1, the 777F, unrelated 777 models or mixed airframes.

## Start a session

1. Quit X-Plane. Extract the release ZIP. Copy the **CrewLink777** folder to **Resources/plugins/** on each computer. The paths should end in `CrewLink777/mac_x64/CrewLink777.xpl` and `CrewLink777/win_x64/CrewLink777.xpl`. Remove the folder to uninstall. The Mac bundle is ad-hoc signed and has no notarization. Use a trusted local build if macOS blocks the download.
2. Join the same trusted LAN or private VPN. Load matching aircraft at the same stand, stationary with parking brakes set. Match fuel, payload, equipment, system state, navdata, weather and route. Wait for FF initialization. Pair offline at normal speed.
3. Open **Plugins → CrewLink 777 → Open crew panel**. Captain selects the local LAN or tunnel IPv4 in **Listen on** and clicks **Host a flight**. Share the address and one-time 16 digits privately.
4. FO selects **First Officer**, enters the Captain's IPv4 and digits, then clicks **Join flight**. Tab changes fields. Codes expire in five minutes. Generate a new code after a failed connection.
5. Use **Seat view** in the 3D cockpit to shift the eye point laterally. This leaves height and zoom alone. A camera plugin may supersede the view. **Hide panel** leaves a clickable activity strip. **Disconnect** ends sharing.
6. The Captain initially flies. The FO clicks **Request control**. After matching physical controls and verbally confirming, the Captain clicks **Give FO control** within 12 seconds. The FO can return control and the Captain can take it back. The flying seat supplies motion, throttle, trim, pedal brakes and yoke data. Each copy of FF still runs its own systems.

## What to expect

- The plugin queries the available commands and writable datarefs on both machines. Common controls include COM1/2 active and standby, squawk, gear, flap and spoiler handles, parking brake and selected overhead switches. Some FF versions may ignore simulator writes. Compare indications before flight.
- The MCP and CDU tabs trigger supported FF commands on both computers. The plugin also listens for matching hardware commands and selected 3D button animations. If a 3D click is missed, try the panel after checking the other seat. The activity feed shows received commands, control changes and remote dial indications. It does not stream the other pilot's screen, pointer, arms or voice.
- Independent FMC memories, imported routes, EFB tasks, fuel, failures, engine state, weather, exact autopilot internals, pushback and every mouse manipulator are outside the replication model. Input replication can diverge. Confirm critical selections separately. Stop the session if the aircraft disagree.
- The panel shows round-trip time including frame scheduling and a smoothed variation estimate. At roughly 350 ms of stale state or 650 ms of smoothed latency, motion following and new input sharing suspend. A timeout of 1.4 seconds, excessive backlog or a large position discrepancy ends the session. Both pilots must be ready to fly locally. Re-pair while parked. No persistent flight-model overrides are used.

## Different regions and VPN

Select a private IPv4 reachable by the other pilot, for example a mesh VPN address in 100.64.0.0/10. TCP 49777 must be reachable from the FO to that selected host address. If necessary allow this port only from that peer on the private interface. Keep the public internet port closed. An ordinary commercial exit VPN may not provide peer connectivity. No route, firewall or VPN settings are changed by the plugin.

Session messages use nonce-based pairing and HMAC-SHA256 authentication. Payloads including aircraft location and xPilot callsign are readable on the underlying network. Use an encrypted tunnel for remote sessions. No central relay, account password, FF key or VATSIM credential is needed by CrewLink.

## VATSIM via xPilot

After validating the exact configuration offline, the Captain connects as the visible pilot, e.g. **CPA777**. The FO uses their own account, checks **Observer** in xPilot and appends one letter, e.g. **CPA777A**. Keep these connection roles when changing the pilot flying. CrewLink reads xPilot login status and callsign when available. It warns about mismatches and ends sharing if the FO is detected as a visible pilot. It cannot disconnect either user from VATSIM. Verify xPilot directly. Audio routing, TX/RX, IDENT and transponder mode remain local. Only the transponder code is shared. The visible pilot handles the flight plan.

## Bind the crew controls

In X-Plane's joystick or keyboard settings, search **CrewLink 777**. Both pilots bind Radio PTT. The Captain also binds two different priority buttons.

| Command | Effect |
| --- | --- |
| `crewlink777/radio_ptt` | Hold to request the shared radio, release to stop. The FO waits for a grant. An occupied radio requires a fresh press. |
| `crewlink777/captain_priority_ptt` | Captain only. Hold to preempt an FO transmission. The Captain waits for the other plugin to acknowledge release. The FO must release and press again after an interruption. |
| `crewlink777/captain_takeover` | Captain only. Press once to reclaim flight control immediately without FO approval. Does not key the mic. |

The ordinary and priority keys coordinate one shared transmission at a time, even with two COM radios. This is a CrewLink convention. No claim of automatic priority logic on a real 777 is intended. Wait for the local PTT indication before speaking, especially over a VPN. A 45-second guard releases a stuck key. The plugin releases its own PTT on link loss, pause, pilot status change or shutdown.

With **both clients offline** the same keys show **DRY** for a silent practice drill. No xPilot command is sent in that mode. Online, CrewLink drives the local xPilot PTT command only while the local pilot holds a crew key. It never captures audio, changes microphone settings or transmits voice data between computers. The panel indicates the requested PTT state and simulator TX selector. Confirm actual transmission in xPilot.

A direct xPilot button, another client, hardware outside X-Plane or voice activation bypasses arbitration. Do not double-bind the same physical button. Retain a separate direct xPilot PTT for independent operation after a link failure. Priority cannot mute another computer's system mic or guarantee that a VATSIM voice server has stopped playback.

See [xPilot PTT](https://docs.xpilot-project.org/docs/xplane/ptt), [xPilot shared cockpit](https://docs.xpilot-project.org/docs/client/shared-cockpit), [voice](https://docs.xpilot-project.org/docs/client/communication) and [VATSIM Code of Conduct B11](https://vatsim.net/docs/policy/code-of-conduct/).

Independent simulator utility. No aircraft assets, account files or activation material are included. See the [FlightFactor license terms](https://forums.x-plane.org/announcement/24-flightfactor-terms-of-use-serial-numbers-please-read/) and [store account policy](https://store.x-plane.org/4-Piracy-Protection_df_15.html).
