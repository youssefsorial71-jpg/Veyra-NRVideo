// SPDX-License-Identifier: GPL-3.0-only
// Keyboard and mouse as an Xbox controller for Xbox home streaming.
//
// The console only accepts gamepad reports, and a game without native keyboard and mouse support
// (GTA VI on Xbox, for one) only reads a gamepad anyway, so the PC's keyboard and mouse are turned
// into the same remoteplay::ControllerState the SDL pad reader produces. XboxSessionSource then sends
// it unchanged: on change, with its 33 ms heartbeat, and an all-released frame when the stream stops.
//
// Pure translation, no Windows, Qt or SDL calls: every input arrives as a plain event with a
// monotonic time in microseconds, so the whole behavior is tested offline.
//
// Conventions (those of ControllerState): sticks are SDL's, down and right positive, -32767..32767;
// triggers 0..255.
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "veyra/remoteplay/Types.h"

namespace veyra::xbox::kbm {

// What an input drives.
enum class Output : uint8_t {
    None,
    A, B, X, Y,
    LeftBumper, RightBumper, LeftStickClick, RightStickClick,
    View, Menu, Nexus,
    DpadUp, DpadDown, DpadLeft, DpadRight,
    LeftTrigger, RightTrigger,
    LeftStickUp, LeftStickDown, LeftStickLeft, LeftStickRight,
    RightStickUp, RightStickDown, RightStickLeft, RightStickRight,
    Walk,          // while held, the keyboard's left stick is scaled by KeyboardSettings::walkScale
    LayerToggle,   // on press, switches layer `arg` on or off
    LayerHold,     // layer `arg` is active while held
    LayerSet,      // on press, makes layer `arg` the only switched-on layer (0: back to the base)
    Unbound,       // drives nothing; in a higher layer it hides the input's lower-layer binding
    Count
};

enum class InputKind : uint8_t { Key, MouseButton, WheelUp, WheelDown, WheelLeft, WheelRight };

// Key: a Windows virtual-key code (1..254), left/right modifiers already told apart (see
// normalizeVirtualKey). MouseButton: 1 left, 2 middle, 3 right, 4 X1 (back), 5 X2 (forward).
// Wheel kinds: code 0.
struct Input {
    InputKind kind = InputKind::Key;
    uint16_t code = 0;
    bool operator==(const Input&) const = default;
};

struct Binding {
    Input input;
    Output output = Output::None;
    uint8_t layer = 0;   // the layer this binding belongs to (0: base, always active)
    uint8_t arg = 0;     // LayerToggle / LayerHold: the layer it switches
};

struct MouseSettings {
    // Mouse speed, in counts per second, that gives a full stick at sensitivity 1. A higher
    // sensitivity reaches a full stick with slower movement.
    double countsPerSecondAtFull = 4000;
    double sensitivityX = 1.0, sensitivityY = 1.0;
    // Exponent applied to the stick magnitude: 1 linear, <1 boosts slow movement, >1 softens it.
    double curve = 1.0;
    // Smallest deflection sent for any movement, so slow movement gets past the game's own stick
    // deadzone (0..0.9). Without it, slow aiming does nothing in most console games.
    double antiDeadzone = 0.18;
    // Largest deflection sent (0.1..1).
    double outerLimit = 1.0;
    // Speeds below this (counts/s, before sensitivity) are treated as no movement: sensor jitter.
    double minimumSpeed = 0;
    // Movement is averaged over this window (milliseconds, 1..100). It is the smoothing and also
    // the longest the stick can stay deflected after the mouse stops: lower is quicker. The window
    // never drops below 1.6 report intervals of the mouse actually in use, so a 125 Hz mouse does not
    // flicker to center between its reports while a 1000 Hz mouse gets the short window.
    double windowMs = 8;
    bool invertY = false;
};

struct KeyboardSettings {
    double walkScale = 0.5;        // left stick magnitude while Walk is held (0.05..1)
    bool lastPressedWins = true;   // opposite keys held: the last pressed wins (false: they cancel)
    double wheelPulseMs = 60;      // a wheel notch presses its output for this long, then releases
};

struct Profile {
    std::string name = "Default";
    std::vector<std::string> layerNames{"Base"};   // index 0 is the base layer; at most 8 layers
    std::vector<Binding> bindings;
    MouseSettings mouse;
    KeyboardSettings keyboard;
    // What each controller input does in the game, per layer (optional, for the controls screen and
    // the key reminder): labels[layer][Output::A] = "Jump / climb". A higher active layer's label wins.
    std::vector<std::map<Output, std::string>> labels;
};

constexpr size_t kMaxLayers = 8;

// The spec's starting layout (no profile file needed): WASD left stick, mouse right stick,
// Space A, E B, R X, F Y, Q LB, Left Shift L3, Esc Menu, Tab View, left mouse RT, right mouse LT,
// middle mouse R3.
Profile defaultProfile();

// WM_KEYDOWN reports VK_SHIFT/VK_CONTROL/VK_MENU for either side; bindings use the sided codes.
uint32_t normalizeVirtualKey(uint32_t vk, uint32_t scanCode, bool extended);

// Stick helpers, exposed for tests. Results are in -1..1, SDL convention (down/right positive).
struct Stick { double x = 0, y = 0; };
Stick mouseStick(double countsPerSecondX, double countsPerSecondY, const MouseSettings& settings);
Stick digitalStick(int horizontal, int vertical);   // -1/0/1 each; diagonals on the unit circle
int16_t toAxis(double value);                        // -1..1 to -32767..32767

// Pad first, keyboard and mouse second: buttons combine, each trigger takes the larger value,
// each stick takes whichever deflection is larger. Pad-only data (touch, motion) is kept.
remoteplay::ControllerState merge(const remoteplay::ControllerState& pad, const remoteplay::ControllerState& kbm);

class Mapper {
public:
    explicit Mapper(Profile profile = defaultProfile());

    // Replaces the profile; everything is released first.
    void setProfile(Profile profile);
    const Profile& profile() const { return profile_; }

    void key(uint32_t virtualKey, bool down, int64_t nowUs);   // virtualKey already normalized
    void mouseButton(int button, bool down, int64_t nowUs);
    void wheel(int delta, bool horizontal, int64_t nowUs);     // WHEEL_DELTA units, 120 per notch
    void mouseMove(int dx, int dy, int64_t nowUs);             // raw relative counts

    // Nothing held, sticks centered, wheel pulses dropped, layers back to the base.
    void releaseAll();
    // The same, but switched-on layers stay (capture released and taken again, an app hotkey).
    void releaseInputs();

    // The controller the keyboard and mouse describe at `nowUs`. inputActive is true: the caller
    // only asks while the keyboard and mouse are captured.
    remoteplay::ControllerState state(int64_t nowUs);

    // The key reminder: for the layers active now, every controller input that some key or button
    // drives, in controller order (face buttons, bumpers, triggers, stick clicks, View/Menu, D-pad,
    // sticks, Walk, layer keys), with its label and the inputs that drive it.
    struct LegendRow {
        Output output = Output::None;
        uint8_t arg = 0;            // the layer, for layer outputs
        std::string label;          // from the profile; empty when it has none
        std::vector<Input> inputs;
    };
    std::vector<LegendRow> legend() const;

    uint8_t activeLayer() const;              // highest active layer (0: base)
    const std::string& activeLayerName() const;
    bool anythingHeld() const;
    // Last mouse speed seen by state(), counts/s, for the debug overlay.
    double lastMouseSpeedX() const { return lastSpeedX_; }
    double lastMouseSpeedY() const { return lastSpeedY_; }

private:
    struct Held { Input input; int64_t sinceUs = 0; };
    struct Pulse { Input input; int pending = 0; int64_t phaseUntilUs = 0; bool pressed = false; };
    struct Sample { int64_t timeUs; int dx, dy; };

    void press(Input input, int64_t nowUs);
    void release(Input input);
    // The bindings an input resolves to with the given layers active: those of the highest active
    // layer that binds the input at all.
    void resolve(const Input& input, uint32_t layerMask, std::vector<const Binding*>& out) const;
    uint32_t baseMask() const { return 1u | toggledLayers_; }
    uint32_t activeMask() const;   // base, toggled and held layers
    int64_t windowUs() const;      // the averaging window, widened for a slow mouse
    void advancePulses(int64_t nowUs);

    Profile profile_;
    std::vector<Held> held_;            // in press order
    std::vector<Pulse> pulses_;
    std::deque<Sample> samples_;
    uint32_t toggledLayers_ = 0;
    int wheelRemainder_[2] = {0, 0};
    double lastSpeedX_ = 0, lastSpeedY_ = 0;
    int64_t lastMoveUs_ = 0;
    double moveIntervalUs_ = 0;   // smoothed time between mouse reports while moving
    std::vector<const Binding*> scratch_;
};

// Names used by profile files and the debug overlay. Matching is case-insensitive.
const char* outputName(Output output);
std::string inputName(const Input& input);
// "W", "Space", "LShift", "MouseLeft", "WheelUp"... "Shift"/"Ctrl"/"Alt" give both sides.
bool inputsFromName(std::string_view name, std::vector<Input>& out);
// Simple outputs only ("A", "RT", "LeftStickUp", "Walk"...); layer outputs are parsed by the profile loader.
bool outputFromName(std::string_view name, Output& out);

} // namespace veyra::xbox::kbm
