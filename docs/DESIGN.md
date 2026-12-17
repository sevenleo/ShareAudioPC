# ShareAudioPC Current GUI Design Contract

Create a modern, elegant, desktop-first concept design for **ShareAudioPC**, a native Windows/Linux LAN audio sharing application. This is an operational tool, not a marketing website. The first viewport must be the usable application workspace.

The visual design must make audio transmission and reception understandable at a glance: who is sending, who is receiving, whether each side is active, which device is used, and whether there is an error. The app must feel calm, reliable, technical, and quick to operate during repeated use.

## Product Context

ShareAudioPC can run two independent local-network audio sessions at the same time:

- **Sharing / Transmitter:** captures local audio and sends it to one or more clients over the LAN.
- **Receiver:** connects to another transmitter and plays its received audio locally.

Both functions may be active simultaneously. This is not a relay application and no echo cancellation exists. The design should make the independent states of Sharing and Receiver visually unambiguous.

The default TCP port is **33777**. The application uses English labels and controls.

## Single-Mode Tabbed Workspace

The GUI is one resizable desktop workspace with no presentation modes and no mode-switching control. Every tab shares the same global **Connection Status** strip, tab bar, and persistent footer. The initial tab is **Home**. The tab bar contains **Home**, **Server**, **Client**, and **Extra**.

The window defaults to `1100x760`, has a minimum size of `1000x640`, and remains resizable. The layout must remain readable at laptop resolutions such as `1366x768` and at `1920x1080`.

The global window structure is:

1. **Connection Status** strip with `State`, `Local IP`, `Port`, `Receiver`, and inline `Msg`.
2. Tab bar containing **Home**, **Server**, **Client**, and **Extra**.
3. Persistent footer with application version, theme control, **Minimize to tray**, and `Help`.

The status captions and values are paired immediately beside each other with consistent spacing. The `Msg` value is shown only when `last_error` exists; it must not compress the other status fields or replace the session state. The status strip and footer remain visible on every tab.

**Home** is the initial tab and contains exactly two grouped independent toggle controls:

- **Server (Transmitter)** with `Start`, changing to `Stop` while active.
- **Client (Receiver)** with `Connect`, changing to `Disconnect` while connecting or listening.

Both action buttons remain available at the same time, including when both sessions are active. Starting or stopping one service must not hide, disable, or replace the other service's control.

**Server** is the transmitter configuration tab. **Client** is the receiver configuration tab. **Extra** is one scrollable page with exactly three visual groups:

- **General:** application name, version, default port, plus `Network & Hardware` and `Diagnostics & Help` subsections.
- **Client:** complex receiver settings including `Audio Speaker`, device lists, and detected `Stream Mode`, showing `-` before metadata is available.
- **Server:** complex transmitter settings including `AudioMode`, `Audio Device`, connected `Clients`, current system-volume percentage, informational disabled volume slider, and Windows-only `Follow system volume` and `Mute local audio`.

The `AudioMode` selector has exactly `Balanced (Recommended)`, `Fast (Low Latency)`, and `Efficient (Low Data)`. The `Network & Hardware` subsection provides local IPs, refresh and copy actions, recent hosts, capture sources, playback outputs, and device refresh. The `Diagnostics & Help` subsection provides live metrics, the event log, diagnostics copy, and help. Each value has one authoritative form label; no duplicate summary labels may be added over `AudioMode`, `Audio Device`, or `Audio Speaker`.

Controls must be disabled only according to the session they affect:

- While Sharing is active, disable AudioMode and capture device controls; `Follow system volume` and `Mute local audio` remain usable, and Receiver controls remain usable.
- While Receiver is connecting or listening, disable the transmitter host field and playback device selector; Sharing controls remain usable.
- Start/Stop and Connect/Disconnect remain independent toggle actions.

## Expected Screens, Buttons, And Options

The following inventory is the minimum functional surface expected in the design. Visual concepts may improve grouping and hierarchy, but must not remove or invent these controls.

| Area or screen | Required controls and information |
| --- | --- |
| Connection Status | State, Local IP, Port, Receiver, Msg |
| Server (Transmitter) | `Start` / `Stop`, Windows-only `Follow system volume` and `Mute local audio`, `AudioMode`, `Audio Device`, `Clients`, current system volume |
| Client (Receiver) | `Connect` / `Disconnect`, `Transmitter IP`, `Audio Speaker`, `Stream Mode` |
| Network & Hardware | Local IP list, `Refresh`, `Copy Selected IP`, recent hosts, capture source list, playback output list, `Refresh Devices List` |
| Diagnostics & Help | Bytes Sent, Packets Produced, Packets Dropped, Bytes Received, Bytes Played, Jitter Buffer Bytes, Playback Underruns, event log, `Copy Diagnostics to Clipboard`, `Help Guide` |
| General | Application name, version, and default port |
| Home | Grouped Server `Start` / `Stop` and Client `Connect` / `Disconnect` controls |
| Server | Transmitter configuration and controls |
| Client | Receiver configuration and controls |
| Extra | One scrollable page with General, Client, and Server visual groups; Network & Hardware and Diagnostics & Help are subsections of General |
| Footer | `Minimize to tray`, application version, `Dark Theme` / `Light Theme`, and `Help` |
| System tray | `Show Window` / `Hide Window`, checkable `Minimize to tray`, `Exit` |

The design must include visual states for every toggle action:

- `Start` and `Connect` when idle;
- `Stop` and `Disconnect` when active;
- connecting state for Receiver;
- disabled device and AudioMode controls while their session is active;
- system tray hidden state and restored window state;
- unavailable device, invalid configuration, refused connection, timeout, and self-connection error.

## GUI State Labels

The overall status value uses these stable English labels:

- `Idle`: neither service is active;
- `Sharing`: transmitter active and Receiver idle;
- `Connecting`: Receiver is attempting to connect and Sharing is idle;
- `Listening`: Receiver is connected and playing while Sharing is idle;
- `Sharing + Connecting`: Sharing active while Receiver is connecting;
- `Sharing + Listening`: both Sharing and Receiver active.

Sharing and Receiver have independent action-button states so a combined state never becomes one ambiguous session. The overall state text is informational; the green Play actions and red Stop actions are the authoritative interaction points.

## Required Screens And States

Design the following as one coherent desktop application:

1. **Home tab**
   - Initial tab with exactly two grouped independent toggle controls: Server Start / Stop and Client Connect / Disconnect.
   - Both controls remain usable simultaneously, including while both sessions are active.

2. **Server tab**
   - Transmitter configuration and controls.
   - AudioMode, capture device, connected clients, system-volume controls, and diagnostics-related transmitter values.

3. **Client tab**
   - Receiver configuration and controls.
   - Transmitter host, playback device, detected stream mode, and receiver actions.

4. **Extra tab**
   - One scrollable page with exactly three visual groups: General, Client, and Server.
   - Put all configuration, device, mode, network, diagnostics, and help controls in these groups; do not duplicate the Home actions.
   - Show that device and AudioMode controls become unavailable only for the active session they affect, while the other independent session remains controllable.

5. **Network & Hardware subsection**
   - Local IP address list with refresh and copy-selected-IP actions.
   - Recent transmitter hosts; selecting one should make it easy to reuse in the Receiver host field.
   - Capture source list and playback output list.
   - Refresh devices action.
   - Present device lists for scanning, not as decorative cards.

6. **Diagnostics & Help subsection**
   - Live transmission and reception metrics:
     - bytes sent and received;
     - packets produced and dropped;
     - bytes played;
     - jitter-buffer depth;
     - playback underruns.
   - Read-only event log with readable severity treatment.
   - Copy diagnostics action.
   - Help action.
   - When System VolumeMode is enabled, diagnostics must accommodate:
     - VolumeMode: full or system;
     - current applied system-volume gain;
     - tracking state: active, fallback, unsupported, or disabled.

7. **System tray**
   - A persistent tray icon whose tooltip includes the current session state.
   - Tray menu with:
     - Show Window / Hide Window;
     - checkable Minimize to tray;
     - Exit.
   - When tray mode is enabled, minimizing or closing the window hides it without stopping active audio sessions.
   - Single-clicking or double-clicking the tray icon restores the window.

8. **Startup and error states**
   - App may start hidden in the tray.
   - Show clear states for idle, sharing, connecting, listening, sharing + connecting, and sharing + listening.
   - Design clear but non-alarming inline error treatment for connection failures, unavailable audio devices, and configuration issues.
   - Include empty states for no recent hosts, no detected devices, and no active session.

## Functional Rules The Design Must Respect

- Sharing and Receiver can run simultaneously and stop independently.
- Receiver cannot connect to the same computer.
- The app auto-detects the sender AudioMode.
- Efficient uses Opus; Balanced and Fast use PCM. Do not imply that Efficient is “highest sound quality.”
- Windows-only **Follow system volume** applies the selected output endpoint master volume to audio sent by Sharing. It is a runtime option and must be easy to notice without becoming the primary action.
- Windows-only **Mute local audio** mutes the captured output endpoint while remote transmission continues. It remains available during Sharing and must be presented as an endpoint-wide privacy control, not as echo prevention. It is mutually exclusive with **Follow system volume**; selecting either control clears the other.
- On Linux, this system-volume option is unavailable.
- Tray mode is runtime-only. It does not edit the portable configuration file.
- The app supports portable startup configuration and may automatically start Sharing, Receiver, or both. The configuration editor itself is not currently part of the product and must not be invented as a required screen.
- Do not introduce account systems, cloud sync, playlists, recording, chat, user profiles, payments, social features, or relay-server controls.

## Visual And Interaction Direction

- Design for desktop Windows first, while remaining credible on Linux.
- Prefer a dense, quiet operational layout over a dashboard full of floating cards.
- Use a restrained neutral foundation with semantic accents:
  - green for both idle primary Play actions (`Start` and `Connect`);
  - blue or cyan for secondary commands, focus, addresses, and connectivity information;
  - red for active Stop actions (`Stop` and `Disconnect`) and important failures;
  - amber only for warnings/fallback states.
- Avoid a screen dominated by dark blue, purple gradients, oversized typography, decorative glow, or marketing-style hero composition.
- Use real hierarchy: the session state and start/stop/connect/disconnect actions are primary; device selection, mode selection, metrics, and logs are secondary.
- Use familiar icons for refresh, copy, device selection, diagnostics, help, tray, and close/exit actions. Include tooltips for icon-only controls.
- `Start`/`Stop` and `Connect`/`Disconnect` must share the same enlarged fixed width, begin at the same horizontal coordinate, and never truncate their text or shift when state changes.
- Use clear toggle/checkbox semantics for binary options, menus/selectors for option sets, and buttons only for commands.
- Keep corners modest, around 4–8 px. Do not nest cards inside cards.
- Use the resizable `1100x760` window with a `1000x640` minimum. The design must remain usable at typical 1366x768 laptop resolution and at 1920x1080.
- Ensure visible keyboard focus, readable contrast, and text that never truncates essential status or control names.

## Requested Deliverables

Produce a conceptual design package containing:

1. A primary Home tab screen.
2. A Server tab screen.
3. A Client tab screen.
4. An Extra tab screen with General, Client, and Server groups.
5. Network & Hardware and Diagnostics & Help subsection states.
6. A tray-menu / hidden-to-tray state.
7. Key state variations for idle, sharing, connecting, listening, sharing + listening, and connection error.
8. A component inventory for status indicators, session controls, AudioMode selector, device selectors, metric rows, log rows, checkboxes, and tray controls.
9. Color, typography, spacing, iconography, hover, disabled, selected, warning, error, and active-state guidance.

Keep all visible application text in English. Use the exact product name **ShareAudioPC** in the window title and primary brand treatment.
