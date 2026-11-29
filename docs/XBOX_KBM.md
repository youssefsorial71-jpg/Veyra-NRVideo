# Keyboard and mouse as the Xbox controller

This build of Veyra lets you play an Xbox Series X|S game that streams to your PC with your PC's keyboard and mouse. The game runs on the console as usual. Veyra receives the stream, and your keyboard and mouse are turned into an ordinary Xbox controller that Veyra sends back to the console. The console and the game only ever see a controller, so the game does not need keyboard and mouse support. GTA 6 on Xbox, for example, has none.

This is a development build from a fork, not an official Veyra release. Xbox streaming in Veyra is unofficial and experimental.

## What is in this build

- Xbox streaming and PC (Moonlight/Sunshine) streaming, as in the official release.
- Keyboard and mouse as the Xbox controller, with editable key profiles, a GTA 6 profile, layers (on foot / vehicle) and a live debug overlay.
- Your PC controller still works at the same time if "Controller" is on.
- **Not included:** PS5 Remote Play.
- **Not included:** NVIDIA/Intel GPU runtimes (DLSS, XeSS) and AI models, which cannot be redistributed. See "Installing" for how to use the ones from the official release.

## Installing

You need the official Veyra release from the official GitHub repository, `Likely7/Veyra-NRVideo` (Releases page). Do not download Veyra from any other site: the project warns that `veyra-nrv[.]com` handed out a trojan. Check the ZIP's SHA-256 against `SHA256SUMS.txt` from the same release.

1. Install or extract the official release and run it once. Confirm Xbox streaming works with your controller before going further.
2. In the official Veyra folder, `Veyra.exe` is only a launcher and updater; the program is in `versions\<version>` (for example `versions\2.2.1`, the one named in `current-version.txt`). Copy that version folder to a new folder, for example `Veyra-KBM`. Leave the original untouched so you can always go back. The copy runs on its own, and Veyra's auto-updater never touches it.
3. Download the `veyra-xbox-kbm` artifact from your fork's Actions page. It is a ZIP containing another ZIP and `SHA256SUMS.txt`.
4. Check the inner ZIP's hash. In PowerShell: `Get-FileHash .\Veyra-xbox-kbm-*.zip`. It must match the line in `SHA256SUMS.txt`.
5. Extract the inner ZIP, open the `Veyra-xbox-kbm-...` folder inside it, and copy everything in it into your `Veyra-KBM` folder, replacing files when asked. The official GPU runtimes (the `runtime` folders) stay, because this build has none to replace them with.
6. Run `veyra_qml_ui.exe` from `Veyra-KBM`. Your Xbox sign-in carries over: both copies use the same account folder (`%LOCALAPPDATA%\Veyra\xbox`). If you open the official copy and change its Xbox settings, it forgets the keyboard-and-mouse choices, so turn them back on in this copy.

`scripts/xbox-kbm/Install-KbmBuild.ps1` in the fork does steps 2 to 5 for you; see its header.

If the copied folder will not start, run the build's own folder on its own instead. Everything works except DLSS/XeSS-based upscaling and frame generation.

## Using it

1. Open **Xbox** (Home → Xbox) and sign in as usual.
2. Turn on **Keyboard and mouse**. Pick a **Key profile**: "GTA 6 (Default controller scheme)" is selected by default.
3. Leave **Controller** on if you also want your physical controller, or off for keyboard and mouse only.
4. Start the stream. Once the picture appears, Veyra takes the keyboard and mouse: the cursor disappears and stays inside the window.
5. In GTA 6, use the game's **Default** control scheme (Settings → Control Scheme), the one the profile is written for.

### Hotkeys

| Keys | What it does |
| --- | --- |
| Ctrl+Alt+Shift+Z | Release the keyboard and mouse. Click the picture to capture them again. |
| Ctrl+Alt+Shift+D | Show or hide the controller overlay: sticks, triggers, buttons, layer, mouse speed. |
| Ctrl+Alt+Shift+H | Show or hide the key reminder (what each key does in the active layer). |
| Ctrl+Alt+Shift+C | Open the controls screen (releases the keyboard and mouse). |
| Ctrl+Alt+Shift+R | Reload the key profile after editing it. |
| Ctrl+Alt+Shift+K | Turn keyboard and mouse off for this stream (the controller keeps working). |
| Ctrl+Alt+Shift+S | Stream statistics. |
| Ctrl+Alt+Shift+Q | End the stream. |

Alt+Tab, the Windows key and Ctrl+Alt+Del are never captured. Switching away from Veyra releases everything at once, so no key or stick stays pressed on the console, and coming back to Veyra captures them again by itself. After Ctrl+Alt+Shift+Z or opening a dialog, click the picture to capture again.

Key presses, mouse buttons and the wheel go to the console the moment they happen; mouse movement goes every 4 ms.

### Controls screen

Xbox dialog → **Edit controls**, or Ctrl+Alt+Shift+C during a stream. One tab per layer and one for the mouse:
- Click **+** on an action, then press the key, or click or scroll inside the blue box for a mouse button or the wheel. A key that already did something else in that layer moves to the new action, and a note says what it was.
- Click **×** on a key to remove it. In the vehicle layer, grey keys come from the on-foot layer and still work there; **×** on a grey key turns it off in that layer only.
- **Mouse and sensitivity**: sensitivity left/right and up/down, small-movement boost (anti-deadzone), response time (lower is snappier), curve, invert, walk strength.
- **Save** checks the profile the way the stream loads it and applies it at once, even mid-stream. **Save as a copy** keeps the original; **Restore original** puts back a shipped profile.

### Key reminder

A panel at the bottom left lists what each key does in the active layer, using the action names in the profile (`labels`). Ctrl+Alt+Shift+H, or the **Key reminder** switch in the Xbox dialog, shows or hides it. The game's own prompts still show controller buttons: the console only ever sees a controller.

### GTA 6 profile

The game's Default scheme on a controller, and the keys that drive it:

**On foot** (always active)

| Action | Controller | Keys |
| --- | --- | --- |
| Move | Left stick | W A S D |
| Walk slowly | Left stick, half | hold Left Alt with WASD |
| Look | Right stick | Mouse |
| Run | LS (click) | Left Shift |
| Jump / climb | A | Space |
| Crouch (hold: rest) | B | C or Left Ctrl |
| Melee | X | R |
| Interact / enter vehicle | Y | E or F |
| Aim / interact (hold) | LT | Right mouse |
| Shoot | RT | Left mouse |
| Cover | RB | Q |
| Weapon loadout (hold) | LB | Tab |
| Look behind (hold); zoom while aiming | RS (click) | Middle mouse or X |
| Phone | D-pad up | Up arrow or 1 |
| Objective / minimap | D-pad down | Down arrow or 2 |
| Radio | D-pad left | Left arrow or 3 |
| Detonate (hold: partner menu) | D-pad right | Right arrow, 4 or G |
| Map | View | M |
| Pause | Menu | Esc or P |

**Vehicle** (F2 or Caps Lock to switch on, F1 or Caps Lock to go back on foot)

| Action | Controller | Keys |
| --- | --- | --- |
| Accelerate | RT | W |
| Brake / reverse | LT | S |
| Steer | Left stick | A D |
| Handbrake | A | Space |
| Horn (also nitrous) | LS (click) | Left Shift or H |
| Headlights (hold: duck) | B | L, C or Left Ctrl |
| Shoot | RB | Left mouse |
| Exit vehicle | Y | E or F |
| Left / right indicator | D-pad left / right | Q or Z / X, or the arrows |
| Look | Right stick | Mouse |

The layer switch cannot see the game, so it does not change by itself when you get in or out of a car: press F2 after getting in and F1 after getting out. The overlay (Ctrl+Alt+Shift+D) and the stream statistics line show the active layer.

The control list comes from published guides to GTA 6's Default scheme. If a button does something else in your game, change it in the profile (next section) and check it with the overlay.

## Profiles

Profiles are JSON text files in `%LOCALAPPDATA%\Veyra\xbox\kbm` (Xbox dialog → **Open folder**). Veyra puts `gta6.json` and `default.json` there the first time. It never overwrites a file you edited; a shipped profile you never changed is updated when a new build ships a better one. Fresh originals are kept in the `shipped` subfolder. To make your own, copy a file, change its `name`, and pick it in the Xbox dialog. Edit with Notepad, save, then press Ctrl+Alt+Shift+R during a stream.

If a profile has a mistake, Veyra says which key and what is wrong, and plays with the built-in layout instead (WASD, mouse, Space A, E B, R X, F Y, Q LB, Shift LS, Esc Menu, Tab View, left mouse RT, right mouse LT, middle mouse RS).

### Format

```json
{
  "format": "veyra-xbox-kbm",
  "version": 1,
  "name": "My game",
  "mouse":    { "sensitivityX": 1.0, "sensitivityY": 1.0, "antiDeadzone": 0.18, "windowMs": 12 },
  "keyboard": { "walkScale": 0.5 },
  "layers": [
    { "name": "Base",  "bindings": { "W": "LeftStickUp", "Space": "A", "CapsLock": "ToggleLayer:Driving" } },
    { "name": "Driving", "bindings": { "W": "RT", "S": "LT", "Q": "None" } }
  ]
}
```

- **Bindings** map a key or button to a controller input, or to a list of them: `"MouseLeft": ["RB", "Y"]`.
- **Layers:** the first layer is always active. A higher layer that is switched on overrides only the keys it lists; everything else keeps its lower-layer meaning. `"None"` makes a key do nothing in that layer.
- **Layer keys:**
  - `ToggleLayer:<name>` switches a layer on or off.
  - `HoldLayer:<name>` makes a layer active while the key is held.
  - `SetLayer:<name>` makes exactly that layer the active one. `SetLayer:<first layer name>` goes back to the base.
- Settings whose name starts with `_` are comments. `//` comments are allowed too.
- Mouse movement always drives the right stick.

**Keys:**
- Letters `A`–`Z` and digits `0`–`9`
- `F1`–`F24`
- `Space`, `Enter`, `Escape`/`Esc`, `Tab`, `Backspace`, `CapsLock`
- `LShift`, `RShift`, `LCtrl`, `RCtrl`, `LAlt`, `RAlt`. `Shift`, `Ctrl` and `Alt` cover both sides.
- `Up`, `Down`, `Left`, `Right`, `Insert`, `Delete`, `Home`, `End`, `PageUp`, `PageDown`
- `Numpad0`–`Numpad9`, `NumpadAdd`, `NumpadSubtract`, `NumpadMultiply`, `NumpadDivide`, `NumpadDecimal`
- `Grave`, `Minus`, `Equals`, `LBracket`, `RBracket`, `Backslash`, `Semicolon`, `Quote`, `Comma`, `Period`, `Slash`

**Mouse:**
- `MouseLeft`, `MouseRight`, `MouseMiddle`, `MouseBack`, `MouseForward`. You can also use `Mouse1`–`Mouse5`, numbered as in games: 1 is left, 2 is right, 3 is middle.
- `WheelUp`, `WheelDown`, `WheelLeft`, `WheelRight`. Each wheel notch is a short press.

**Controller:**
- `A`, `B`, `X`, `Y`
- `LB`, `RB`, `LT`, `RT`
- `LS`, `RS` (stick clicks, also `L3`/`R3`)
- `View`, `Menu`, `Xbox`
- `DpadUp`, `DpadDown`, `DpadLeft`, `DpadRight`
- `LeftStickUp/Down/Left/Right`, `RightStickUp/Down/Left/Right`
- `Walk` (scales the keyboard left stick by `walkScale`)
- `None`

### Mouse settings and tuning

A console game reads a stick as *how fast to turn*, while a mouse reports *how far it moved*. Veyra measures the mouse's speed over a short window and turns it into a stick deflection: faster movement turns faster, and stopping the mouse centers the stick. Because the game caps how fast a stick can turn, very fast flicks top out at the game's maximum turn speed. This is the limit of any keyboard-and-mouse-to-controller tool.

| Setting | Default | What it does |
| --- | --- | --- |
| `sensitivityX`, `sensitivityY` | 1.0 | Higher reaches full turning speed with slower mouse movement. `sensitivity` sets both. |
| `countsPerSecondAtFull` | 4000 | Mouse speed (counts per second) that gives a full stick at sensitivity 1. Roughly right for 800 DPI; at 1600 DPI double it, or halve the sensitivity. |
| `antiDeadzone` | 0.18 (GTA 6: 0.2) | Smallest stick deflection sent for any movement, so slow, fine aiming gets past the game's own stick deadzone. Raise it if small mouse movements do nothing; lower it if the camera creeps or overshoots on tiny movements. |
| `curve` | 1.0 | 1 is linear. Below 1 boosts slow movement; above 1 gives more precision at low speeds. |
| `outerLimit` | 1.0 | Largest deflection sent. |
| `windowMs` | 8 (GTA 6: 6) | How long movement is averaged, in milliseconds. Lower is snappier, higher is smoother. It is also the longest the camera keeps turning after you stop. It is widened automatically to 1.6 report intervals of your mouse, so a 125 Hz mouse does not jitter. |
| `minimumSpeed` | 0 | Speeds below this count as no movement. Use it if a jittery sensor drifts the camera. |
| `invertY` | false | Mouse up looks down. |

To tune:
1. Open the overlay (Ctrl+Alt+Shift+D).
2. Move the mouse slowly and watch the R stick. If the dot moves but the game camera does not, raise `antiDeadzone` by 0.02 at a time.
3. Then set `sensitivityX`/`Y` until a comfortable fast swipe reaches the edge of the ring.
4. Also set the game's own camera sensitivity. In GTA 6, a high in-game look sensitivity with a moderate profile sensitivity usually feels best.

`keyboard` settings:
- `walkScale` (0.05–1): stick strength while `Walk` is held.
- `lastPressedWins` (true): with A and D both held, the last one pressed wins. Set it to false and they cancel.
- `wheelPulseMs` (60): how long each wheel notch presses its button.

## Online play

The console receives ordinary controller packets, and Veyra does nothing to hide or disguise anything. Publishers may still forbid controller-emulation tools or detect keyboard-and-mouse play patterns. Check Rockstar's rules before using this online. Using it is at your own risk.

## Troubleshooting

| Problem | What to try |
| --- | --- |
| Nothing happens when I press keys | Check that **Keyboard and mouse** was on before you started the stream; it applies when a stream starts. Click the picture to capture. The statistics line (Ctrl+Alt+Shift+S) says whether keyboard and mouse are captured. |
| The camera ignores slow mouse movement | Raise `antiDeadzone` (try 0.24, then 0.28). |
| The camera keeps drifting a little | Lower `antiDeadzone`, or set `minimumSpeed` to 20–50. |
| Turning is too slow or too fast | Change `sensitivityX`/`sensitivityY`, and the game's own look sensitivity. |
| A key does the wrong thing in GTA 6 | Check the game uses the **Default** control scheme. Then open the overlay, press the key, see which button lights up, and change the binding. |
| W accelerates on foot, or walks in a car | Wrong layer: F1 is on foot, F2 is vehicle. The overlay shows the layer. |
| A profile change has no effect | Save the file, then press Ctrl+Alt+Shift+R. A notice says whether it loaded or what is wrong. |
| My controller stopped working | Turn **Controller** on in the Xbox dialog. Ctrl+Alt+Shift+K turns keyboard and mouse off for the rest of the stream. |
| Input feels delayed | Use a wired connection to the console and to the PC; Remote Play's network delay is most of it. Frame generation adds a little more: turn it off for the quickest aim. |

Veyra's log (the `logs` folder inside your Veyra folder) has lines tagged `xbox-kbm` when a profile loads or capture starts and stops, and `xbox-input` for the controller.

## Test checklist (first run on a real console)

1. **Keyboard:** with the overlay open, every profile key lights the expected button or stick.
2. **Mouse:** moving right, left, up and down moves the R dot the same way, and it returns to center within a moment of stopping.
3. **Release:** holding W, a mouse button and Space together, then letting go, clears everything on the overlay. Alt+Tab while holding them also clears everything.
4. **Console:** the Xbox dashboard responds (the left stick moves the selection, Space is A, Escape is Menu).
5. **GTA 6 on foot:** walk, run (Shift), jump, crouch, aim and shoot, cover, loadout (hold Tab and point with the mouse), map (M), pause (Esc).
6. **GTA 6 vehicle:** enter (E), F2, accelerate, brake and reverse, steer, handbrake, horn, exit (E), F1.
7. **Mouse feel:** slow aiming moves the camera; fast turns are smooth; the camera never keeps turning after the mouse stops.
8. **Latency:** compare with the controller in the same session. The keyboard-and-mouse path adds at most one 4 ms tick on top of the stream.
9. **Controller at the same time:** both inputs work together.

## How it works (for developers)

- `src/xbox/KbmMapper.cpp` is the translation. It is pure, with no Windows, Qt or SDL, and is tested by `tests/xbox/KbmMapperTests.cpp` (the `veyra_xbox_kbm_tests` target).
  - Keys and buttons are resolved through the profile's layers into a `remoteplay::ControllerState`.
  - The mouse's raw relative counts are averaged over `windowMs` and shaped by sensitivity, curve, anti-deadzone and outer limit into the right stick.
  - Opposite keys use last-pressed-wins, and diagonals sit on the unit circle.
- `src/xbox/KbmProfile.cpp` reads and writes the profile files.
- `src/ui/XboxInputCapture.cpp` captures the keyboard and the raw mouse with a native event filter. It uses the same `moonlight::InputRouter` as PC streaming, hides and confines the cursor, and releases on focus loss.
- `src/ui/bridge/RemotePlay.cpp` has the 4 ms Xbox input timer. It merges the PC controller (SDL) with the keyboard and mouse (`kbm::merge`: buttons OR'd, the larger trigger, the larger stick deflection) and hands the result to `XboxSessionSource::controller()`. That function sends a gamepad report when the state changes and at least every 33 ms, and an all-released report when the stream stops (`WebRtcSession::sendGamepad`, `Protocol.h gamepadReport`). The streaming code itself is unchanged.
- An Xbox build no longer needs PS5 Remote Play: the SDL pad reader (`ControllerInput.cpp`, `Validation.cpp`) is compiled for Xbox alone.
- `.github/workflows/xbox-kbm-build.yml` builds Xbox and PC streaming, runs the tests and packages the result.

Veyra is GPL-3.0; this work is under the same license.
