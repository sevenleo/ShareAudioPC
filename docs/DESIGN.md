# ShareAudioPC GUI Design

The workspace uses six tabs: Home, Server, Client, Settings, Profiles, and Logs. Home includes synchronized transmitter IP and session actions; Settings contains network and device information; Profiles manages portable startup configuration; Logs contains metrics and diagnostics. Server and Client use centered controls.

Create a modern, elegant, desktop-first concept design for **ShareAudioPC**, a native Windows/Linux LAN audio sharing application. This is an operational tool, not a marketing website. The first viewport must be the usable application workspace.

The visual design must make audio transmission and reception understandable at a glance: who is sending, who is receiving, whether each side is active, which device is used, and whether there is an error. The app must feel calm, reliable, technical, and quick to operate during repeated use.

## Product Context

ShareAudioPC can run two independent local-network audio sessions at the same time:

- **Sharing / Transmitter:** captures local audio and sends it to one or more clients over the LAN.
- **Receiver:** connects to another transmitter and plays its received audio locally.

Both functions may be active simultaneously. This is not a relay application and no echo cancellation exists. The design should make the independent states of Sharing and Receiver visually unambiguous.

The default TCP and UDP port is **33777**. The application uses English labels and controls.

## Single-Mode Tabbed Workspace

The GUI is one resizable desktop workspace with no presentation modes and no mode-switching control. Every tab shares the same global **Connection Status** strip, tab bar, and persistent footer. The initial tab is **Home**. The tab bar contains **Home**, **Server**, **Client**, **Settings**, and **Logs**.

The window defaults to `1100x760`, has a minimum size of `1000x640`, and remains resizable. The layout must remain readable at laptop resolutions such as `1366x768` and at `1920x1080`.

The global window structure is:

1. **Connection Status** strip with `State`, `Local IP`, `Port`, `Receiver`, and inline `Msg`.
2. Tab bar containing **Home**, **Server**, **Client**, **Settings**, and **Logs**.
3. Persistent footer with application version, theme control, **Minimize to tray**, `Close`, and `Help`.

The status captions and values are paired immediately beside each other with consistent spacing. The `Msg` caption and value are shown only when `last_error` exists; it must not compress the other status fields or replace the session state. The status strip and footer remain visible on every tab.

**Home** is the initial tab and contains exactly two grouped independent toggle controls:

- **Server (Transmitter)** with `Start`, changing to `Stop` while active.
- **Client (Receiver)** with `Connect`, changing to `Disconnect` while connecting or listening.

Both action buttons remain available at the same time, including when both sessions are active. Starting or stopping one service must not hide, disable, or replace the other service's control.

**Server** contains AudioMode, capture device, connected clients, current system volume, Windows volume options, Start/Stop and Share. Share is enabled during transmission and offers Copy URL or Show QR Code after a local IP is selected. **Client** contains the synchronized transmitter IP, recent hosts, playback device, detected stream mode, and Connect/Disconnect. **Settings** is a scrollable page with General, Network, and Devices groups. **Logs** contains session statistics, the system event log, Copy Diagnostics, and Help Guide.

The `AudioMode` selector has exactly `Balanced`, `Fast (Recommended)`, and `Efficient (Low Data)`. Settings provides local IPs, refresh and copy actions, capture sources, playback outputs, and device refresh. Client provides recent hosts. Logs provides live metrics, the event log, diagnostics copy, and help. Each value has one authoritative form label; no duplicate summary labels may be added over `AudioMode`, `Audio Device`, or `Audio Speaker`.

Controls must be disabled only according to the session they affect:

- While Sharing is active, AudioMode remains selectable and capture device selection is disabled; `Follow system volume`, `Mute local audio`, and Receiver controls remain usable.
- While Receiver is connecting or listening, disable the transmitter host field and playback device selector; Sharing controls remain usable.
- Start/Stop and Connect/Disconnect remain independent toggle actions.

## Expected Screens, Buttons, And Options

The following inventory is the minimum functional surface expected in the design. Visual concepts may improve grouping and hierarchy, but must not remove or invent these controls.

| Area or screen | Required controls and information |
| --- | --- |
| Connection Status | State, Local IP, Port, Receiver, Msg |
| Server (Transmitter) | `Start` / `Stop`, Windows-only `Follow system volume` and `Mute local audio`, `AudioMode`, `Audio Device`, `Clients`, current system volume |
| Client (Receiver) | `Connect` / `Disconnect`, `Transmitter IP`, `Audio Speaker`, `Stream Mode` |
| Network & Hardware | Local IP list, `Refresh`, `Copy Selected IP`, capture source list, playback output list, `Refresh Devices List` |
| Diagnostics & Help | Bytes Sent, Packets Produced, Packets Dropped, Bytes Received, Bytes Played, Jitter Buffer Bytes, Playback Underruns, event log, `Copy Diagnostics to Clipboard`, `Help Guide` |
| General | Application name, version, and default port |
| Home | Grouped Server `Start` / `Stop` and Client `Connect` / `Disconnect` controls |
| Server | Transmitter configuration and controls; active-session URL copy and QR Code |
| Client | Receiver configuration and controls |
| Settings | Scrollable General, Network, and Devices groups |
| Logs | Session statistics, system event log, diagnostics copy, and help |
| Footer | Application version, `Dark Theme` / `Light Theme`, `Minimize to tray`, `Close`, and `Help` |
| System tray | `Show Window` / `Hide Window`, checkable `Minimize to tray`, `Exit` |

The design must include visual states for every toggle action:

- `Start` and `Connect` when idle;
- `Stop` and `Disconnect` when active;
- connecting state for Receiver;
- disabled device controls while their session is active, with AudioMode available while sharing;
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
   - AudioMode, capture device, connected clients, system-volume controls, and active sharing URL/QR Code.

3. **Client tab**
   - Receiver configuration and controls.
   - Transmitter host, playback device, detected stream mode, and receiver actions.

4. **Settings tab**
   - Scrollable General, Network, and Devices groups.
   - Show application details, local IPs, capture sources and playback outputs.

5. **Network and Devices groups in Settings**
   - Local IP address list with refresh and copy-selected-IP actions.
   - Recent transmitter hosts are selected in Client and update the synchronized host field.
   - Capture source list and playback output list.
   - Refresh devices action.
   - Present device lists for scanning, not as decorative cards.

6. **Logs tab**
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
   - The footer `Close` button confirms whether to close the application completely, minimize to the system tray while keeping audio sessions active, or cancel. The first two choices are independent of the tray-mode setting; tray minimization requires an available system tray.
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
- Tray mode changes apply at runtime. The Profiles tab can save them into the portable configuration.
- The app supports portable startup configuration and may automatically start Sharing, Receiver, or both. Profiles can save, import, and export this configuration.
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
4. A Settings tab with General, Network, and Devices groups.
5. A Logs tab with session metrics and system event log.
6. A tray-menu / hidden-to-tray state.
7. Key state variations for idle, sharing, connecting, listening, sharing + listening, and connection error.
8. A component inventory for status indicators, session controls, AudioMode selector, device selectors, metric rows, log rows, checkboxes, and tray controls.
9. Color, typography, spacing, iconography, hover, disabled, selected, warning, error, and active-state guidance.

Keep all visible application text in English. Use the exact product name **ShareAudioPC** in the window title and primary brand treatment.
