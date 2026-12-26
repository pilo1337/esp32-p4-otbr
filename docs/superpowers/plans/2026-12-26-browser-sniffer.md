# Packet capture in the browser: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the Packet capture page shows 802.15.4 frames live, decoded and decrypted, with Wireshark's decoders loaded
from a CDN when the user asks for them.

**Architecture:**
- No firmware or API change. The page streams `/device/sniffer.pcap` itself and gives the bytes to Wiregasm, which runs
  in a worker inside a sealed frame.
- Pure decisions live in logic modules, the running state in `capture_session.ts` (module-level signals), and components
  only render and wire events, as on every other page.
- The Capture page becomes the third lazy chunk.

**Tech Stack:** Preact 11, `@preact/signals`, preact-iso, Vite 8, TypeScript (strict), Biome, Vitest with happy-dom,
Playwright. New **development** dependency: `@goodtools/wiregasm` 2.1.0. No new runtime dependency.

**Spec:** `docs/superpowers/specs/2026-12-25-browser-sniffer-design.md` (approved 2026-12-26, cited as "S" with its
section, e.g. S 6.6) and its sketches `2026-12-25-browser-sniffer-mockup.html` (cited as "sketch N"). Texts come from
the sketches unless S says otherwise.

**Styleguide:** `STYLEGUIDE.md`, section "Web UI (`p4/web/`)", and its Python rules for `tools/`. Tests mirror `src/`
and nest `describe(module) > describe(function) > describe(scenario) > it(effect)`: one `it` per effect of the skeletons
below. Task 1 and Task 4 change three lines of the styleguide, as S 9 says.

## Tried while planning

Throwaway checks of 2026-12-26, so the tasks can rely on them:

- **Wiregasm runs in Node** (ready in 1.3 s). So the real analyzer is tested in Vitest, not only in the browser.
- **The worker's code** can be one self-contained TypeScript function whose source text goes into the sealed frame. It
  survives the production build (private fields, async, spread).
- **Back can be held** with preact-iso by one extra history entry of the same address: Back then lands on the same page,
  and the router sees no change.
- **The search box** navigates by calling the router, not through a link, so a guard on link clicks alone misses it.
- A capture with a header and no frame opens and reports 0 frames.
- These filters are valid in Wiregasm 2.1.0: all of Task 3's table except the Zigbee field, which is
  `zbee_sec.encrypted_payload` (checked in desktop Wireshark only).

## Decisions I made that the spec leaves open

1. **Rows have a fixed height** (one line on a wide screen, two on a phone) and long texts end in "…". Sketch 5 wraps
   them, but drawing only the rows in view needs a fixed height. The whole text is in the frame's fields.
2. **The analyzer does one thing at a time.** Requests queue, and frames leave the window only between two requests, so
   a frame number is never read against the wrong window.
3. **The board has 10 s to start the capture**, then the page shows the usual "No answer" text.
4. **`state/leave.ts` in the entry chunk** is the one place that can hold a navigation. The search box asks it; the
   Capture page's guard sets it.
5. **Beacons come from the Zigbee sample** if the bench boards send none.

## Global Constraints

- **Branch:** `feat/laughing-raman-a287c4`. Nothing is pushed and no PR is opened without the user's word.
- **Firmware and API:** unchanged. The page uses `GET /device/sniffer.pcap`, `DELETE /device/sniffer`,
  `GET /node/dataset/active` (as text) and the board store's status.
- **CDN:** `https://cdn.jsdelivr.net/npm/@goodtools/wiregasm@2.1.0/dist/`, files `wiregasm.js`, `wiregasm.wasm.gz`,
  `wiregasm.data.gz`. SHA-256, base64:
    - js `I08aUoEqhHycjHCUg0RQpMBvGtSMe9jtrLlRgEBO9Ho=`
    - wasm.gz `dTZjxCpipZMjcxTNRSP9f1663fZP6WUDiamobmcMigE=`
    - data.gz `uB+lG5su3d7JuhwAYZ2Dpb2GozBILNuzUvzvaEFpOuM=`
- **Nothing is requested from the CDN** before "Load packet analyzer" is pressed. CDN requests carry no referrer and no
  credentials.
- **Limits:** window 20,000 frames kept, trimmed at 22,000, at most 50,000 while the analyzer is stopped; no data from
  the CDN for 15 s; analyzer silent for 30 s; opening at most once a second and at most a quarter of the time.
- **Size:** first screen at most 90 KB (`make web-size`); the limit is not raised. If the CSS does not fit, the chunk
  brings its styles in its script (S 6.5).
- **Secrets:** no key or traffic of a real network in the repository. Whole keys are never shown, logged or put into a
  URL.
- **Text from the analyzer** is rendered as text only.
- **Radio:** Thread test network on channel 26 only.
- **Boards:** only in Tasks 2 and 14, leased through `clerk`. No flashing in Task 2.
- **Checks after every task:** `make web-lint web-test`; from Task 1 on also `make web-build web-size`. Each prints no
  failure.
- **Commits:** one per task, conventional prefix (`feat(web):`, `test(web):`, `docs:`).

## Review Focus

Not exercised by the spec's own skeleton, most likely first. Each is pinned to the task named.

1. **A second capture after the first one:** numbers, window, selection and the "saved" mark start over, and no old
   frame shows up. (Task 8)
2. **A quiet channel:** no frame for minutes. The page says "No frames yet" and stays live; the filter box works.
   (Tasks 5 and 11)
3. **Frame text that looks like HTML** (an SRP host name such as `<img onerror=…>`) shows as those characters. (Task 11)
4. **The phone locks or the tab sleeps:** the connection breaks or timers stall. The page ends as "connection" and keeps
   its frames, or goes on with one opening, not a burst of missed ones. (Task 8)
5. **Stop is pressed and the board does not answer:** the page closes its own request, so the capture still ends, and it
   says what happened. (Task 8)

## Files

All under `p4/web/`, unless a path starts elsewhere.

| File | Responsibility | Task |
| --- | --- | --- |
| `src/pages/capture_chunk.ts` | The only entry of the Capture chunk | 1 |
| `../../tools/zigbee_capture.py`, `tests/captures/` | Test captures and how the Zigbee one is made | 2 |
| `src/lib/dataset.ts` | Splits a dataset into its fields; the network key of one | 3 |
| `src/pages/capture/keys.ts`, `filters.ts` | S 6.1 | 3 |
| `src/pages/capture/analyzer_types.ts` | The types page and analyzer share | 4 |
| `src/pages/capture/analyzer_files.ts` | S 6.1 | 4 |
| `src/pages/capture/analyzer_worker.ts`, `analyzer_client.ts` | S 6.1, 6.2 | 5 |
| `src/pages/capture/pcap.ts`, `capture_stream.ts`; `src/api/client.ts` | Whole frames out of a byte stream; the request | 6 |
| `src/pages/capture/frame_window.ts` | S 6.6 | 7 |
| `src/pages/capture/capture_session.ts` | S 6.1, 6.3 | 8 |
| `src/state/leave.ts`, `src/pages/capture/leave_guard.ts` | Holding a navigation; asking | 9 |
| `src/pages/capture/setup_view.tsx`, `analyzer_box.tsx`, `keys_panel.tsx`, `key_dialog.tsx` | Sketches 1 to 4, 8 | 10 |
| `src/pages/capture/live_view.tsx`, `frame_list.tsx`, `filter_bar.tsx`, `frame_fields.tsx`, `frame_bytes.tsx` | Sketches 5 to 7 | 11 |
| `src/pages/capture/phone_view.tsx`, `more_sheet.tsx` | Sketches 9 to 17 | 12 |
| `e2e/capture.spec.ts`, `e2e/capture_board.ts` | The flows in a real browser | 13 |

`capture_page.tsx` picks the view. `capture_state.ts` and `logic.ts` stay and keep serving "In a file" and "In
Wireshark".

---

### Task 1: The Capture page as a lazy chunk

**Files:** create `src/pages/capture_chunk.ts`; modify `src/shell/shell.tsx`, `src/shell/lazy_pages.ts`,
`scripts/check_size.mjs`, `STYLEGUIDE.md` ("Lazy pages": three chunks, Capture only through `pages/capture_chunk.ts`);
tests `tests/shell/lazy_pages.test.ts`, `tests/shell/shell.test.tsx`, `tests/scripts/check_size.test.ts`.

**Interfaces:**
- Produces: `export const pages: PageMap` with the key `capture`. The page is not wrapped in `afterStatus`: it works
  before the first status, as today.

```
lazy_pages
    LAZY_PAGE_IDS
        On the list
            - holds today's six ids and "capture"
    loadLazyPages
        On "capture"
            - gives a page map with "capture" only
            - loads nothing of the Thread chunk
check_size
    main
        On a build with three lazy chunks
            - exits 0
        On a build with two
            - fails with "expected 3 lazy chunks, found 2"
Shell
    On /ui/capture
        - shows the Packet capture page once its chunk has loaded
        - shows "Page not loaded" when the chunk cannot be fetched
```

- [ ] Change the tests to the tree above; run `make web-test`; expect these to fail.
- [ ] Move the page into the chunk, set `LAZY_CHUNKS_EXPECTED` to 3, change the styleguide line.
- [ ] If `make web-build web-size` reports "needs 1 more script(s)", add the shared module it names to
  `SHARED_WITH_LAZY_CHUNKS`.
- [ ] Run `make web-lint web-test web-build web-size`. Expect no failure and a first screen of about 85 KB (86.5
  before).
- [ ] Commit `feat(web): load the Packet capture page on demand`.

---

### Task 2: Test captures

Needs the bench. It can run at any time before Task 5.

**Files:** create `tools/zigbee_capture.py`, `tools/tests/test_zigbee_capture.py`, `tests/captures/zigbee.pcap`,
`tests/captures/thread.pcap`, `tests/captures/captures.json`, `tests/captures/README.md` (how each was made).

**Interfaces:**
- Produces: `captures.json` with, for each capture, `file`, `frames`, `key` (hex) and `channel`. Later tests read counts
  and keys from it, never from literals.
- `python3 tools/zigbee_capture.py OUT [--frames N] [--key HEX]`: a pcap like the board's (link type 283, IEEE 802.15.4
  TAP, with RSSI, channel and LQI), channel 20, default key `00112233445566778899aabbccddeeff`.

```
zigbee_capture
    main
        Default run
            - writes 200 frames between two devices: On/Off commands and reports, encrypted with the key
            - writes an ack after every tenth frame
            - starts with a beacon request and two beacons
        Same arguments twice
            - writes the same bytes
        Key that is not 32 hex digits
            - exits 2 and names the problem
            - writes no file
```

- [ ] Write the pytest class per scenario, see it fail, write the script. AES-CCM comes from `cryptography`, imported
  inside the script; `Makefile`'s `PYTEST` and the `pip install` line of `test-tools` in `.github/workflows/build.yml`
  get `cryptography` added.
- [ ] Run `make test-tools`. Expect a pass.
- [ ] Record the Thread capture. Boards: `nano-db-a` captures; `devkit-a` and `moddevkit-a` talk.
    1. Lease all three with `clerk`. Read `app.version`, `mode` and the active dataset of each, and keep the datasets
       only in the scratchpad.
    2. Make a new active dataset with a random key: name `otbr-capture`, channel 26. `PUT` it to `devkit-a` and
       `moddevkit-a` and wait until one is leader and one router. Give it to `nano-db-a` too.
    3. Capture 120 s on channel 26. Meanwhile: pings of 32 and 1,000 bytes both ways, a topology scan (CoAP on port
       61631), one `dns resolve` and one `scan` from a board's console, and one restart of Thread on `moddevkit-a`.
    4. `PUT` each board's own dataset back. Check that all three are on their old network with their old role or
       another attached one. Release the leases with a note, and delete the datasets from the scratchpad.
- [ ] Cut the capture to the smallest run of frames that holds acks, MLE, an echo request and its reply, CoAP on port
  61631, DNS and a packet split over several frames; at most 100 KB. Check it in `tshark` with the key. Beacons are
  taken if there are any.
- [ ] Commit `test(web): captures of a Thread and a Zigbee network made for the tests`.

---

### Task 3: Keys and filters

**Files:** create `src/lib/dataset.ts`, `src/pages/capture/keys.ts`, `src/pages/capture/filters.ts`; modify
`src/pages/network/dataset_logic.ts` (uses `splitDataset`), `src/shell/lazy_pages.ts` (`splitDataset` is shared by two
lazy chunks); tests `tests/lib/dataset.test.ts`, `tests/pages/capture/keys.test.ts`, `filters.test.ts`.

**Interfaces, produced:**
- `splitDataset(hex: string): Map<number, number[]> | null` and `networkOf(hex: string): { name: string; key: string } |
  null` (TLV 3 and TLV 5).
- `type KeyKind = 'thread' | 'zigbee'`
- `type NetworkKey = { id: string; kind: KeyKind; name: string; hex: string; remembered: boolean }`; `hex` is 32
  lowercase digits without colons.
- `type ParsedKey = { ok: true; hex: string } | { ok: false; problem: string }`
- `parseThreadKey(text: string): ParsedKey`, `parseZigbeeKey(text: string): ParsedKey`
- `addKey(list: NetworkKey[], add: { kind; text; name; remember }, boardKey: string | null, store: Store): { ok: true;
  list: NetworkKey[] } | { ok: false; problem: string }`
- `removeKey(list, id, store): NetworkKey[]`, `readRemembered(store): NetworkKey[]`, `forgetRemembered(store): void`
- `keyFiles(boardKey: string | null, list: NetworkKey[]): Record<'ieee802154_keys' | 'zigbee_pc_keys', string>`, in the
  row format of S 6.4; the Zigbee label is `key 1`, `key 2`, …, never the user's name.
- `type QuickFilter = 'hide_acks' | 'hide_beacons' | 'thread_control' | 'coap' | 'dns' | 'not_decrypted'`,
  `QUICK_FILTERS` (id, label, `hide` or `show`, expression), `DEFAULT_QUICK: ReadonlySet<QuickFilter>`
- `composeFilter(typed: string, quick: ReadonlySet<QuickFilter>, hiddenFrames: number): string`

Storage key: `capture:keys`, a JSON list of `{ kind, name, hex }`. `Store` is the type of `lib/nicknames.ts`.

| Quick filter | Expression |
| --- | --- |
| Hide acks | `wpan.frame_type == 2` |
| Hide beacons | `wpan.frame_type == 0 \|\| wpan.cmd == 7` |
| Thread control | `mle \|\| (coap && udp.port == 61631)` |
| CoAP | `coap` |
| DNS | `dns \|\| mdns` |
| Not decrypted | `(wpan.security == 1 && data) \|\| (mle && !mle.cmd) \|\| zbee_sec.encrypted_payload` |

```
dataset
    splitDataset
        Complete dataset
            - returns the bytes of each TLV
        Not hex, or a TLV longer than the rest
            - returns null
    networkOf
        Dataset with a name and a key
            - returns both
        Dataset without a key
            - returns null
keys
    parseThreadKey
        32 hex digits, with or without colons, any case, spaces around
            - returns the key in lowercase without colons
        Wrong length
            - says "This key has 28 hex digits. It needs 32."
        Other characters
            - says that only hex digits are allowed
        Nothing typed
            - asks for the key
    parseZigbeeKey
        32 hex digits, with or without colons
            - returns the key
        16 numbers from 0 to 255, with or without brackets
            - returns the key
        Wrong count, or a number over 255
            - says what is wrong
    addKey
        New key
            - appends it with a name, or with "Thread key" or "Zigbee key" when none was typed
        Key already in the list of its kind, or the board's own key
            - is refused
        Remember is on
            - stores it in the browser
        Remember is off
            - stores nothing
        The browser refuses to store
            - adds the key as not remembered
    removeKey
        Remembered key
            - deletes it from the browser's storage and keeps the others
    readRemembered
        Storage missing, unreadable, or with an entry that is not a key
            - returns the valid keys only
    forgetRemembered
        Keys remembered
            - removes the storage entry
    keyFiles
        Several keys of both kinds
            - writes one row per key into the file of its kind, the board's key first
            - does not contain the names
        No keys
            - writes empty files
filters
    composeFilter
        Nothing typed, defaults
            - hides acks and beacons
        Typed filter with "or"
            - keeps it together as one condition
        Two kinds switched on
            - shows frames of either kind
        Everything off and nothing typed
            - is empty
        Teaching frames in front of the window
            - adds "frame.number > <count>", whatever else is chosen
```

- [ ] Write the tests, see them fail, implement, run the checks. The dataset tests of the Network page pass unchanged.
- [ ] Commit `feat(web): network keys and filters for the packet analyzer`.

---

### Task 4: Downloading the analyzer

**Files:** create `src/pages/capture/analyzer_types.ts`, `analyzer_files.ts`; modify `package.json` and the lockfile
(`@goodtools/wiregasm` exactly `2.1.0`, development only), `STYLEGUIDE.md` ("Dependencies": the exception of S 9);
tests `tests/pages/capture/analyzer_files.test.ts`.

**Interfaces, produced:**
- `type AnalyzerFiles = { js: ArrayBuffer; wasmGz: ArrayBuffer; dataGz: ArrayBuffer }`
- `type LoadFailure = { kind: 'unreachable' | 'refused' | 'unsupported'; detail: string }`
- `ANALYZER_BASE: string`, `ANALYZER_FILES: readonly { name: string; sha256: string; bytes: number }[]`. `bytes` are the
  sizes of version 2.1.0 (js 377155, wasm.gz 21500452, data.gz 523229), so the total is known from the start.
- `missingFeature(scope): string | null`, checking `WebAssembly`, `Worker` and `DecompressionStream`
- `loadAnalyzerFiles(onProgress: (done: number, total: number) => void, signal: AbortSignal): Promise<{ ok: true; files:
  AnalyzerFiles } | { ok: false; failure: LoadFailure } | { ok: false; cancelled: true }>`

The checksum is checked with `fetch(<blob URL>, { integrity: 'sha256-…' })`; `crypto.subtle` does not exist on plain
HTTP. happy-dom does not check `integrity`, so the unit test only asserts that the blob URL is fetched with it and what
happens when that rejects. Task 13 proves it in a browser.

```
analyzer_files
    loadAnalyzerFiles
        Browser has what the analyzer needs
            - requests the three pinned URLs of version 2.1.0
            - sends no referrer and no credentials
            - reports downloaded and total bytes as data arrives
            - returns the checked files
        Browser lacks WebAssembly, workers or gzip decompression
            - fails as "unsupported" and names what is missing
            - requests nothing
        CDN cannot be reached
            - fails as "unreachable" with the file's URL
        CDN answers with an HTTP error
            - fails as "unreachable" with the URL and the status
        No data for 15 s
            - fails as "unreachable" with "No data for 15 s"
            - aborts the other downloads
        A file's checksum differs
            - fails as "refused" with "<file>: checksum does not match"
        Cancelled
            - aborts all downloads
            - reports no error
    ANALYZER_FILES
        Compared with the npm package 2.1.0
            - has the checksum and the size of each of its files
```

- [ ] Write the tests, see them fail, implement, run the checks.
- [ ] Commit `feat(web): download and check the packet analyzer`.

---

### Task 5: The analyzer in its sealed frame

**Files:** modify `analyzer_types.ts`; create `src/pages/capture/analyzer_worker.ts`, `analyzer_client.ts`; tests
`tests/pages/capture/analyzer_worker.test.ts` (Node environment, real Wiregasm, captures of Task 2),
`analyzer_client.test.ts` (fake frame).

**Interfaces, produced:**
- `type FrameRow = { number: number; source: string; destination: string; protocol: string; rssi: string; info: string
  }`; `number` is the analyzer's own.
- `type FrameField = { label: string; start: number; length: number; view: number; reference: number | null; children:
  FrameField[] }`
- `type FrameDetail = { number: number; views: { name: string; bytes: Uint8Array }[]; fields: FrameField[] }`
- `interface Analyzer` with
    - `version: string`
    - `replace(file: Uint8Array): Promise<number>`: opens a whole pcap file, resolves with its frame count
    - `append(frames: Uint8Array): Promise<number>`: the same after adding whole frames
    - `rows(filter: string, from: number | 'end', count: number): Promise<{ matched: number; from: number; rows:
      FrameRow[] }>`
    - `checkFilter(text: string): Promise<string | null>`: Wireshark's reason, or null
    - `origins(upTo: number): Promise<number[]>`: the frames up to that number which any frame names as the origin of a
      sender address (S 6.6)
    - `frame(number: number): Promise<FrameDetail>`
    - `stop(): void`
- `class AnalyzerStopped extends Error`
- `startAnalyzer(files: AnalyzerFiles, keyFiles: Record<string, string>): Promise<{ ok: true; analyzer: Analyzer } | {
  ok: false; failure: LoadFailure }>`
- `type WorkerScope = { onmessage; postMessage; importScripts(url: string): void; loadWiregasm? }`: the worker's `self`.
  In the Node tests `importScripts` sets `loadWiregasm` from the npm package.
- `analyzerWorker(scope: WorkerScope): void`: everything it needs is inside the function. No import other than types,
  and no reference to module constants: its source text is what runs in the frame.

Rules:
- Settings, files and columns as S 6.4. Column order: number, source, destination, protocol, RSSI, origin, info.
- The frame's policy is the one in S 6.4. The client accepts messages only from its own frame's window.
- The origin query is `wpan.src64.origin && wpan.src64.origin <= <upTo>`; the origins are read from the column.
- `getFrames(filter, 0, 0)` returns every match, so `rows` never passes a count of 0.
- Wiregasm objects are deleted when a new file is opened.

```
analyzer_worker (real Wiregasm)
    start
        Thread and Zigbee keys, a wrong one of each first
            - decodes the encrypted frames of both captures
        Function text evaluated on its own
            - starts, so it depends on nothing outside itself
    replace
        File with a header and no frame
            - resolves with 0
            - rows are empty for any valid filter
    append
        Second half of a capture after the first
            - resolves with the number of frames in the file now
            - gives the same rows as the whole file
    rows
        Each quick filter on the test captures
            - matches the frames of its kind and no others
        "Not decrypted" without the key
            - matches every encrypted frame: Thread data, MLE and Zigbee
        From "end"
            - returns the last matching rows and where they start
        Thread frame
            - has the RSSI of the capture
    origins
        First half of the Thread capture
            - names the frames that taught the sender addresses
        Those frames in front of the second half
            - leave no frame undecoded that the whole capture decodes, apart from packets cut in two
        Second half alone
            - leaves some undecoded
    frame
        Encrypted frame that could be read
            - returns every byte view with its name, raw first
            - tells for each field its view and position, inside that view
        Frame with one view
            - returns its fields and the raw bytes
        Reply to a ping
            - has a field that refers to the request's number
    checkFilter
        "mle.cmd = = 4"
            - returns Wireshark's reason
        Valid or empty filter
            - returns null
analyzer_client
    startAnalyzer
        Analyzer starts
            - resolves with the Wireshark version
            - the frame is hidden and allows only scripts
        Analyzer does not start
            - fails as "unsupported" with the reason
            - removes the frame
    append
        New whole frames
            - sends only those bytes
    any request
        Two at once
            - sends the second after the first was answered
        Analyzer crashes
            - rejects every open request as "stopped" with the reason
        No answer for 30 s
            - rejects as "stopped"
            - removes the frame
        Message from another window
            - is ignored
    stop
        Running
            - removes the frame and its URLs
            - rejects open requests as "stopped"
```

- [ ] Write the worker's tests against the real package, see them fail, write the worker. If a quick filter of Task 3
  matches wrongly, correct its expression there.
- [ ] Write the client's tests with a fake frame, see them fail, write the client.
- [ ] Run the checks. Expect the worker tests under 20 s in total: start one analyzer per key set, not one per test.
- [ ] Commit `feat(web): run the packet analyzer in a sealed frame`.

---

### Task 6: The capture stream

**Files:** modify `src/api/client.ts`; create `src/pages/capture/pcap.ts`, `capture_stream.ts`; tests
`tests/api/client.test.ts`, `tests/pages/capture/pcap.test.ts`, `capture_stream.test.ts`.

**Interfaces, produced:**
- `requestStream(path: string, opts: { timeoutMs?: number; signal?: AbortSignal }): Promise<ApiResult<ReadableStream
  <Uint8Array>>>`. The timeout covers the time until the answer's headers only. `request()` and it share one function
  that turns an error answer into an `ApiResult`.
- `class PcapReader` with `push(bytes: Uint8Array): Uint8Array[]` (the whole records that are now complete, each with
  its 16-byte header) and `header: Uint8Array | null` (24 bytes)
- `recordTime(record: Uint8Array): number`, seconds
- `openCapture(url: string, on: { frames(records: Uint8Array[]): void; end(how: 'ended' | 'lost'): void }): Promise<{
  ok: true; header(): Uint8Array | null; close(): void } | Extract<ApiResult<never>, { ok: false }>>`

A record that claims more than 65,535 bytes cannot be right; the stream then ends as "lost".

```
api/client
    requestStream
        Board accepts
            - hands out the body as it arrives
            - does not end it when the timeout passes
        Board answers with an error
            - returns the same result as request()
        Board does not answer
            - returns the same result as request()
pcap
    push
        A record split over two pieces
            - returns it once, when it is complete
        The file header split over two pieces
            - returns nothing until it is complete
        Several records in one piece
            - returns all of them in order
        A record longer than 65,535 bytes
            - throws
capture_stream
    openCapture
        Board accepts
            - reports the frames as they arrive
        Board refuses
            - returns the board's error
        No answer within 10 s
            - returns "timeout"
    end of the stream
        Closed by the board
            - reports "ended"
        Broken connection, or a record that cannot be right
            - reports "lost" after the frames before it
        Closed by the page
            - aborts the request
            - reports nothing more
```

- [ ] Write the tests, see them fail, implement, run the checks.
- [ ] Commit `feat(web): read a running capture as a stream`.

---

### Task 7: The rolling window

**Files:** create `src/pages/capture/frame_window.ts`; test `tests/pages/capture/frame_window.test.ts`.

**Interfaces:**
- Consumes: `recordTime` (Task 6).
- Produces: `KEEP = 20000`, `TRIM_AT = 22000`, `STOPPED_MAX = 50000`, and `class FrameWindow` with
    - `constructor(header: Uint8Array, limits?: { keep: number; trimAt: number; stoppedMax: number })`; the limits are
      for tests, also the end-to-end ones
    - `add(records: Uint8Array[]): void`
    - `received`, `held`, `gone`, `teaching`: numbers (`held` leaves the teaching frames out)
    - `needsTrim: boolean`; `leavingUpTo: number`: the analyzer number of the last frame that would leave
    - `trim(origins: readonly number[]): void`; `trimStopped(): boolean` for a stopped analyzer
    - `file(): Uint8Array`: header, teaching frames, frames
    - `recordsAfter(count: number): Uint8Array`: the bytes of the records after the first `count` of `file()`
    - `captureNumber(analyzerNumber: number): number`; `analyzerNumber(captureNumber: number): number | null`, null when
      the frame has left
    - `timeOf(analyzerNumber: number): number`: seconds since the capture's first frame
    - `translate(text: string): string`: the numbers in "reply in N", "request in N", "Reassembled in #N", "Frame N:"
      and "Frame Number: N"

The algorithm of `trim` is the pseudocode in S 6.6. Origins are analyzer numbers and may name frames already hidden.

```
frame_window
    add
        Frames arrive
            - counts them as received and held
    trim
        Fewer than 22,000 frames
            - is not needed
        22,000 frames
            - lets the oldest leave and keeps the newest 20,000
            - keeps every leaving frame that is named as an origin
            - keeps teaching frames of earlier trims that are still named
            - drops teaching frames nobody names any more
    trimStopped
        Analyzer stopped, fewer than 50,000 frames
            - lets nothing leave
        Analyzer stopped, 50,000 frames
            - lets the oldest leave
            - keeps the teaching frames known so far
    file
        Nothing has left
            - is the header and every frame
        Older frames have left
            - holds the teaching frames, then the frames that stayed
    recordsAfter
        New frames since the last opening
            - returns only their bytes
    captureNumber
        Nothing has left
            - is the analyzer's number
        Older frames have left
            - is the number the frame had before
        A teaching frame
            - is the number it had before
    analyzerNumber
        Frame on the page
            - is its number in the file
        Frame that has left
            - is null
    timeOf
        Older frames have left
            - still counts from the first frame of the capture
    translate
        "Echo (ping) reply … (request in 4)" after a trim
            - names the number in the capture
        Text with other numbers
            - leaves them alone
```

- [ ] Write the tests with small limits, plus one with the real ones; see them fail; implement; run the checks.
- [ ] Commit `feat(web): rolling window over a running capture`.

---

### Task 8: The capture session

**Files:** create `src/pages/capture/capture_session.ts`; test `tests/pages/capture/capture_session.test.ts` (fake
analyzer, fake stream, fake timers).

**Interfaces:**
- Consumes: everything of Tasks 3 to 7; `refreshStatus`, `status` (`state/board.ts`), `stopCapture`'s request.
- Produces module-level signals in `captureSession`:
    - `load`: `{ state: 'idle' } | { state: 'loading'; done: number; total: number } | { state: 'failed'; failure:
      LoadFailure } | { state: 'loaded' }`
    - `phase`: `'none' | 'starting' | 'capturing' | 'ended'`; `end`: `'finished' | 'radio_fault' | 'connection' | null`
    - `analyzer`: `'running' | 'restarting' | 'stopped'`; `stoppedReason: string`; `undecoded: number`
    - `counts`: `{ received; held; gone; matched; dropped; notDecrypted }`
    - `rows`: `{ from: number; items: ListRow[] }`; `ListRow` is `FrameRow` with the capture's number, `time` and
      translated `info`
    - `selected`: `{ number: number; detail: FrameDetail | null; gone: boolean } | null`
    - `filterText`, `filterProblem: string | null`, `quick`, `following: boolean`
    - `keys: NetworkKey[]`; `boardNetwork: { name: string; key: string } | null`; `boardKeyProblem: string | null`
    - `saved: boolean`; `line`: the message line; `channel`, `duration`, `startedAt`
- Produces actions: `loadAnalyzer()`, `cancelLoad()`, `startCapture(channel: string, duration: number)`, `endCapture()`
  (Stop), `restartAnalyzer()`, `addNetworkKey(...)`, `removeNetworkKey(id)`, `setFilter(text)`, `toggleQuick(id)`,
  `showRows(from, count)`, `setFollowing(on)`, `selectFrame(number)`, `selectNeighbour(step: 1 | -1)`, `savePcap()`,
  `newCapture()`, `discard()`, `resetSession()` (tests).

Rules:
- All of it is module state, so loading and the analyzer survive moving between pages (S 5.1).
- One loop feeds the analyzer (S 6.3): open, count, rows in view, then trim if needed. "The last opening took" includes
  those questions. After a pause of any length there is one opening.
- A stream that ended normally is a radio fault when the fresh status says `sniffer.ended_by_fault`.
- `selectNeighbour` follows the filtered list.
- The file is saved as `sniffer.pcap` through a blob URL.

```
capture_session
    loadAnalyzer
        Files load and the analyzer starts
            - state becomes "loaded"
            - starts no capture
            - reads the board's network for the first key row
        Loading fails
            - state becomes "failed" with the kind
            - sends no capture request to the board
        Pressed again after a failure
            - starts a new download
        Pressed twice
            - downloads once
        Cancelled
            - state goes back to "idle"
    startCapture
        Analyzer loaded
            - reads the board's Thread key before the capture request
            - restarts the analyzer when that key has changed
            - phase becomes "capturing"
        Board's key cannot be read
            - marks the board's row
            - starts the capture
        Board refuses, or gives no answer
            - shows errorMessage()'s text
            - phase goes back to "none"
        Bad channel, or the border router is not running
            - shows today's message
            - sends nothing
        After an earlier capture
            - numbers, counts, rows and selection start over
            - the analyzer gets a file without the old frames
            - the new frames count as not saved
    decode
        Frames arrive
            - opens the capture at most once a second
            - waits 4 times the last opening time when that is longer
            - keeps the selected frame
        Following
            - shows the last matching rows
        Not following
            - keeps the rows in view
        Window is full
            - asks for the origins, then gives the analyzer the new file
            - capture goes on
            - reports how many frames have left
        Timers stood still for minutes
            - opens the capture once
        Selected frame leaves
            - keeps its fields and bytes open
            - says that it has left the page
    setFilter
        Valid
            - shows the matching rows and their count
        Invalid
            - reports Wireshark's reason
            - keeps the rows and the count of the last valid filter
    analyzer stops
        During a capture
            - capture goes on
            - keeps the rows shown
            - reports how many frames are not decoded
    restartAnalyzer
        After it stopped
            - gives it all frames on the page
        It does not start
            - stays "stopped" with the reason
    addNetworkKey, removeNetworkKey
        During a capture
            - restarts the analyzer with the new keys
            - does not touch the capture request
        Analyzer not loaded
            - only changes the list
    endCapture
        Capturing
            - asks the board to stop
            - keeps the frames
        Board does not answer
            - closes the page's own request
            - says that the board did not answer
    end
        Board closed the stream
            - reason is "finished"
            - decodes the last frames
        Status names a radio fault
            - reason is "radio fault"
        Connection lost
            - reason is "connection"
            - keeps the frames
    savePcap
        During or after a capture
            - gives a file with the window's frames
            - counts as saved until another frame arrives
    discard
        During a capture
            - closes the capture request
            - drops the frames
            - keeps the analyzer loaded
```

- [ ] Write the tests, see them fail, implement, run the checks.
- [ ] Commit `feat(web): capture session: stream, analyzer and window together`.

---

### Task 9: Asking before leaving

**Files:** create `src/state/leave.ts`, `src/pages/capture/leave_guard.ts`; modify `src/shell/search_box.tsx`; tests
`tests/state/leave.test.ts`, `tests/pages/capture/leave_guard.test.tsx`, `tests/shell/search_box.test.tsx`.

**Interfaces, produced:**
- `state/leave.ts`: `holdLeaving(ask: (go: () => void) => void): () => void` (returns the release) and `leave(go: () =>
  void): void`, which calls `go` at once when nothing holds.
- `leave_guard.ts`: `useLeaveGuard(armed: boolean): { asking: boolean; stay(): void; leaveAndDiscard(): void }` and
  `openFrameEntry(): void`, `closeFrameEntry(): void` for the phone's frame screen.

`armed` is: starting or capturing, or ended with frames that were not saved. How Back is held (tried, see above):

```
arming:          push one entry marked "guard" with the page's own address
Back while armed:
    now on a "guard" entry   -> a frame screen was closed: show the list
    now on the entry before  -> ask
stay:            push the "guard" entry again
leave after a link or the search:  release, then navigate there
leave after Back:                  release, then go back once more
opening a frame on a phone:        push an entry marked "guard" and "frame"
disarming without leaving:         keep the entry; the next Back is passed on once more
```

Link clicks are caught on `window` in the capture phase, before the router's own listener. Clicks that open another tab
or a download, and links to other sites in a new tab, are left alone.

```
leave
    leave
        Nothing holds
            - goes at once
        Held
            - asks and does not go
        Released
            - goes at once
leave_guard
    leaving
        Link in the UI, a search result, or Back, during a capture
            - asks, and stays on the page until answered
        Leave and discard
            - closes the capture request
            - goes to the chosen page
        Stay
            - changes nothing
            - asks again the next time
        Click that opens a new tab
            - does not ask
        Closing or reloading the tab during a capture
            - the browser asks
        Capture ended, frames not saved
            - asks
        Capture ended, frames saved, or no frames
            - does not ask
            - one Back leaves the page
        Back from one frame on a phone
            - returns to the list
            - does not ask
        Forward after Back from a frame
            - stays on the list
```

- [ ] Write the tests, see them fail, implement, run the checks.
- [ ] Commit `feat(web): ask before leaving a running capture`.

---

### Task 10: Before the capture

**Files:** create `setup_view.tsx`, `analyzer_box.tsx`, `keys_panel.tsx`, `key_dialog.tsx` in `src/pages/capture/`, with
CSS modules where needed; modify `capture_page.tsx`; tests `tests/pages/capture/setup_view.test.tsx`,
`analyzer_box.test.tsx`, `keys_panel.test.tsx`, `capture_page.test.tsx` (today's effects move under "In a file" and "In
Wireshark").

**Interfaces:** consumes `captureSession` and its actions; reuses `Segmented`, `Field`, `Panel`, `Button`, `Chip`,
`Modal`, `CopyField`, `MessageLine`.

Order and texts: sketches 1 to 4 and 8, on a phone 9 and 10. Default length 10 min (sketch 1; today 1 min).

```
capture_page
    render
        Opened
            - requests nothing from the CDN
            - shows "Load packet analyzer" and no "Start capture"
        "In a file"
            - shows today's download link for the channel and length
            - shows no analyzer box and no keys
        "In Wireshark"
            - shows today's command for the channel and length
        Loading failed
            - keeps form, keys and menu usable
        "Save to a file instead"
            - switches to "In a file" with the same channel and length
            - starts no capture
        Capture started elsewhere
            - shows the running panel with "Stop capture" and no frame list
analyzer_box
    render
        Not loaded
            - names the size and cdn.jsdelivr.net
        Loading
            - shows "14 of 22 MB" and a progress bar, and offers "Cancel"
        Unreachable
            - says that no capture has started and that Thread keeps running
            - offers "Try again" and "Save to a file instead"
            - "Details" holds the URL and the reason
        Refused
            - says "The packet analyzer was refused", with the same buttons
        Unsupported
            - says "This browser cannot run the packet analyzer"
            - offers only "Save to a file instead"
        Loaded
            - offers "Start capture"
keys_panel
    render
        Board's network known
            - lists it first as "Always used", without "Remove"
        Board's key could not be read
            - says so in its row
        Keys added
            - shows name and last four digits, never the whole key
        "Remove"
            - removes the key
key_dialog
    submit
        Valid key
            - adds it and closes
        Invalid or repeated key
            - shows the reason under the field and stays open
        "Remember this key in this browser"
            - is off at first
            - says that the key is stored unencrypted
        During a capture
            - says that the analyzer restarts and the capture goes on
```

- [ ] Write the tests, see them fail, implement, run the checks.
- [ ] Compare with sketches 1 to 4 and 8 at 1280 px, in the light and the dark theme.
- [ ] Commit `feat(web): packet capture setup with the analyzer and network keys`.

---

### Task 11: The live view on a wide screen

**Files:** create `live_view.tsx`, `frame_list.tsx`, `filter_bar.tsx`, `frame_fields.tsx`, `frame_bytes.tsx` in
`src/pages/capture/`, with CSS modules; modify `capture_page.tsx` (page width without the 48rem limit while frames are
shown); tests of the same names under `tests/pages/capture/`.

**Interfaces, produced** (Task 12 reuses them):
- `FrameList({ compact }: { compact: boolean })`: rows of a fixed height, draws those in view plus 10 on each side.
- `FilterBar({ compact })`, `FrameFields({ detail, selected, onSelect })`, `FrameBytes({ detail, selected, perRow })`
- `CaptureEnd()`: the "Ended" and "Ended early" line with its buttons.

```
live_view
    render
        Capturing
            - shows channel, time left, frames, dropped, "Save .pcap" and "Stop capture"
        No frame yet
            - says "No frames yet"
        Older frames have left
            - says "This page keeps at least the newest 20,000 frames.", how many are gone and how to keep all
        Frames not decrypted
            - says how many, with "Show them" and "Keys"
        Analyzer stopped
            - says that the capture is still running
            - says up to which frame the list goes and how many are not decoded yet
            - offers "Restart analyzer" and "Save .pcap"
        Ended, by a radio fault, or by a lost connection
            - shows the text for its cause, with "Save .pcap" and "New capture"
        Leaving is asked
            - shows "Stop the capture?" with the number of frames, "Stay" and "Leave and discard"
frame_list
    render
        Thousands of frames
            - draws only the rows in view and a few around them
            - scrolls as long as all of them
        New frames while following
            - stays at the end
        Scrolled up
            - stops following and stays where it is
        Scrolled back to the end, or "Pause list" pressed again
            - follows again
        Info with HTML in it
            - shows it as text
    keyboard
        Up and Down on the list
            - selects the previous or next frame
filter_bar
    typed filter
        Typing pauses, or Enter
            - applies the filter
        Invalid
            - shows the reason and marks the field
            - keeps the rows of the last valid filter
    quick filters
        Pressed
            - switches the filter and says so to assistive technology
    count
        Always
            - shows "<matching> of <frames on the page> frames"
frame_fields
    render
        Frame selected
            - shows its fields as a tree, with only the innermost protocol open
        Field that refers to a frame on the page
            - links to it by its number in the capture
        Field that refers to a frame that has left
            - shows the number without a link
        Selected frame has left the page
            - says "This frame has left the page"
frame_bytes
    render
        Several byte views
            - has a tab for each, in their order
        Field selected
            - opens its byte view
            - marks its bytes
        Field without bytes
            - marks nothing
```

- [ ] Write the tests, see them fail, implement, run the checks. "The tree" uses `role="tree"` with arrow keys; the
  list's column headings are a real table header for assistive technology.
- [ ] Compare with sketches 5 to 7 at 1280 px and at 800 px, in both themes.
- [ ] Commit `feat(web): live frame list, filters, fields and bytes`.

---

### Task 12: The phone

**Files:** create `phone_view.tsx`, `more_sheet.tsx` in `src/pages/capture/`, with CSS modules; modify
`capture_page.tsx` (`useMedia(PHONE_QUERY)`); tests of the same names.

**Interfaces:** consumes the components of Task 11 with `compact`, `openFrameEntry` and `closeFrameEntry` of Task 9.

```
phone_view
    render
        List
            - shows two lines per frame
            - offers every quick filter in one row
            - keeps "Stop" above the list
        Frame tapped
            - opens it on its own screen, with "Fields" first
        "Bytes" of a selected field
            - opens the Bytes tab in the field's byte view
            - marks its bytes and names the field
            - shows 8 bytes to a row
        "Previous" and "Next"
            - go through the filtered list, and are off at its ends
        "All frames"
            - shows the list where it was left
        Analyzer stopped, older frames gone, ended
            - shows the same texts and buttons as the wide screen
        Turned to a wide screen with a frame open
            - keeps the frame selected
more_sheet
    render
        Opened
            - shows frames, dropped and not decrypted
            - offers "Pause list", "Save .pcap" and "Keys"
        One chosen
            - does it and closes
        Escape, or a tap outside
            - closes it and gives focus back to "More"
```

- [ ] Write the tests, see them fail, implement, run the checks.
- [ ] Compare with sketches 9 to 17 at 390 x 844, in both themes. Check that nothing scrolls sideways at 320 px except
  the quick filters.
- [ ] Commit `feat(web): packet capture on a phone`.

---

### Task 13: End-to-end tests

**Files:** create `e2e/capture_board.ts`, `e2e/capture.spec.ts`; modify `e2e/routes.spec.ts` if the lazy page changes
what it waits for.

**Interfaces, produced** (`capture_board.ts`):
- `stubCdn(page, how: 'ok' | 'blocked' | 'changed')`: answers the CDN's three URLs from `node_modules`, with
  `Access-Control-Allow-Origin: *`; "changed" flips one byte of `wiregasm.wasm.gz`.
- `stubCapture(page, file)`: replaces `fetch` of `/device/sniffer.pcap` in the page with a body the test feeds and ends.
  Playwright can only answer with a whole body, which would end the capture at once.
- `smallWindow(page, { keep, trimAt })`: sets `window.__captureLimits` before the page loads. The session reads it once,
  when a capture starts, and passes it to `FrameWindow`. It is the only test hook in the product code.

```
capture
    load and capture
        - nothing goes to the CDN before the button
        - the test captures show decoded frames
        - a new frame appears within 3 s
    CDN blocked
        - the error shows, the menu and "In a file" work, the board got no capture request
    changed file
        - the analyzer is refused
    keys
        - the Zigbee capture decodes only after its key is added, and the capture goes on
    sealed frame
        - code inside it can reach neither the board nor the CDN
    crash
        - after the worker is ended, "Restart analyzer" brings the list back
    rolling window with small numbers
        - older frames leave, numbers stay, and encrypted Thread frames stay readable
    leaving
        - a link, the search and Back ask; "Stay" stays; "Leave and discard" goes there
    phone size
        - list, frame, bytes and Back work
    whole flow
        - no console error
```

- [ ] Write the specs and make them pass: `make web-build web-e2e`.
- [ ] Commit `test(web): packet capture end to end with the real analyzer`.

---

### Task 14: Docs, review and the board

**Files:** `docs/sniffer.md`, `docs/web-ui.md`, `docs/development.md` (the test captures), `NOTICE`,
`src/pages/about/logic.ts` with its test, `e2e/docs_shots.spec.ts`, `docs/images/capture*.png`, `CHANGELOG.md` (section
"Unreleased").

- [ ] `docs/sniffer.md`: capturing on the page comes first; the internet need and what the CDN sees (S 6.2); keys and
  where they stay; the rolling window; that `frame.number` counts inside the window; what "not decrypted" means. "In a
  file" and "In Wireshark" stay as they are.
- [ ] `NOTICE` and the About page name Wiregasm 2.1.0, GPL-2.0-or-later, loaded from cdn.jsdelivr.net by the browser and
  not part of the firmware.
  ```
  about/logic
      LICENCES
          On the list
              - names Wiregasm, its licence and that the browser loads it
  ```
- [ ] Retake the screenshots with `make docs-screenshots IMAGE=<file>`: before the capture, live, one phone screen. The
  live ones use the test captures.
- [ ] Run everything once: `make web-lint web-test web-build web-size web-e2e test-tools`. Expect no failure.
- [ ] Commit `docs: packet capture in the browser`.
- [ ] Whole-branch review by a fresh reviewer; fix what it finds.
- [ ] One pass on a board, after the fixes. Lease `nano-db-a`, read `app.version` first, install this build's UI, and
  leave the board as found:
    - a live Thread capture decodes with the board's own key;
    - Thread comes back after each ending: time is up, Stop, tab closed during a capture, network cable of the computer
      pulled (the page must say "connection");
    - 15 minutes with a full window, with small limits;
    - one real phone, with its screen locked for a minute during a capture;
    - real Zigbee traffic and Safari, if there is a device for it.
- [ ] Report what was checked and what was not. Ask before pushing or opening the PR.

## Left for whichever merges second

PR 93 (login) is open. If it merges first, this branch adds S 5.9 while rebasing: `requestStream` handles an ended
session like `request()`, Log out does not ask and calls `forgetRemembered`, with the three effects S 8 lists for it. If
this merges first, PR 93 adds them.
