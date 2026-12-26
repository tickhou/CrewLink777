# Verification • 0.1.0-alpha.1

This is an offline test build. Passing transport and mock tests does not establish actual aircraft compatibility or flight stability.

| Check | Result |
| --- | --- |
| Apple clang universal Mach-O, arm64 and x86_64 | Built, ad-hoc signature verified |
| Windows x64 PE plugin | Cross-built with Zig, XPLM imports and five exported entry points inspected |
| Native macOS session tests | Passed with AddressSanitizer and UndefinedBehaviorSanitizer |
| Windows session tests | Passed via Wine on the same Mac |
| Model checks | 144 assertions including malformed and truncated packets, motion bounds, version and variant gates, pilot roles and private IP ranges |
| Loopback | 10,000 simulated ticks per platform after initial sync without spurious repeated writes in the fixture |
| Control tests | Wrong code, mismatch before writes, concurrent edits, pilot handoff, immediate cancellation, held events, pause, duplicate visible FO guard, timeout |
| macOS ↔ Windows executable under Wine | Both host directions passed on one computer |
| Delay proxy | Native processes exchanged inputs through a local TCP relay with synthetic 65–125 ms delay each way |
| PTT | Simulated FO grant, ordinary busy response, Captain preemption after FO acknowledgement, re-key requirement, tie, 45-second guard and release on timeout |
| Mock XPLM | Plugin startup, seat fields, tabs, command suppression, motion writes, xPilot status, unloading while holding a key and callback cleanup passed |
| Two real FF aircraft, XP11 and XP12 flight behavior | Pending |
| Physical Windows PC, remote VPN, real VATSIM connection | Pending |

The timing test advances a synthetic clock. It is not a continuous multi-hour flight. The relay delays a reliable TCP stream. It is not an internet packet-loss test. The plugin test uses fake datarefs and command providers. It cannot establish how the current FF build treats each write.

## Two-computer acceptance checklist

Keep both xPilot clients disconnected until the offline checks are successful.

1. **Install** on two computers. Verify the plugin is listed and loads without errors on the Mac and the Windows machine. Note XP version, FF build, aircraft, hardware and OS. Start with matching XP12 versions.
2. **Park** cold and dark at the same stand. Confirm the right pilot's seat view, correct network interface, normal simulation speed, matching configuration and no third-party flight model overrides. First intentionally enter an incorrect pairing code. Confirm that no aircraft moves. Pair with the new code.
3. **Compare** COM1/2 active and standby, normal squawk, gear, parking brake, flaps, spoilers and lights. Make one change at a time, then alternate seats. Check actual positions on both copies and any readback warnings. Return to safe parked settings.
4. **Check FF inputs** with electrical power. Press one CDU key on each side and compare scratchpads. Test MCP heading and altitude single steps in both directions. Compare the hardware binding, panel and 3D mouse routes separately. A feed entry alone does not prove FF accepted the command.
5. **Transfer** while stationary. Bind both ordinary PTTs and the Captain's separate priority and takeover keys. With both xPilot clients offline confirm DRY mode. Hold FO PTT and try normal Captain PTT, then priority. Ensure the FO releases before the Captain starts and does not resume automatically. Verify an independent takeover does not start a transmission. Verify request, grant, acknowledgement, return, immediate cancellation and Captain takeover. Test a disconnect while holding a harmless button. Ensure each pilot can regain full independent control without a reload. Re-pair after stopping.
6. **Fly offline** with matching scenery, weather, start state, weight and FMC. Test taxi, autopilot, hand flight, approach and landing. Compare actual position, roll, pitch, engine state and flight modes after each phase. Stop at any disagreement. Repeat with each pilot flying, each airframe, and B772 on XP11 before trying mixed simulator versions.
7. **Repeat across regions** with an encrypted private route. Record observed frame rate, RTT, variation, motion lag, dropped sessions and visible desynchronization. Do the disconnect test parked. Do not deliberately degrade a public network or an online flight.
8. **Verify xPilot** independently before any online use. The Captain is the visible pilot. The FO connects in shared cockpit Observer mode with a suffixed callsign. Each pilot must use their own account. Check both clients directly and coordinate a single person for ATC. Verify no duplicate target. If roles or motion diverge, disconnect from VATSIM first.

When reporting a problem, share the minimum reproduction steps. Remove activation information, pairing codes, network addresses and personal paths from evidence.
