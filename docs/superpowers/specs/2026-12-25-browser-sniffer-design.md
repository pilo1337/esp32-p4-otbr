# Packet capture in the browser: design

Status: draft of 2026-12-26. The user accepted the draft of 2026-12-25 with two changes, both made here: a rolling
window instead of a frame limit, and sketches for the phone. Waiting for the approval of these two.

Marks used below: *(my call)* is a choice made while writing this spec, not one the user made. Everything else was
decided with the user or approved in the sketches. "Tested" means checked in the spike of 2026-12-25 and 2026-12-26
(section 10).

Sketches: `2026-12-25-browser-sniffer-mockup.html` (17 screens, sample data). Their texts are the texts of the feature
unless this spec says otherwise.

## 1. Purpose

The board can already record 802.15.4 traffic, but reading it needs Wireshark on a computer, the right command and the
network key typed into Wireshark's settings. This feature shows the frames live on the **Packet capture** page:
decoded, decrypted, filtered and explorable, with nothing to install.

The decoder is [Wiregasm](https://github.com/good-tools/wiregasm) 2.1.0, which is Wireshark 5.0 compiled for the
browser. It is too big for the board (22 MB packed; the web partition is 1 MB on 16 MB boards), so the browser
downloads it from the jsDelivr CDN when the user asks for it. In the UI it is called the **packet analyzer**.

## 2. Goals, non-goals, anti-goals

Goals:

- Watch a Thread or Zigbee channel live on the board's own page, on a computer or a phone.
- Read encrypted traffic: the board's own Thread key is used by itself; the user adds more Thread keys and Zigbee keys,
  separately, as many as they like.
- Nothing is downloaded from the CDN until the user presses **Load packet analyzer**.
- Without the CDN the UI keeps working. The user is told what failed and what to do, and Thread is not stopped.
- Saving a file and streaming into Wireshark keep working as today, and never need the analyzer.

Non-goals:

- Staying on Thread during a capture. The radio can only listen or take part. A second radio for capturing is a
  separate firmware project.
- Capturing on a board that runs only Zigbee. It is refused today and stays refused.
- Reading the Zigbee key from the board. The coordinator software (ZHA, Zigbee2MQTT) holds it; the user pastes it.
- Opening a saved `.pcap` on the page, graphs, a network map from captured traffic, sending frames.
- Changes to the firmware or the board's API. None are needed.

Anti-goals:

- A capture that starts and then cannot be shown because the analyzer failed to load.
- Third-party code that can reach the board. The board's API can change the network and install firmware.
- A slower first screen for people who never capture.

## 3. Constraints

- The board serves plain HTTP, so the page has no `crypto.subtle`, service worker or Cache API.
- One capture at a time, only in the mode `BR_RUNNING`. The capture ends when its HTTP response is closed.
- The first screen is at 86.5 KB of its 90 KB limit (`make web-size`, master of 2026-12-24).
- The open login change (PR 93) sends `X-Frame-Options: DENY` and `frame-ancestors 'none'` with the UI's files. This
  design works with and without it (tested with both headers).
- **Styleguide:** `STYLEGUIDE.md`, section "Web UI", applies to all of this. Section 9 lists the lines that change.

## 4. Approaches

1. **Our own decoder in the page.** Small and works offline. But Thread decoding (6LoWPAN, MLE, CoAP) and decryption
   would be written from scratch, and would always know less than Wireshark.
2. **Wiregasm served by the board.** Works without internet access. 22 MB does not fit any board's web partition.
3. **Wiregasm from the CDN, loaded on request** (picked by the user, 2026-12-25). Wireshark's own decoders and filter
   language. Cost: internet access on first use, 22 MB, and third-party code in the browser (section 6.2).

For the live view, patching Wiregasm to take single frames was ruled out: reopening the growing capture is fast enough
(50,000 frames in 0.33 to 0.45 s, tested), and a patch would mean hosting our own build.

## 5. What the user sees

### 5.1 Before the capture (sketches 1 to 4 and 9)

- **Show the frames:** "On this page" (default), "In a file", "In Wireshark". The last two show today's download link
  and command. Channel and length are shared by all three.
- **On this page** shows the analyzer box: not loaded, loading, failed or loaded. **Start capture** appears only when
  it is loaded.
- **Loading** shows the downloaded and total size, and **Cancel**. Before downloading, the page checks that the browser
  has WebAssembly, workers and gzip decompression, so an old browser does not fetch 22 MB for nothing *(my call)*.
- The analyzer stays loaded while the user moves between pages of the UI. After a reload the button is pressed again;
  the browser normally has the files cached.

### 5.2 When loading fails (sketches 3, 7 and 10)

The error takes the place of the load button. The form, the keys and the rest of the UI stay usable.

| What happened | Title | Buttons |
| --- | --- | --- |
| No answer, HTTP error, no data for 15 s | The packet analyzer could not be loaded | Try again, Save to a file instead |
| A file's checksum differs | The packet analyzer was refused | Try again, Save to a file instead |
| The browser lacks a feature, or it does not start | This browser cannot run the packet analyzer | Save to a file instead |

- Every one says that no capture has started. **Details** holds the file and the technical reason.
- "Save to a file instead" switches to "In a file" and keeps channel and length. It does not start the capture.

### 5.3 Keys (sketches 1 and 8)

- Two lists, **Thread network keys** and **Zigbee network keys**, each with its own add button.
- The board's own Thread network is always first and cannot be removed. Its key is read from the board when the
  analyzer loads and again when a capture starts. If it cannot be read, its row says so and the capture may still
  start *(my call)*.
- A Thread key is 32 hex digits, with or without colons. A Zigbee key is the same, or a list of 16 numbers from 0 to
  255 as in the Zigbee2MQTT configuration. A key that is already in the list is refused *(my call)*.
- Lists show the name and the last four digits, never the whole key. Without a name, the row reads "Thread key" or
  "Zigbee key" *(my call)*.
- **Remember this key in this browser** is off. When it is on, the key is stored unencrypted in the browser's local
  storage; the dialog says so under the checkbox *(my call: the sentence is not in the sketch)*. Other keys are gone
  after a reload.
- Keys can change during a capture. The analyzer restarts with the new keys and decodes all frames again; the capture
  goes on.

### 5.4 During the capture (sketches 5 and 11 to 15)

- **Status:** channel, time left, frames, dropped, **Save .pcap** (what has arrived so far) and **Stop capture**.
- **List:** number, time, source, destination, protocol, RSSI, info. It follows new frames until the user scrolls up or
  presses **Pause list**; the capture goes on. It draws only the rows in view.
- **Filter box:** Wireshark's display filter language. An invalid filter shows Wireshark's reason, and the list keeps
  the last valid one.
- **Quick filters:** "Hide acks" and "Hide beacons" are on at first. "Thread control", "CoAP", "DNS" and "Not decrypted"
  are off. A frame is shown when it matches the typed filter, and at least one of the switched-on kinds (if any), and
  none of the hidden ones.
- **One frame:** its fields as a tree, and its bytes. Wireshark gives several byte views of one frame, and each gets a
  tab, in its order: Raw, then for example Decrypted, Decompressed and Reassembled. The sketch shows only the first
  two, but the IPv6, UDP and CoAP fields live in the later ones *(my call)*. Selecting a field opens its view and marks
  its bytes *(my call)*. The selected frame stays selected when new frames arrive.
- **Not decrypted:** a line gives the count, with "Show them" and "Keys". It names two causes, because some frames
  stay unread even with the right key, as long as their sender is not known yet (4 of 826 in the spike).
- **Rolling window** (sketches 7 and 15; decided by the user): the page keeps the newest frames and lets the oldest go,
  so a capture runs for its whole length. It keeps at least the newest 20,000 *(my call, reasons in section 6.6)*.
    - Once frames have left, a line says how many, and that "In a file" keeps all of them.
    - "Frames" in the status counts everything received. The count beside the filter is about the frames on the page.
    - **Save .pcap** saves what the page still holds.
    - A frame keeps its number and its time for the whole capture, whatever has left before it.
    - A selected frame that leaves stays open, with "This frame has left the page", until another one is selected
      *(my call)*. A list that is paused or scrolled up stays where it is until its frames leave, then shows the oldest
      ones left.

**On a phone** (below 700 px, the width the UI already uses) nothing is missing, it is only arranged differently:

- The list shows two lines per frame. All quick filters sit in a row that scrolls sideways.
- **More** opens a sheet from the bottom with the counts (frames, dropped, not decrypted), Pause list, Save .pcap and
  Keys. Stop stays in view above the list.
- A frame opens on a screen of its own with the tabs **Fields** and **Bytes**, and Previous and Next at the bottom,
  which follow the filtered list. A selected field has a **Bytes** button, which opens the Bytes tab in the right byte
  view with the field's bytes marked and its name above them. Bytes come 8 to a row, so nothing scrolls sideways.
- "All frames" and the browser's Back button return to the list, at the place it was left. Only leaving the list asks
  about the capture (section 5.7).

### 5.5 How a capture ends

| Cause | What the page shows |
| --- | --- |
| Time is up, or Stop | "Ended": frames and length; Thread is reconnecting |
| Radio fault (`sniffer.ended_by_fault`) | "Ended early": a radio fault ended it |
| Connection lost | "Ended early": the connection broke |

The frames stay on the page, with **Save .pcap** and **New capture** (sketch 16 on a phone). If older frames have left,
the line also says how many are still here.

### 5.6 The analyzer stops during a capture (sketches 6 and 17)

The capture goes on and the page keeps the frames. The list stays as it was, and says how many frames are not decoded
yet. **Restart analyzer** decodes everything again; **Save .pcap** always works. An analyzer that has not answered for
30 s counts as stopped *(my call)*. While it is stopped the page keeps up to 50,000 frames, the most that was tested,
before the oldest leave *(my call)*.

### 5.7 Leaving the page

- During a capture, any way out asks first: "Stop the capture?", Stay or Leave and discard. This covers links in the UI,
  the Back button, and closing or reloading the tab (there the browser shows its own text).
- After the capture has ended, it asks only when the frames were not saved *(my call)*.
- Closing the tab ends the capture on the board without a request: the board notices the closed connection.
- **Log out** (PR 93) does not ask. It drops the frames like everything else on the page, and deletes the remembered
  keys from the browser *(my call)*.

### 5.8 A capture started elsewhere

When the board is capturing for somebody else (a file, Wireshark, another browser), the page shows today's running
panel with **Stop capture**, and no frames.

### 5.9 With and without the login (PR 93)

The work starts from master and does not wait for PR 93 *(my call)*. Whichever is merged second adds the login parts:
the Log out rules above, the 401 handling of the capture request, and their tests.

## 6. How it works

### 6.1 Parts

All in `p4/web/src/pages/capture/`; components only render, decisions are in the modules below.

| Module | Job |
| --- | --- |
| `analyzer_files` | Downloads the three files with progress, checks them, names what failed |
| `analyzer_client` | Starts, asks and stops the analyzer in its sealed frame |
| `analyzer_worker` | Runs inside the sealed frame: writes keys and settings, opens the capture, answers |
| `capture_stream` | Reads `/device/sniffer.pcap`, keeps the bytes, counts whole frames |
| `capture_session` | The state of loading, capturing, ending, restarting; what the components show |
| `keys` | Reads and checks keys, stores remembered ones, writes them in Wireshark's format |
| `frame_window` | Decides which frames leave, which old ones are still needed, and turns numbers into the capture's |
| `filters` | Turns the typed filter and the quick filters into one filter |
| `leave_guard` | Asks before leaving |

### 6.2 The analyzer runs sealed off

Wiregasm is third-party code that gets the network keys, on a page whose API can reconfigure the board. Two things
protect against a bad file or a bug in it (both tested in Chromium and Firefox):

- **Pinned files.** The URLs name version 2.1.0, and each file's SHA-256 is in our code. The page downloads a file with
  progress, then checks it through the browser's `integrity` option on a local copy, which works on plain HTTP. No code
  of a file that fails runs.
- **A sealed frame.** The analyzer runs in a worker inside a hidden `<iframe sandbox="allow-scripts">`, whose content
  security policy forbids every connection. It can reach neither the board nor the internet, and only exchanges
  messages with our page. Its policy must allow `unsafe-eval`, because Wiregasm does not start without it; that applies
  inside the frame only.

Further rules:

- CDN requests carry no referrer and no credentials. The CDN still sees the user's public address and, in the `Origin`
  header, the address the UI was opened with (tested), usually a private one such as `http://192.168.1.20`. The guide
  says so. No captured data and no key is ever sent.
- Everything the analyzer returns is rendered as text: frame contents come from whoever transmits nearby.
- Key names typed by the user are not written into Wireshark's files.

### 6.3 From radio to list

1. **Start** reads the board's Thread key, then opens the capture with `fetch`. Closing that request ends the capture.
   Today's `request()` reads whole answers, so `api/client.ts` gets a second call that hands out the body as it
   arrives, with the same error results.
2. The page appends the bytes to its own copy. It is the source for "Save .pcap" and for a restarted analyzer.
3. New bytes go to the analyzer, up to the last whole frame. The analyzer appends them to its file and opens it again.
4. After each opening the page asks for the number of matching frames and the rows in view.

```
when frames arrived since the last opening, and no opening is running:
    wait until max(1 s, 4 x the time the last opening and its questions took) has passed since it began
    send the whole frames that are new; open; ask for the matching count and the visible rows
```

This keeps the analyzer idle most of the time also on slow devices. On the test computer it means once a second at
first, and every few seconds with a full window.

### 6.4 Settings given to Wiregasm

The table was tested. The files are written after the module is loaded and before its `init()`, which is the only time
they are read; hence the restart when keys change. Folder: `/home/web_user/.config/wireshark/`.

| What | Where | Content |
| --- | --- | --- |
| Thread keys | file `ieee802154_keys` | per key `"<hex with colons>","0","Thread hash"` |
| Zigbee keys | file `zigbee_pc_keys` | per key `"<hex with colons>","Normal","<label>"` |
| RSSI column | file `preferences` | `gui.column.format`, with the column `"RSSI","%Cus:wpan-tap.rss"` |
| Teaching frames (section 6.6) | the same `gui.column.format` | the column `"Origin","%Cus:wpan.src64.origin"`, not shown |
| Thread management | preference `coap` / `udp.port`, set after `init()` and applied | `5683,61631` |

- Several keys of both kinds work together, also with a wrong one first.
- Policy of the sealed frame: `default-src 'none'; script-src 'unsafe-inline' blob: 'wasm-unsafe-eval' 'unsafe-eval';
  worker-src blob:; connect-src 'none'`. The page hands the checked files to the frame in a message, and the frame
  starts its worker from a blob URL.
- A capture that ends in half a frame reports the code -12 and still opens; whole frames avoid it.
- Fields name their byte view by its index (`data_source_idx`) in the frame's `data_sources` (read in its source, not
  tried).

### 6.5 Where the code goes

The Capture page moves out of the entry chunk into a third lazy chunk, loaded when the page is opened. The entry chunk
has no room for it. A board that cannot serve the chunk shows the existing "Page not loaded" panel.

Measured: the move alone brings the first screen from 86.5 to 84.9 KB on master, and from 87.2 to 85.4 KB on PR 93. The
UI has one stylesheet, so this page's new CSS still counts for the first screen, and 4.6 KB are free for it (all of
today's CSS is 10.4 KB). If that is not enough, the 90 KB limit is not raised: the chunk then brings its styles along
in its script.

Splitting a dataset into its fields is needed by this page and by Thread › Network: that function moves to `lib/` and
is shared as the styleguide describes.

### 6.6 The rolling window

**The trap.** Most encrypted Thread frames carry only the sender's short address, but decrypting them takes the long
one. Wireshark learns which belongs to which from earlier frames. If those leave, newer frames can no longer be read:
cutting the spike's capture in half made 122 readable frames unreadable (tested). Zigbee frames carry the long address
themselves and are not affected (tested).

**The way out.** Wireshark says for every such frame which earlier one taught it the address (`wpan.src64.origin`). The
page keeps those **teaching frames**, about one per device, in front of the window, and hides them. With them, none of
the 122 was lost. In a hard test (a window of 300 to 500 frames, moved every 100) the frames that ever lost something
fell from 647 to 11 of 1,894; the six of them looked at were the ends of split packets whose beginning had left, which
is unavoidable.

```
after an opening, when the window holds 22,000 frames or more:
    leaving  = the oldest frames, so that 20,000 stay
    teaching = the frames among the leaving and the already hidden ones that any frame names as its origin
    new file = teaching frames in their order, then the frames that stay
    give the analyzer the new file; from now on add only new frames again
```

- Frames leave 2,000 at a time, because the analyzer gets a whole new file each time.
- **Why 20,000:** with a full window every update costs the full opening time, for as long as the capture runs. On a
  busy computer, opening and filtering took about 2.4 s with 50,000 frames and 1.1 s with 20,000. At the 10 frames a
  second of the spike's network, 20,000 frames are half an hour.
- **Hiding:** the page adds "frame number above the count of teaching frames" to every filter, and leaves them out of
  every count. A saved file does contain them, at its start, so it can also be read in Wireshark.
- **Numbers:** the analyzer numbers the frames of its file from 1. The page turns that into the number in the capture,
  in the list, in the frame's title and in references to other frames. In the fields, Wiregasm marks references with the
  type `framenum` (read in its source); in the info text they are the forms "reply in N", "request in N" and
  "Reassembled in #N". A reference to a frame that has left is shown without a link. Times are counted from the first
  frame of the capture.
- A typed filter on `frame.number` uses the analyzer's own numbers. The guide says so.
- A device that was heard only in leaving frames, and not yet with a short address, is forgotten. Its frames stay unread
  until it announces itself again.

## 7. Errors when starting

| Case | Shown |
| --- | --- |
| Channel not empty and not 11 to 26 | Today's message; nothing is sent |
| Border router not running, or a capture already runs | Today's messages |
| The board answers with an error | The board's text, through `errorMessage()`; the form stays |
| No answer from the board | The usual "No answer" text; the form stays |
| Login needed (PR 93) | The same handling as every other request of the UI |

## 8. Behaviour (BDD skeleton)

```
analyzer_files
    loadAnalyzerFiles
        Browser has what the analyzer needs
            - requests the three pinned URLs of version 2.1.0
            - sends no referrer and no credentials
            - reports downloaded and total bytes as data arrives
            - returns the checked files
        Browser lacks WebAssembly, workers or gzip decompression
            - fails as "unsupported"
            - requests nothing
        CDN cannot be reached
            - fails as "unreachable" with the file's URL
        CDN answers with an HTTP error
            - fails as "unreachable" with the status
        No data for 15 s
            - fails as "unreachable" with "No data for 15 s"
            - aborts the other downloads
        A file's checksum differs
            - fails as "refused" with the file's name
        Cancelled
            - aborts all downloads
            - reports no error

analyzer_client
    start
        Analyzer starts
            - resolves with the Wireshark version
        Analyzer does not start
            - fails as "unsupported" with the reason
            - removes the frame
    append
        New whole frames
            - sends only bytes not sent before
            - resolves with the number of frames
    rows
        Valid filter
            - returns the matching count
            - returns only the requested rows
    checkFilter
        Invalid filter
            - returns Wireshark's reason
    frame
        Encrypted frame that could be read
            - returns its fields
            - returns every byte view with its name, raw first
            - tells for each field its view and position
        Frame with one view
            - returns its fields and the raw bytes
    any request
        Analyzer crashes
            - rejects every open request as "stopped" with the reason
        No answer for 30 s
            - rejects as "stopped"
            - removes the frame
        Message from another window
            - is ignored
    stop
        Running
            - removes the frame

capture_stream
    open
        Board accepts
            - reports the frames as they arrive
        Board refuses
            - returns the board's error
        No answer
            - returns a network error
    append
        A frame is split over two pieces
            - counts it once, when it is complete
        The file header is split
            - counts no frame until it is complete
    end of the stream
        Closed by the board
            - reports "ended"
        Broken connection
            - reports "lost" and keeps the frames
    toFile
        During or after a capture
            - returns a pcap file that ends with a whole frame
        Older frames have left
            - holds the teaching frames, then the frames on the page

frame_window
    trim
        Fewer than 22,000 frames
            - lets nothing leave
        22,000 frames
            - lets the oldest leave and keeps the newest 20,000
            - keeps every leaving frame that a frame names as its origin
            - keeps teaching frames of earlier trims that are still named
        Analyzer stopped, 50,000 frames
            - lets the oldest leave
            - keeps the teaching frames known so far
    captureNumber
        Nothing has left
            - is the analyzer's number
        Older frames have left
            - is the same number the frame had before
    translateReferences
        Reference to a frame on the page
            - names its number in the capture
        Reference to a frame that has left
            - names no link

capture_session
    load
        Files load and the analyzer starts
            - state becomes "loaded"
            - starts no capture
        Loading fails
            - state becomes "failed" with the kind
            - sends no capture request to the board
        Pressed again after a failure
            - starts a new download
    startCapture
        Analyzer loaded
            - reads the board's Thread key before the capture request
            - restarts the analyzer when that key has changed
            - state becomes "capturing"
        Board's key cannot be read
            - marks the board's row
            - starts the capture
        Board refuses
            - shows the board's text
            - state goes back to "loaded"
    decode
        Frames arrive
            - opens the capture at most once a second
            - waits 4 times the last opening time when that is longer
            - keeps the selected frame
        Window is full
            - gives the analyzer the new file
            - capture goes on
            - reports how many frames have left
        Selected frame leaves
            - keeps its fields and bytes open
            - says that it has left the page
    analyzer stops
        During a capture
            - capture goes on
            - keeps the rows shown
            - reports how many frames are not decoded
    restartAnalyzer
        After it stopped
            - gives it all frames from the start
    changeKeys
        During a capture
            - restarts the analyzer with the new keys
            - does not touch the capture request
        Analyzer not loaded
            - only changes the list
    stopCapture
        Capturing
            - asks the board to stop
            - keeps the frames
    end
        Board reports a radio fault
            - reason is "radio fault"
        Connection lost
            - reason is "connection"

keys
    parseThreadKey
        32 hex digits, with or without colons
            - returns the key
        Wrong length
            - says how many digits it has and needs
        Other characters
            - says that only hex digits are allowed
    parseZigbeeKey
        32 hex digits, with or without colons
            - returns the key
        16 numbers from 0 to 255, with or without brackets
            - returns the key
        Wrong count, or a number over 255
            - says what is wrong
    addKey
        Key already in the list
            - is refused
        Remember is on
            - stores it in the browser
        Remember is off
            - stores nothing
    removeKey
        Remembered key
            - deletes it from the browser's storage
    readRemembered
        Storage missing or unreadable
            - returns no keys
    keyFiles
        Several keys of both kinds
            - writes one row per key into the file of its kind
            - does not contain the names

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
            - hides them, whatever else is chosen

leave_guard
    leaving
        Link in the UI, or Back, during a capture
            - asks, and stays on the page until answered
        Back from one frame on a phone
            - returns to the list
            - does not ask
        Leave and discard
            - closes the capture request
            - goes to the chosen page
        Stay
            - changes nothing
        Closing or reloading the tab during a capture
            - the browser asks
        Capture ended, frames not saved
            - asks
        Capture ended, frames saved, or no frames
            - does not ask
        Log out during a capture (with PR 93)
            - does not ask
            - deletes the remembered keys

api/client
    requestStream
        Board accepts
            - hands out the body as it arrives
        Board answers with an error
            - returns the same result as request()
        Board does not answer
            - returns the same result as request()
        Session has ended (with PR 93)
            - shows the login like request()

capture_page
    render
        Opened
            - requests nothing from the CDN
            - shows "Load packet analyzer" and no "Start capture"
        "In a file" or "In Wireshark"
            - shows today's link or command
            - shows no analyzer box
        Loading failed
            - shows the message for its kind
            - keeps form, keys and menu usable
        "Save to a file instead"
            - switches to "In a file" with the same channel and length
            - starts no capture
        Capture started elsewhere
            - shows the running panel without a frame list
        Field selected
            - opens its byte view
            - marks its bytes
        Older frames have left
            - says how many
            - counts only the frames on the page beside the filter
        Phone width
            - offers every quick filter
            - offers Save .pcap, Keys and Pause list under "More"
            - opens a frame on its own screen, with "Fields" first
        "Bytes" of a selected field, on a phone
            - opens the Bytes tab in the field's byte view
            - marks its bytes and names the field
        "All frames", on a phone
            - shows the list where it was left
        Invalid filter
            - shows the reason
            - keeps the rows of the last valid filter
```

## 9. Tests, docs and house rules

- **Unit tests** (Vitest) come from section 8, with a fake analyzer and a fake CDN.
- **End-to-end tests** (Playwright) use the real analyzer. `@goodtools/wiregasm` 2.1.0 becomes a development
  dependency (44 MB to download, 100 MB unpacked; its files are byte for byte those of the CDN), and the tests answer
  the CDN's URLs from it. One test compares our pinned checksums with that package. The flows: load and capture, CDN
  blocked, wrong checksum, Thread and Zigbee keys, crash and restart, leaving, phone size, and a rolling window with
  small numbers in which encrypted Thread frames stay readable.
- **Test captures**, the first step of the plan, because the filters and the end-to-end tests need them:
    - Zigbee: a small one made by a script in `tools/`, as in the spike.
    - Thread: recorded from a network formed only for this on channel 26, with a key made for it. Three of the bench
      boards do it without flashing: two talk, one captures, then all return to their network. It must hold acks,
      beacons, MLE, pings, CoAP on port 61631, DNS and a fragmented packet. "Not decrypted" is tested by leaving the
      key out.
    - No key or traffic of a real network goes into the repository.
- **On the board**, once, after review (besides that recording): a live Thread capture, the network's return after each
  way of ending, a tab closed during a capture, one real phone, and Safari if there is a device for it.
- **Docs:** `docs/sniffer.md` (the new way first, the internet need, keys), `docs/web-ui.md`, new screenshots, and
  `NOTICE` and the About page name Wiregasm, its licence and where it is loaded from.
- **`STYLEGUIDE.md`:** three lazy chunks instead of two (also in `check_size.mjs`). The dependency rule allows MIT,
  ISC, BSD, Apache-2.0 and OFL; it gets one exception for Wiregasm (GPL-2.0-or-later, compatible with this project's
  AGPL-3.0-or-later): loaded by the browser at run time and used in tests, never bundled into the firmware.

## 10. What was tested, what was not

Tested in the spike, on plain HTTP:

- Chromium and Firefox load it from the CDN, ready 1 to 2 s after pressing the button on a fast connection.
- 1,894 frames of a real Thread network decode exactly as in desktop Wireshark.
- 2,000 generated Zigbee frames decode; no real Zigbee traffic was tried.
- A live capture from a board, reopened every second for 35 s; 150 reopenings without memory growth.
- Download progress, checksum refusal, and the sealed frame with no way to the board or the internet.

- The rolling window: teaching frames in front of a cut capture, hidden by a filter, and the origin column, in Wiregasm
  in Chromium; the repeated trimming in desktop Wireshark.

Not tested: Safari, phones, slow computers, more than 50,000 frames, holding the Back button, translating references.
Wiregasm warns that its stack is small and that some frames may crash it; none did.

## 11. Left to the builder

- The exact filter behind each quick filter, checked against the test captures. "Not decrypted" must cover Thread data
  frames, Thread's MLE messages and Zigbee.
- Row heights, breakpoints and how the panes share a wide screen, close to the sketches.
- The message format between page and analyzer, and how the worker's source gets into the chunk. The spike's code is
  throwaway and not kept; section 6.4 has what it found out.
- How Back is held, as long as section 5.7 is met.
