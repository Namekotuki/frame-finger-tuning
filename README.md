# Frame Finger Tuning (experimental fork)

**English** · [简体中文](README.zh.md) · [日本語](README.jp.md)

> **This is an experimental fork, not the official release.**
> It is the `ui-redesign` branch of a fork of [WhitefoxQAQ/frame-finger-tuning](https://github.com/WhitefoxQAQ/frame-finger-tuning) v1.1.3, trying out a redesigned UI and a revised Japanese translation. It is still being checked on real hardware, and screens and behaviour may change without notice. Please do not mix symptoms from this fork into bug reports for the upstream project.

Frame Finger Tuning turns capacitive input from the standard Steam Frame controllers into continuous finger curl. Calibrate all ten fingers inside the headset, then use the same hand poses in supported PCVR games over Steam Link. You can also use the headset on its own.

Independent community software, unaffiliated with Valve. The Windows executable is unsigned.

## Download

This fork does not publish GitHub Releases or tags. Download from a successful "Public build" run in this fork's [GitHub Actions](https://github.com/Namekotuki/frame-finger-tuning/actions/workflows/build.yml?query=branch%3Aui-redesign) (downloading artifacts requires signing in to GitHub).

- **FrameFingerTuning-Windows-x64** — the one you normally use. Extract the ZIP to get the single-file installer EXE and a SHA-256 checksum file. The headset-side parts are embedded in the EXE, so nothing else is needed.
- **headset-arm64** — the headset-side archive on its own, for inspecting the build. You do not need to download it for a normal installation.

Two things to be aware of:

- The version label is **1.1.3-fork1**: upstream v1.1.3 plus this fork's own number, so the EXE file name (`FrameFingerTuning-1.1.3-fork1.exe`) differs from upstream. Comparing against the included checksum file before running is still recommended.
- The in-app update check looks at **this fork's** releases, not upstream. This fork has published no GitHub Release yet, so the check currently reports no update. If fork builds are published later, they must be normal (non-prerelease) releases for the check to see them, even though the tag carries a `-forkN` suffix.

## Differences from upstream

- **Japanese translation revised throughout** — PC-side and headset-side UI text and the README. The SSH host check is written as **fingerprint**, not translated.
- **Redesigned headset UI.** A common top bar that never disappears (title, English / 中文 / 日本語 language switch, version) and four tabs: **Quick setup**, **Fine tuning**, **Ring & pinky separation** and **General**. Text is larger overall, and each screen scrolls vertically under the fixed top bar (scrollbar plus wheel/stick scroll).
  - **Quick setup** — two-stage gauges for raw input (blue) and output (green), plus a calibration card for each hand.
  - **Fine tuning** — split into **Left hand settings** / **Right hand settings** sub-tabs. Each finger shows raw input and output as two-stage gauges. Deadzone and max markers have drag grips and numeric entry boxes. Numeric entry starts blank with a cursor, and out-of-range values are clamped to the limit (the max value is at least 25%, and the minimum width between deadzone and max is 10%). The estimated thumb position is shown on a top-view diagram matching the real controller layout (rest / stick / keys) with a legend for the estimate marker.
  - **Ring & pinky separation** — the ring/pinky mapping on/off switch is now per hand and lives in this tab. Leak sliders, **Simple preset: 25%**, **Start measurement** and **Restore last measured** are on each hand's card.
  - **General** — **Finger spacing**, **Smoothing**, **Start with SteamVR**, **Close settings** and **Quit app** in one place.
- **Finger spacing fixes and options.** Turning spacing off now returns the spacing to neutral (strength and other settings are kept). **Values used for spacing** can be switched between **Raw values** and **Corrected values**.
- **Redesigned Windows app.** Larger text and a home screen that changes with state (setup required, cannot connect, syncing, and so on). **Driver management** handles the HMD side and the PC side separately: install, update, uninstall, enable/disable.
- **Dashboard icon.** The app now specifies its icon for the SteamVR dashboard.

The correction itself (calibration, then finger separation, then smoothing; thumb estimation; sync to the PC) follows upstream v1.1.3.

## Install

The Windows EXE installs the driver and settings panel onto the headset over SSH, and installs the SteamVR driver and relay on the PC. **SteamVR on the headset restarts** during the process and streaming is interrupted, so save your game first.

### Before you start

1. For PCVR, install SteamVR on Windows x64. If it has never run, complete its initial setup once so the runtime and configuration paths exist. You can then close it.
2. Connect the PC and the Steam Frame to the same trusted LAN.
3. On the headset, turn on Steam Settings > System > Enable Developer Mode and set a password for the `steamos` user. This makes SSH available. The steps are also under **Setup instructions** in the app.

### Steps

1. Run the downloaded EXE. The home screen changes with state; before setup it shows "Setup required".
2. Use **Detect IP address** (directly above the input field) to find candidates, or enter the headset's private IPv4 address manually. One candidate overwrites the input field; several candidates open a popup where you choose one (cancelling leaves the field unchanged). One headset can show several addresses; picking one reachable address is enough. A suggested address is not proof that it is your headset.
3. Choose **Connect to the headset**. It first connects and verifies the SSH host fingerprint. On first connection a confirmation dialog appears; approve it only if you recognise the headset as yours. If the fingerprint does not match the saved record, login stops. In that case use **Re-fetch fingerprint**, confirm the fingerprint shown belongs to your headset in the dialog, and the saved record is replaced before password authentication continues. If the saved password is then rejected, the login-failure screen offers **Retry with the same password** or **Delete saved login and re-enter**.
4. After the fingerprint check, you enter the SSH password (the user password set on the headset). Turning on **Save password (Windows Credential Manager)** saves it to this Windows account after a successful sign-in, and later launches sign in automatically. If you do not save it, you will enter it again next time. Choose **Sign in and continue**.
5. Choose **Install drivers together (Steam Frame / PC)**. Parts that are already up to date are skipped. Installation cannot be cancelled, so do not close the window until it finishes. Headset SteamVR restarts after you approve the confirmation dialog. PC SteamVR can stay closed; if it was running, restart it after installing.
6. When it completes, start Steam Link on the headset, close both dashboards, and check that Home shows "Both hands synced". You can close the PC window; sync keeps running. For standalone play, you can instead install only the HMD side from **Driver management** below.

**Privacy.** Discovery uses local hostname resolution, Steam broadcast history and the last pairing. Saving the login is optional and uses Windows Credential Manager, tied to the selected address and host fingerprint. Delete it from the login-failure screen with **Delete saved login and re-enter**, or with **Forget login** on the password screen. Pairing uses a separate secret protected with Windows DPAPI. Do not share your installed data folder. The **Activity log** does not record IP addresses, passwords or pairing keys.

## Calibrate in the headset

Open Frame Finger Tuning from the SteamVR dashboard and switch screens with the tabs in the top bar.

### Quick setup

First set **Correction: on**. Blue bars are raw input, green bars are output (the right-hand number is the output).

Calibration is per hand and independent: redoing one hand keeps the other hand's recording, and recorded state is kept across app restarts.

1. **1. Record open hand** — release the trigger, straighten your fingers and lift your thumb clear. After 3 seconds to prepare, hold still for 1.5 seconds.
2. **2. Record grip** — grip the controller as usual, with the ring finger a little higher and the pinky a little lower.

Fingers that could not be measured can be retried on the same screen. Cancelling keeps the previous calibration values.

### Fine tuning

Adjust each hand under **Left hand settings** / **Right hand settings**. The **1. Record this hand open** and **2. Record this hand gripped** buttons at the top record only that hand.

Each finger card has **Correction on/off**, a **Deadzone: manual** (fixed by number) / **Deadzone: learned** (based on the recorded open position) switch, and deadzone and max markers. Drag a marker grip, or tap its numeric box and type a value. Numeric entry starts blank with a cursor; out-of-range values are clamped to the limit and the applied value is shown. Entering anything other than a number keeps the previous value. **Record bent position** records the gripped position, and **Reset this finger** resets just that finger. The white line is the floor set by ring/pinky separation correction (display only). Manual and learned deadzone values are kept separately and switching modes does not overwrite either.

The thumb card shows **Position estimate: on/off**, the rest / stick / keys sensor values, and the **Estimated position** top-view diagram (the green dot is the estimate). Lifting the thumb opens it while retaining the last side position until contact resumes. This is a virtual estimate; the sensors cannot measure free-space motion.

### Ring & pinky separation

Use this when the ring finger and pinky move together. There is a **Separation: on/off** switch at the top and a per-hand **Ring/pinky mapping: on/off** switch. A hand with mapping off uses standard input and cannot be measured; separation needs mapping on.

Measurement is per hand:

1. Place the ring finger a little higher and the pinky a little lower.
2. Press **Start measurement** for that hand.
3. Bend the ring finger only, then bend the pinky only.

The result sets that hand's leak sliders automatically, and the current values are used as they are. **Leak ring→pinky** and **Leak pinky→ring** are the share of the other finger's unwanted bend to cancel. Larger makes the other finger harder to bend; too large makes this finger hard to bend too. Manual adjustment ranges from 0 to 60% and applies immediately. Numeric entry works too (out-of-range values are clamped).

**Simple preset: 25%** sets both leak sliders to 25%. **Restore last measured** returns to the measured values, including after a restart. Applying the preset or turning separation or mapping off keeps the slider values and measurements. After re-recording the open hand and grip, the current values apply to the new range automatically; if a retest notice appears, redo the steps.

### General

- **Finger spacing** — spacing changes with whether the trigger or bumper value is stronger: bumper stronger is wider, trigger stronger is narrower, about even is neutral. The tighter the grip, the narrower the spacing cap (about 91% at half grip, 13% fully gripped). **Which fingers change spacing** offers **All fingers**, **No thumb** and **Index only**; **Spacing strength** defaults to 50%. **Values used for spacing** switches between **Raw values** and **Corrected values**; enable correction when using corrected values. While spacing is off it returns to neutral, and strength and other settings are kept.
- **Smoothing** — 0 to 200%, default 75%. Larger is smoother but adds lag. Raise it if finger jitter bothers you; lower it for a faster response. At 0% smoothing is bypassed (calibration and separation still apply). Raw input bars and calibration samples are unaffected.
- **Reset all settings** — resets all calibration, separation measurements, thumb/bumper, smoothing and finger spacing. Auto-start, language, mapping and correction on/off are kept.
- **Start with SteamVR** — when on, this app starts automatically with SteamVR. When off, start it manually from the dashboard.
- **Close settings** — closes only the settings screen; correction keeps running. Reopen from the dashboard to show it again. The dashboard control bar close button does the same.
- **Quit app** — correction stops too. Relaunch from the dashboard next time. Calibration values are kept.

## Driver management (Windows)

**Driver management** on the home screen handles the **HMD driver / software** (the driver plus software such as the settings panel) and the **PC driver** separately. The setup-complete card is separate from a connection banner (checking / not connected with reason and retry / connected); after the first setup, connection failures stay on the home screen and the checklist error screen only appears when first-time setup fails. Fingerprint mismatch recovery is staged: **Re-fetch fingerprint** shows the same confirmation dialog as a first connection, approval replaces the saved fingerprint record and continues to password authentication with the saved password; only if that password is rejected does the login-failure stage offer **Retry with the same password** and **Delete saved login and re-enter**. IP auto-detect overwrites the address field when it finds one candidate, shows a popup to choose from when it finds several, and on failure the button itself becomes a retry button. **Pause auto sync** sits beside the both-hands-syncing label. Each card has **Install / update**, **Uninstall** and an enable/disable toggle (**Driver enabled** / **Driver disabled**). **Check driver versions** shows the state of both sides; if the enabled state is unknown, it says so.

- Disabling keeps the driver, calibration and pairing. Disabling the HMD also stops correction reaching the PC. Disabling only the PC still allows standalone correction.
- Before uninstalling, a confirmation shows **Will be removed:** and **Will be kept:**. Calibration is kept and carried over on reinstall. Uninstalling the HMD side restarts headset SteamVR, disconnects streaming, and affects every PC using that headset. Uninstalling the PC side stops sync and takes effect after restarting PC SteamVR; pairing with other PCs is not affected.
- To pause temporarily, disable rather than uninstall.

## Troubleshooting

- **Fingers do not move / no values** — wake both controllers and close both dashboards. If only one hand syncs, check the other controller's power. On Home, a dash means no statistics and 0 Hz means no hand frames are arriving. The sync send rate target is 100 Hz; the left and right values are successful SteamVR hand submissions per second and may differ from the send rate.
- **Cannot connect** — check headset power and sleep, that it is on the same LAN as the PC, the IP address (it can change after a restart), and that Developer Mode and SSH are enabled. With several candidate addresses, prefer the previous connection.
- **Installation failed** — if it failed before connecting, signing in, or the restart confirmation, device settings are unchanged. If it failed during installation, restoring the previous installation is attempted, but success is not guaranteed. Check the current state with **Check driver versions** before retrying.
- **Back to native hands** — set **Correction: off** in **Quick setup** on the headset. To return the ring finger and pinky to standard input as well, also turn off **Ring/pinky mapping** for both hands in **Ring & pinky separation**. Calibration values are kept.
- When reporting a problem, copy the **Activity log** and include the SteamVR version, the mode (standalone / Steam Link) and steps to reproduce. Keep passwords and other private information out. **Check add-ons** looks at SteamVR add-on registration and loading that could affect input; detection does not prove a conflict.

The app does not compare SteamVR or headset OS versions. Updates to internal interfaces may affect tracking. Games that use button gestures or custom avatar bindings may show different hand poses.

## Build and test

Normally, use the GitHub Actions artifacts. To build it yourself:

On Linux ARM64, use Rust, a C++17 compiler, Python 3.11+, OpenSSL, Cairo, EGL, OpenGL, pkg-config, binutils and the SteamVR SDK. Set `STEAMVR_ROOT` and `OPENVR_HEADERS` if needed. Run `sh scripts/build-headset.sh` and copy the resulting ARM64 archive to the Windows checkout.

On Windows x64, install Rust MSVC, Visual Studio C++ Build Tools and the Windows SDK. From the repository root run

```powershell
cargo fetch --locked
.\scripts\build-windows.ps1 -HeadsetPackage .\FrameFingerTuning-ARM64.tar.gz
```

The build runs tests and checks the embedded archive. Find the EXE under `build/windows/`.

## License and attribution

[MIT license](LICENSE) · [Attribution](NOTICE.md) · [OpenVR license](third_party/openvr-driver/LICENSE) · [Third-party notices](scripts/THIRD-PARTY-NOTICES.txt)

- This fork is based on [WhitefoxQAQ/frame-finger-tuning](https://github.com/WhitefoxQAQ/frame-finger-tuning) v1.1.3.
- Upstream is a fork of [wassan0330/frame-finger-correction](https://github.com/wassan0330/frame-finger-correction) and builds on work from [SgZincanya/frame-finger-tuning](https://github.com/SgZincanya/frame-finger-tuning). The original author is wassan (Copyright (c) 2026 wassan).
- The headset panel lifecycle and finger spacing controls adapt work by [TheValkyrja](https://github.com/TheValkyrja) in upstream PR #5 and PR #9. The headset restart prompt follows the proposal in PR #6.
- Smoothing uses the One Euro approach inspired by [Roy Controller Finger Smoother](https://github.com/ShigemoriYuuya/roy-controller-finger-smoother).
- The bundled Valve OpenVR SDK headers are under the BSD 3-Clause license.

Independent community software, unaffiliated with Valve.
