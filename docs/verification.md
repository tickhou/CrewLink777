# Verification • 0.6.0-alpha.1

This is an offline test build. Passing transport and mock tests does not establish actual aircraft compatibility or flight stability.

| Check | Result |
| --- | --- |
| Apple clang universal Mach-O, arm64 and x86_64 | Built, ad-hoc signature verified |
| Windows x64 PE plugin | Cross-built with Zig, XPLM imports and five exported entry points inspected |
| Native macOS session tests | Passed with AddressSanitizer and UndefinedBehaviorSanitizer |
| Windows session tests | Passed via Wine on the same Mac |
| Model checks | 1,207 model checks per platform including malformed and truncated packets, motion bounds, version and variant gates, pilot roles and private IP ranges |
| Loopback | 10,000 simulated ticks per platform after initial sync without spurious repeated writes in the fixture |
| Longer native loopback | 108,000 active ticks representing 3,672 simulated seconds. 360 cycles of handoff, Captain takeover, priority PTT, radio tuning, button delivery and route digest checks. |
| Control tests | Wrong code, mismatch before writes, concurrent edits, pilot handoff, immediate cancellation, held events, pause, duplicate visible FO guard, timeout |
| macOS ↔ Windows executable under Wine | Both host directions passed on one computer |
| Delay proxy | Native processes exchanged inputs through a local TCP relay with synthetic 65–125 ms delay each way |
| PTT | Simulated FO grant, ordinary busy response, Captain preemption after FO acknowledgement, re-key requirement, tie, 45-second guard and release on timeout |
| Mock XPLM | Plugin startup, seat fields, tabs, command suppression, motion writes, xPilot status, unloading while holding a key and callback cleanup passed |
| Two simulated 3D cockpits | Paired two independent fake registries through local TCP. FO mouse inputs drove MCP altitude, LNAV, EFIS weather, MFD flight controls, right CDU LEGS and beacon. Tested yoke handoff and priority takeover. |
| Load and CG | The twin test independently recomputed 240,000 kg on both sides from 150,000 kg empty, 30,000 kg payload and 60,000 kg fuel. Verified station redistribution, fuel limits, unavailable writes, persistent rejection, airborne load lock and small fuel drift. |
| MCP | Five selector cases including 359° crossing, IAS and Mach. Continuous input, stale and failed feedback, lamp and mode disagreement tested. |
| Pairing and record integrity | Invalid invitations, wrong code, reordered records, duplicate records, different direction, modified bytes, oversize, rate limits, malformed flags and truncated state checked offline. No independent audit. |
| Native FF datalink controls | Mock 14-line CDU screens accepted matching REQUEST and LOAD and skipped mismatched prompts, different RTE slots and an active route. Live ACARS and actual FF screen encoding pending. |
| SimBrief export | Two local 1100 files with 21 and 43 points passed read-only parsing. Synthetic multi-record routes tested both host directions, explicit save, identical file reuse, conflicting file refusal, bounds, endpoint and coordinate checks. Real CDU company-route loading is pending. |
| Emergency disconnect | Disconnect during simulated xPilot TX released the command and callbacks. Aircraft unload tested separately. |
| FF expanded selector and button tests | 71 selector groups and 195 possible detent targets. Missing and duplicate commands, negative positions, preferred fallbacks, feedback timing and one-press behavior checked. Native MCP numeric fallback and visible LEGS fix mismatch tests passed. |
| Extra aircraft | 11 simulated XP/profile combinations through two mock registries and TCP. Command callbacks, single-engine throttle, indexed mixture, flap state, yoke authority and no FF-only writes checked. |
| Aircraft identification | Read-only local scan recognized 9 XP12 and 6 XP11 definitions across Laminar and ToLiss variants. AI, seaplane, 737 mod and wrong simulator variants excluded. Matching counts with shuffled command IDs rejected before writes. |
| Callsign and logs | Hidden by default, explicit one-sided opt-in and hiding again checked. Local interface report fixture excludes the sample callsign and aircraft path. |
| FF native snapshots | Parsed 1,225 state records from an actual local XP12 777-300ER save and 1,217 from an XP11 777-200ER save. The comparison packets round-tripped in memory. |
| FF timer training | Read-only in-memory round trips on 1,225 XP12 B77W and 1,217 XP11 B772 timers, including matching subsystem references in three additional INIs for each aircraft. A synthetic 1,225-item transfer, copy, post-load comparison algorithm and overwrite refusal were tested on macOS and Windows under Wine. Actual FF reload and activation are pending. |
| Auto align | Twin mock adapters corrected a stable altitude difference after bilateral consent, skipped one-sided consent and mode disagreement. Unit, latch and range checks passed. The procedure does not inject hidden FF autopilot states. |
| Panel | Tested drag, re-center, minimize, restore, click regions, sidebar, mode pagination, keyboard focus and training tabs with fake XPLM. Offline rendering used the Mac atlas. A separate raster test checked 376 non-space glyphs across four styles on Mac and Windows under Wine. Live graphics driver behavior is pending. |
| FF scenario coordination | Two mock seats compared identical and different scenario digests, the five-second cue and matching and different failure states. Synthetic blank files, CRCRLF, stale records and duplicate flags covered. Native EFB activation and trigger timing are unverified. |
| FF switches | Mock B77W XP12 and B772 XP11/12 pairs each exercised mouse-to-detent movement, reversal, nonresponse, one-way observation and blocked CDU3 service key mismatches. |
| FF breakers | 122 possible positions. Mock directional command, delayed position feedback, read-only and unresponsive handles, opt-in and no automatic reset tested. Actual actuator availability unknown. |
| XP training | Simulated two simultaneous failures, timed Captain fault, pre-existing FO events, pause, disconnect cleanup, GPU, chocks, parked interlock and xPilot shutdown tested. |
| macOS compatibility check | All 53 XPLM imports present on local XP11 and XP12 Intel frameworks and XP12 Apple Silicon framework. |
| Two real FF aircraft, XP11 and XP12 flight behavior | Pending |
| Physical Windows PC, remote VPN, real VATSIM connection | Pending |

The static FF profile has 168 value candidates and 549 command candidates, including two separate native reverse-idle holds. Of 522 distinct FF cockpit names compared to local aircraft animation references in builds 020607 and 020613, 521 matched XP12 and 520 matched XP11. XP11 lacked the camera-light reference. The right CDU D key retains command discovery without relying on an animation. This inventory does not count successful FF writes. The XP11 installation lacks three preferred simulator paths. Flaps have a legacy fallback. FO map mode and range may require the FF selectors. Match FF builds before pairing.

The selected local FF installations have different builds, so these two installations cannot pair as they stand.

The timing test advances a synthetic clock. It is not a continuous multi-hour flight. The relay delays a reliable TCP stream. It is not an internet packet-loss test. The plugin test uses fake datarefs and command providers. It cannot establish how the current FF build treats each write.

## Two-computer acceptance checklist

Keep both xPilot clients disconnected until the offline checks are successful.

1. **Install** on two computers. Verify the plugin is listed and loads without errors on the Mac and the Windows machine. Note XP version, FF build, aircraft, hardware and OS. Start with matching XP12 versions.
2. **Park** cold and dark at the same stand. Confirm the right pilot's seat view, correct network interface, normal simulation speed, matching configuration and no third-party flight model overrides. First intentionally enter an incorrect pairing code. Confirm that no aircraft moves. Pair with the new code.
3. **Compare** both load sheets through **Compare weight and fuel**. Try a small change from the Captain while braked and confirm left, center and right tanks, gross, zero fuel, payload and CG on both sides, including FF indications. Check a second time after 30 seconds for an FF overwrite. Confirm both aircraft stop copying payload when moving. Compare COM1/2 active and standby, normal squawk, gear, parking brake, flaps, spoilers and lights. Make one change at a time, then alternate seats. Check actual positions on both copies and any readback warnings. Return to safe parked settings.
4. **Check FF inputs** with electrical power. Press one CDU key on each side and compare scratchpads. On a separate run fetch the same SimBrief briefing on both EFBs. Confirm ACARS service, inactive RTE, both REQUEST and LOAD prompts, and matching loaded legs. Test different response timing while parked. Export a sample SimBrief .fms, preview it, share and accept. Verify the generated CO ROUTE in both FMC units and compare the loaded legs before activation. Test MCP heading and altitude single steps in both directions. Test continuous rotation, IAS/Mach, vertical speed, FMA and mode lamps. After granting the FO control, move pitch and roll slowly through neutral. Observe both visible 3D yokes, then reclaim the controls and confirm the FO stick no longer moves the Captain’s yoke. Compare the hardware binding, panel and 3D mouse routes separately. A feed entry alone does not prove FF accepted the command.
5. **Transfer** while stationary. Bind both ordinary PTTs and the Captain's separate priority and takeover keys. With both xPilot clients offline confirm DRY mode. Hold FO PTT and try normal Captain PTT, then priority. Ensure the FO releases before the Captain starts and does not resume automatically. Verify an independent takeover does not start a transmission. Verify request, grant, acknowledgement, return, immediate cancellation and Captain takeover. Test a disconnect while holding a harmless button. Ensure each pilot can regain full independent control without a reload. Re-pair after stopping.
6. **Fly offline** with matching scenery, weather, start state, weight and FMC. Test taxi, autopilot, hand flight, approach and landing. Compare actual position, roll, pitch, engine state and flight modes after each phase. Stop at any disagreement. Repeat with each pilot flying, each airframe, and B772 on XP11 before trying mixed simulator versions.
7. **Repeat across regions** with an encrypted private route. Record observed frame rate, RTT, variation, motion lag, dropped sessions and visible desynchronization. Do the disconnect test parked. Do not deliberately degrade a public network or an online flight.
8. **Verify xPilot** independently before any online use. The Captain is the visible pilot. The FO connects in shared cockpit Observer mode with a suffixed callsign. Each pilot must use their own account. Check both clients directly and coordinate a single person for ATC. Verify no duplicate target. If roles or motion diverge, disconnect from VATSIM first.

## FF native failure acceptance

1. Keep generic XP training disabled and xPilot offline. Save identical FF scenarios on the EFBs. Compare the files and verbally check the selected event, trigger, component and side. Repeat with a deliberately different definition.
2. Confirm the cue appears on both screens. Press ACTIVATE separately. Compare EICAS, FAILED ONLY and actual equipment when each passes the trigger. Save new CLCHECK snapshots, compare and restore each aircraft manually.
3. Check available breaker positions before enabling pulls. On two parked offline simulators, test one nonessential supported breaker, compare its position and equipment, and reset it manually on each side.
4. Test generic XP failures separately and check for lingering changes after disconnect.

When reporting a problem, share the minimum reproduction steps. Remove activation information, pairing codes, network addresses and personal paths from evidence.
