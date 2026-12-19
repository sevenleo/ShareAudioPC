# ShareAudioPC Pending Plan

This checklist contains only remaining project work. Completed implementation history is tracked in `docs/CHANGELOG.md`, and current behavior is documented in `docs/README.md`.

## Linux Verification

- [ ] Add or restore Linux CMake presets.
- [ ] Confirm Linux configure step passes with Linux presets or documented manual CMake flags.
- [ ] Confirm Linux build passes.
- [ ] Confirm Linux automated tests pass.
- [ ] Produce a Linux executable artifact.
- [ ] Verify Linux capture on a PipeWire-based desktop.
- [ ] Verify Linux capture on a PulseAudio-based desktop if available.
- [ ] Verify Linux playback with a generated test tone.
- [ ] Verify Linux playback with received network PCM.
- [ ] Prefer PulseAudio/PipeWire monitor sources automatically when available.
- [ ] Implement Linux System VolumeMode tracking for the selected monitor/output source.

## Manual Windows/Linux Streaming Tests

- [ ] Verify Windows transmitter to Windows receiver.
- [ ] Verify Windows transmitter to Linux receiver.
- [ ] Verify Linux transmitter to Windows receiver.
- [ ] Verify Linux transmitter to Linux receiver.
- [ ] Verify Balanced Mode over wired LAN.
- [ ] Verify Balanced Mode over Wi-Fi.
- [ ] Verify Fast AudioMode over wired LAN.
- [ ] Verify Fast AudioMode over Wi-Fi.
- [ ] Verify Efficient AudioMode over wired LAN.
- [ ] Verify Efficient AudioMode over Wi-Fi.
- [ ] Verify Efficient AudioMode Windows to Windows.
- [ ] Verify Efficient AudioMode Linux to Linux.
- [ ] Verify Efficient AudioMode Windows to Linux.
- [ ] Verify Efficient AudioMode Linux to Windows.
- [ ] Verify multiple receiver clients.
- [ ] Verify Windows playback with a generated test tone.

## Android/Web Compatibility Tests

- [ ] Test Windows transmitter to Android receiver.
- [ ] Test Android transmitter to Windows receiver.
- [ ] Test Linux transmitter to Android/Web receiver where applicable.
- [ ] Test Android/Web transmitter to Linux receiver where applicable.
- [ ] Test browser playback through `http://<IP>:33777/` with Fast AudioMode for at least 2 minutes.
- [ ] Test browser playback through `http://<IP>:33777/` with Balanced AudioMode for at least 2 minutes.
- [ ] Test browser playback through `http://<IP>:33777/` with Efficient AudioMode and confirm the unsupported-mode message is shown.
- [ ] Test `/info` metadata from a browser or HTTP client during an active stream.
- [ ] Test `/stream` playback/consumption during an active stream.
- [ ] Test one browser receiver and one native receiver connected to the same transmitter at the same time.

## GUI And CLI Manual Tests

- [ ] Run manual GUI-to-CLI streaming test.
- [ ] Run manual CLI-to-GUI streaming test.
- [ ] Run manual GUI-to-GUI streaming test.
- [ ] Verify GUI default capture device selection on a clean Windows profile.
- [ ] Verify GUI default playback device selection on a clean Windows profile.
- [ ] Verify CLI `shareaudio.cfg` zero-argument server autostart in a release folder.
- [ ] Verify CLI `shareaudio.cfg` zero-argument client autostart in a release folder.
- [ ] Verify the six-tab workspace, including Profiles, at its `1100x760` target and `1000x640` minimum, maximized, and on `1366x768` and `1920x1080` displays in both themes.
- [ ] Verify Home contains exactly the independent Server and Client Start/Stop/Connect/Disconnect controls, while the global status strip and footer remain visible on every tab.
- [ ] Verify Server and Client configuration tabs preserve independent session controls and Settings contains General, Network, and Devices groups.
- [ ] Verify Logs displays live statistics, event log, and diagnostics actions; verify Server Share copies the correct URL and renders a readable QR Code.
- [ ] Verify Profiles saves the current settings, imports a valid profile without starting sessions, rejects invalid values, and exports a separate `.cfg` file.
- [ ] Verify `State`, `Local IP`, `Port`, `Receiver`, and `Msg` values remain immediately beside their captions at normal and maximized widths.
- [ ] Verify `AudioMode`, `Audio Device`, and `Audio Speaker` each have exactly one visible label with no overlap in light and dark themes.
- [ ] Verify `Start` and `Connect` begin at the same horizontal coordinate, have the same enlarged width, show the green Play icon/state, and never truncate.
- [ ] Verify `Stop` and `Disconnect` preserve the same width/alignment, show the red Stop icon/state, and never truncate.
- [ ] Verify the receiver row keeps the Connect/Disconnect action before the flexible transmitter IP field and that the IP field absorbs remaining width.
- [ ] Verify GUI state text for Idle, Sharing, Connecting, Listening, Sharing + Connecting, and Sharing + Listening; verify errors appear independently in `Msg`.
- [ ] Verify keyboard focus, hover, pressed, disabled, and error treatment in both themes.
- [ ] Verify `THEME=light|dark` startup, runtime theme toggling, and light/dark focus, hover, disabled, error, Sharing, and Receiver states.
- [ ] Verify Windows GUI `Follow system volume` remains available in Server while sharing.
- [ ] Verify toggling `Follow system volume` on and off during active Windows sharing without interrupting connected receivers.
- [ ] Verify Full VolumeMode ignores Windows master-volume and mute changes.
- [ ] Verify System VolumeMode follows Windows master volume at maximum, intermediate, zero, and mute settings.
- [ ] Verify System VolumeMode with Fast, Balanced, and Efficient AudioModes.
- [ ] Verify System VolumeMode with the default loopback endpoint and an explicitly selected endpoint.
- [ ] Verify System VolumeMode rebinds after changing the default Windows output endpoint.
- [ ] Verify adjusted volume through desktop, mobile, and browser receivers.

## Reliability And Long-Running Behavior

- [ ] Verify Windows `Mute local audio` during active sharing, remote playback, Follow system volume compatibility, external unmute, stop/exit/reroute restoration, and `AUTOSTART=true` configuration.
- [ ] Validate or intentionally ignore non-zero `SAL1` reserved byte with an explicit protocol decision and test coverage.
- [ ] Verify stable transmission for at least 10 minutes.
- [ ] Verify a long-running session of at least 1 hour.
- [ ] Verify receiver disconnect during playback.
- [ ] Verify transmitter shutdown while receiver is connected.
- [ ] Verify network drop during streaming.
- [ ] Verify receiver keeps reconnecting while the transmitter is offline.
- [ ] Verify receiver resumes playback when the transmitter returns.
- [ ] Verify audio device disconnect during capture.
- [ ] Verify audio device disconnect during playback.
- [ ] Verify capture recovers cleanly after stop/start.
- [ ] Verify capture works with common Windows output devices.
- [ ] Verify capture works when system audio is silent.
- [ ] Verify playback with received network PCM.
- [ ] Add integration test for rejected local self-connection.

## Performance And Latency

- [ ] Verify the effect of enabled `TCP_NODELAY` on physical LAN latency.
- [ ] Measure the effect of bounded TCP queues and mode-sized socket buffers under congestion.
- [ ] Verify per-mode TCP write timeouts and UDP fallback under packet loss on physical devices.
- [ ] Reduce allocations and lock contention in the capture-callback-triggered transmitter path.
- [ ] Measure approximate end-to-end latency in Balanced Mode.
- [ ] Measure approximate end-to-end latency in Fast AudioMode.
- [ ] Measure approximate end-to-end latency in Efficient AudioMode.
- [ ] Measure CPU usage while transmitting PCM.
- [ ] Measure CPU usage while transmitting Opus.
- [ ] Measure memory usage during long sessions.
- [ ] Measure average send rate.
- [ ] Measure average receive rate.
- [ ] Tune packet queue sizes.
- [ ] Tune jitter buffer target size.
- [ ] Tune audio callback buffer size.
- [ ] Evaluate adaptive jitter behavior.

## Packaging And Release

- [ ] Confirm logs are useful for troubleshooting real user issues.
- [ ] Confirm manual test matrix is complete enough for first release.
- [ ] Confirm PCM modes are stable on real machines.
- [ ] Confirm Linux runtime package/dependency notes are complete.
- [ ] Confirm Windows release folder works on a clean machine without developer tools.
- [ ] Tag first MVP release.
