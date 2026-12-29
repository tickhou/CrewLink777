# Release notes

## 0.17.0-alpha.1

Experimental X-Plane ground-test build for macOS Universal and Windows x64. Both seats should use this build, protocol 16. The optional browser FO station has a separate version, v1.1-alpha.2.

- XP12's default Cirrus SR22 and Van's RV-10 have dedicated profiles for selected controls. Each checks the installed aircraft and matching peer data. The RV-10 omits an MFD action absent from its stock cockpit.
- Added a [two-seat ground check](https://github.com/tickhou/CrewLink777/blob/v0.17.0-alpha.1/docs/ground-test.md), a [local Chinese test card](https://github.com/tickhou/CrewLink777/blob/v0.17.0-alpha.1/docs/ground-test.html) and issue forms for problems and test results.
- Native Mac and Windows-under-Wine checks cover the additional profiles. The browser tests exercise simulated instrument views. See [the test record](https://github.com/tickhou/CrewLink777/blob/v0.17.0-alpha.1/docs/verification.md) for limitations.

## Files

| Download | Use |
| --- | --- |
| [macOS Universal](https://github.com/tickhou/CrewLink777/releases/download/v0.17.0-alpha.1/CrewLink777-v0.17.0-alpha.1-macOS-Universal.zip) | Intel and Apple Silicon, ad-hoc signed, not notarized |
| [Windows x64](https://github.com/tickhou/CrewLink777/releases/download/v0.17.0-alpha.1/CrewLink777-v0.17.0-alpha.1-Windows-x64.zip) | Includes START-HERE.html |
| [Both operating systems](https://github.com/tickhou/CrewLink777/releases/download/v0.17.0-alpha.1/CrewLink777-v0.17.0-alpha.1.zip) | One plugin folder for both computers |
| [FO station](https://github.com/tickhou/CrewLink777/releases/download/v0.17.0-alpha.1/CrewLink777-FO-v1.1-alpha.2.zip) | One FF aircraft and a remote browser, no handoff |
| [40-second silent preview](https://github.com/tickhou/CrewLink777/releases/download/v0.17.0-alpha.1/CrewLink777-v0.17.0-alpha.1-demo.mp4) | Simulated data, no live flight |

**Before use** — Back up your existing plugin outside the plugins directory. Unzip the matching plugin package and copy the CrewLink777 folder to Resources/plugins. Keep both simulators parked and xPilot offline. Real two-computer operation and network flying remain unverified.

This is an independent community project. It does not include X-Plane or commercial aircraft files.
