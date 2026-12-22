# Independent Audit Task: BLE Connection Stability

## Objective
Determine which code paths and protocol states could explain (1) an established desktop BLE session disconnecting after an interval and (2) another host being unable to connect after a prior host disconnects, sometimes with a PIN/key error. Do not assume the whitelist change is the cause.

## Required analysis
1. Trace the complete NimBLE disconnect callback, event queue, polling/cleanup, and advertising restart path. Identify all local disconnect calls and their conditions. Determine which reason codes are retained or lost.
2. Trace connection acceptance, identity/authentication callbacks, peer and OTA addresses, bond lookup, pairing mode, and application-level rejection. Explain the relationship between NimBLE security/bonding and connection filtering.
3. Trace HID report subscriptions and custom service CCCD subscriptions separately. Identify exactly which events alter selected-host state, pairing mode, channel address, or bond metadata.
4. Trace advertising start/stop, address type, scan response, connection-filter configuration, retry logic, and possible races during disconnect/reconnect.
5. Verify the complete Run 4 vs Run 5 semantic diff. Explain which failures the filter change can plausibly affect and which remain unexplained.
6. Propose the smallest single-variable experiment that distinguishes peripheral-initiated disconnect, host-initiated disconnect, supervision timeout, security/bond rejection, and advertising recovery failure. Specify exact log fields and HCI/ETW capture points.

## Output
- Executive conclusion with confidence levels.
- State-machine walkthrough with exact function names and source line references.
- Run 4 / Run 5 semantic diff table.
- Hypothesis matrix: supporting evidence, contrary evidence, missing evidence, discriminating test.
- Prioritized single-variable experiment plan.
- Explicit unresolved questions and assumptions.

## Rules
Treat source code as evidence, reported behavior as observations, and explanations as hypotheses. Cite exact paths and real line numbers. Do not invent evidence. Do not conflate scan visibility, connection establishment, security completion, GATT discovery, and notification subscription. Do not recommend broad rewrites. Do not modify code or build firmware as part of this audit.
