# A first ground test with two pilots

**CrewLink 777 · 0.17.0-alpha.1 · protocol 16**

Use the plugin on both computers. A browser station alone cannot complete a control handoff. [中文交互记录卡](ground-test.html) works locally after download.

1. **Prepare.** Use two licensed simulators on a trusted private network. Turn off xPilot. Select the same aircraft build, nav data and stand. A stock XP12 C172 works as a separate test case if you do not both have the same FF 777. Apply parking brakes. Keep engines off, electrical power on, the sim unpaused and speed at 1×. Agree on who will disconnect if anything moves unexpectedly.
2. **Connect.** In **Plugins → CrewLink 777**, the captain chooses **Host & copy invite** on a reachable private address. Send it privately. The FO selects **Join from clipboard** within five minutes. Clear both clipboards and check both seats show the same pilot flying.
3. **Check a switch.** The FO changes one light. The captain reads the physical switch position in the simulated cockpit and restores it. Repeat the check in the opposite direction. If testing FF, also try **LEGS** on the right CDU and check both right screens. Leave EXEC alone.
4. **Transfer.** Match your hardware positions and confirm verbally. The FO chooses **Request, give or return control** and the captain uses the same command before the 12-second window closes. If the request expires, make a fresh one. Confirm the pilot flying on both screens. With the aircraft parked, the FO makes a small roll input and centers it. Check direction, delay and return on both yokes.
5. **Recover.** The captain selects **Captain take control**. Confirm ownership on both screens. Repeat the small FO roll input and check that it no longer moves the captain’s yoke. Disconnect immediately if the seats disagree.
6. **Disconnect.** Confirm each seat has local input. Reconnect once with a fresh invite and repeat the switch check. Leave both simulators offline.

## Record the result

Open the [two-seat ground test form](https://github.com/tickhou/CrewLink777/issues/new?template=ground-test.yml). A failure or a blocked step is useful. Please record only what you observed. Leave untried items as “untested”.

| Check | Captain saw | FO saw | Pass / fail / blocked / untested |
| --- | --- | --- | --- |
| Pairing | | | |
| Switch both ways | | | |
| Handoff | | | |
| FO input | | | |
| Captain recovery | | | |
| Disconnect and reconnect | | | |

Include OS, XP, plugin, aircraft build and LAN or VPN for each seat. Never post IPs, invitations, account names, keys, aircraft files, private flight data or raw logs. Stop after the first unexpected input. See [privacy](privacy.md) before sharing a redacted excerpt.

## Browser station only

Run the [FO station](fo-station.md) with one powered FF aircraft. Open the right CDU, leave input locked and switch layouts. Check the page stays visible. With the captain's agreement, allow one input and try LEGS. Report any reload or unwanted repeat using the [bug form](https://github.com/tickhou/CrewLink777/issues/new?template=bug.yml) and select **Browser FO station**. Only the captain has flight controls in this setup.
