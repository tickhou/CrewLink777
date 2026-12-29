# Contributing to CrewLink 777

A useful first contribution is a [parked two-seat test](docs/ground-test.md). Keep pilots offline, report failures as well as passes and separate the browser station from the two-simulator plugin. Use the [ground test form](https://github.com/tickhou/CrewLink777/issues/new?template=ground-test.yml). English and Chinese reports are welcome.

## Reporting a problem

Use the [bug form](https://github.com/tickhou/CrewLink777/issues/new?template=bug.yml) with exact versions, numbered steps and the first point at which the two seats disagree. Describe whether both pilots recovered local control. If you suspect a privacy or security problem, use [private reporting](https://github.com/tickhou/CrewLink777/security/advisories/new). Keep sensitive material out of public issues. Do not send an aircraft, unedited logs, an invite or account details.

## Trace a handoff without opening X-Plane

A captain can accept a request before the 12-second deadline. What should happen at exactly 12 seconds? Predict the result, then compile the small [deadline test](https://github.com/tickhou/CrewLink777/blob/main/tests/handoff_deadline_test.cpp) on a Mac with Apple command line tools.

```sh
mkdir -p .build
clang++ -std=c++17 -Wall -Wextra tests/handoff_deadline_test.cpp -o .build/handoff
.build/handoff
```

Compare the three timestamps with `Authority::request` and `Authority::transfer` in [model.hpp](https://github.com/tickhou/CrewLink777/blob/main/src/model.hpp). Check which seat has control after an expired request and why an old approval cannot be reused. This checks the decision in memory. Network timing and simulator response need separate tests.

[Offline checks](https://github.com/tickhou/CrewLink777/actions/workflows/offline.yml) run on a GitHub-hosted Apple Silicon Mac for code changes on main and pull requests. Documentation-only changes skip the workflow. Maintainers can also start it manually. The workflow uses simulated inputs and temporary installation folders. It never starts X-Plane.

## Working on code

1. Start from main. Keep one behavioral change per pull request and add a regression test. For airplane profiles, document the aircraft and simulator versions, observed command names and behavior without uploading vendor content.
2. On macOS with Apple command line tools, Node and Python 3, run the following from the repository root. You do not need the X-Plane SDK for this subset.

```sh
tools/test.sh
python3 tests/delayed_link.py --matrix
node tests/fo_address_test.js
python3 tests/fo_address_mac_test.py
python3 tools/fo-station.py --package
```

3. For a new aircraft mapping, also run the SDK fixture in [build instructions](docs/build.md). Explain which checks used synthetic data and which used two separate, running simulators. Report untested platforms.
4. Keep vendor files, generated packages, SDK files, personal paths and logs outside Git. Preserve third-party notices. Review [privacy](docs/privacy.md) before attaching any evidence.

For maintainers, first reproduce the smallest failing step. Prioritize loss of local control or an unexpected write. Link the report, fix and regression test, then record the first build containing the fix. Ask for a retest on the affected setup before marking aircraft behavior as verified.
