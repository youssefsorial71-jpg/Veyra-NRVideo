// SPDX-License-Identifier: GPL-3.0-only
// Offline tests for keyboard and mouse as an Xbox controller: bindings, sticks, the mouse algorithm,
// layers, wheel pulses, merging with a real pad, releasing, the wire format the console receives,
// and the profile files. Usage: veyra_xbox_kbm_tests [profile.json ...] (each file must load).
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "veyra/xbox/KbmMapper.h"
#include "veyra/xbox/KbmProfile.h"
#include "veyra/xbox/Protocol.h"

using namespace veyra::xbox;
using namespace veyra::xbox::kbm;
using CS = veyra::remoteplay::ControllerState;

namespace {

int g_checks = 0, g_failures = 0;
void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_failures; std::printf("FAIL: %s\n", what); }
}

constexpr uint32_t kSpace = 0x20, kEsc = 0x1B, kTab = 0x09, kCaps = 0x14, kLShift = 0xA0, kLCtrl = 0xA2;
constexpr int64_t ms = 1000;

void defaults() {
    Mapper m;
    auto s = m.state(0);
    check(s.inputActive, "state is active while captured");
    check(s.buttons == 0 && s.leftX == 0 && s.leftY == 0 && s.rightX == 0 && s.rightY == 0 && s.l2 == 0 && s.r2 == 0,
          "nothing held: neutral");

    m.key('W', true, 0);
    s = m.state(1 * ms);
    check(s.leftY == -32767 && s.leftX == 0, "W: left stick fully up (SDL: negative)");
    m.key('D', true, 2 * ms);
    s = m.state(3 * ms);
    check(s.leftX == 23170 && s.leftY == -23170, "W+D: diagonal on the unit circle");
    m.key('W', false, 4 * ms);
    s = m.state(5 * ms);
    check(s.leftX == 32767 && s.leftY == 0, "W released: only D");
    m.key('A', true, 6 * ms);
    s = m.state(7 * ms);
    check(s.leftX == -32767, "A pressed after D: the last pressed wins");
    m.key('A', false, 8 * ms);
    s = m.state(9 * ms);
    check(s.leftX == 32767, "A released while D still held: back to D");
    m.key('D', false, 10 * ms);
    s = m.state(11 * ms);
    check(s.leftX == 0 && s.leftY == 0, "all released: centered");

    struct { uint32_t vk; uint32_t bit; const char* what; } buttons[] = {
        {kSpace, CS::Cross, "Space: A"}, {'E', CS::Circle, "E: B"}, {'R', CS::Square, "R: X"}, {'F', CS::Triangle, "F: Y"},
        {'Q', CS::L1, "Q: LB"}, {kLShift, CS::L3, "Left Shift: L3"}, {kEsc, CS::Options, "Esc: Menu"}, {kTab, CS::Share, "Tab: View"},
    };
    for (const auto& b : buttons) {
        m.key(b.vk, true, 20 * ms);
        check(m.state(21 * ms).buttons == b.bit, b.what);
        m.key(b.vk, false, 22 * ms);
        check(m.state(23 * ms).buttons == 0, "and released");
    }
    m.mouseButton(1, true, 30 * ms);
    m.mouseButton(3, true, 30 * ms);
    m.mouseButton(2, true, 30 * ms);
    s = m.state(31 * ms);
    check(s.r2 == 255 && s.l2 == 255 && s.buttons == CS::R3, "left mouse RT, right mouse LT, middle mouse R3");
    m.mouseButton(1, false, 32 * ms);
    s = m.state(33 * ms);
    check(s.r2 == 0 && s.l2 == 255, "releasing left mouse releases RT at once");

    m.key('W', true, 40 * ms);
    m.key(kSpace, true, 40 * ms);
    m.mouseMove(50, 0, 40 * ms);
    m.releaseAll();
    s = m.state(41 * ms);
    check(s.buttons == 0 && s.leftY == 0 && s.l2 == 0 && s.rightX == 0, "releaseAll: nothing stays pressed");
    check(!m.anythingHeld(), "releaseAll: nothing held");
}

void autoRepeat() {
    Mapper m;
    m.key('D', true, 0);
    m.key('A', true, 5 * ms);
    m.key('D', true, 10 * ms);   // keyboard auto-repeat of D: not a new press
    check(m.state(11 * ms).leftX == -32767, "auto-repeat does not make an older key the last pressed");
    Profile p = defaultProfile();
    p.keyboard.lastPressedWins = false;
    m.setProfile(p);
    m.key('D', true, 0);
    m.key('A', true, 1 * ms);
    check(m.state(2 * ms).leftX == 0, "lastPressedWins off: opposite keys cancel");
}

void normalize() {
    check(normalizeVirtualKey(0x10, 0x2A, false) == 0xA0, "VK_SHIFT, left scan code: LShift");
    check(normalizeVirtualKey(0x10, 0x36, false) == 0xA1, "VK_SHIFT, right scan code: RShift");
    check(normalizeVirtualKey(0x11, 0x1D, false) == 0xA2, "VK_CONTROL: LCtrl");
    check(normalizeVirtualKey(0x11, 0x1D, true) == 0xA3, "VK_CONTROL extended: RCtrl");
    check(normalizeVirtualKey(0x12, 0x38, false) == 0xA4, "VK_MENU: LAlt");
    check(normalizeVirtualKey(0x12, 0x38, true) == 0xA5, "VK_MENU extended: RAlt");
    check(normalizeVirtualKey('W', 0x11, false) == 'W', "other keys unchanged");
}

void mouseAlgorithm() {
    MouseSettings s;   // 4000 counts/s full, anti 0.18, window 12 ms
    auto st = mouseStick(0, 0, s);
    check(st.x == 0 && st.y == 0, "no movement: centered");
    st = mouseStick(40, 0, s);
    check(std::abs(st.x - (0.18 + 0.82 * 0.01)) < 1e-9 && st.y == 0, "slow movement gets the anti-deadzone plus its share");
    st = mouseStick(4000, 0, s);
    check(std::abs(st.x - 1) < 1e-9, "full speed: full stick");
    st = mouseStick(100000, 0, s);
    check(std::abs(st.x - 1) < 1e-9, "faster than full: clamped");
    st = mouseStick(0, 2000, s);
    check(st.y > 0 && st.x == 0, "mouse down: stick down (camera looks down)");
    st = mouseStick(-2000, -2000, s);
    check(st.x < 0 && st.y < 0 && std::abs(st.x - st.y) < 1e-12, "direction is kept (radial)");
    check(std::hypot(st.x, st.y) <= 1 + 1e-12, "diagonal never exceeds a full stick");
    s.invertY = true;
    check(mouseStick(0, 2000, s).y < 0, "invertY flips vertical");
    s.invertY = false;
    s.outerLimit = 0.8;
    check(std::abs(mouseStick(10000, 0, s).x - 0.8) < 1e-9, "outerLimit caps the deflection");
    s.outerLimit = 1;
    s.minimumSpeed = 50;
    check(mouseStick(30, 0, s).x == 0, "below minimumSpeed: treated as jitter");
    s.minimumSpeed = 0;
    s.sensitivityX = 2;
    check(std::abs(mouseStick(2000, 0, s).x - 1) < 1e-9, "sensitivity 2 reaches full at half the speed");
    s.sensitivityX = 1;
    s.curve = 2;
    check(std::abs(mouseStick(2000, 0, s).x - (0.18 + 0.82 * 0.25)) < 1e-9, "curve 2 softens mid speeds");
}

void mouseOverTime() {
    Mapper m;
    // 1000 Hz mouse, 8 counts per report = 8000 counts/s: past full speed.
    for (int t = 0; t < 20; ++t) m.mouseMove(8, 0, t * ms);
    auto s = m.state(20 * ms);
    check(s.rightX == 32767 && s.rightY == 0, "fast movement right: full right stick");
    // 125 Hz mouse: a report every 8 ms, a 4 ms timer sees empty ticks. The window keeps it steady.
    Mapper slow;
    int16_t lo = 32767, hi = -32767;
    for (int t = 0; t <= 200; t += 4) {
        if (t % 8 == 0) slow.mouseMove(4, 0, t * ms);   // 500 counts/s
        if (t >= 40) { const auto x = slow.state(t * ms).rightX; lo = std::min(lo, x); hi = std::max(hi, x); }
    }
    check(lo > 0, "125 Hz mouse at a 4 ms tick: the stick never drops to center between reports");
    check(hi - lo < 4000, "125 Hz mouse at a 4 ms tick: the stick holds steady");
    // Stopping: centered within the window.
    m.mouseMove(8, 0, 21 * ms);
    check(m.state(22 * ms).rightX > 0, "still moving");
    check(m.state(21 * ms + 8 * ms + 1).rightX == 0, "mouse stopped: centered within the window");
    check(m.state(500 * ms).rightX == 0, "and stays centered (no drift)");
    // Up and down.
    m.mouseMove(0, -30, 600 * ms);
    check(m.state(601 * ms).rightY < 0, "mouse up: stick up");
}

void mouseLatency() {
    // 1000 Hz mouse at a steady 8000 counts/s (past full): a full stick within 4 ms of the first report.
    Mapper fast;
    int16_t at4 = 0;
    for (int t = 0; t <= 4; ++t) { fast.mouseMove(8, 0, t * ms); at4 = fast.state(t * ms).rightX; }
    check(at4 >= 32767 / 2, "1000 Hz mouse: at least half the stick 4 ms after it starts moving");
    // A short configured window with a 125 Hz mouse: widened to the mouse's report interval, so the
    // stick does not drop to center between reports.
    Profile p = defaultProfile();
    p.mouse.windowMs = 4;
    Mapper slow(p);
    int16_t lo = 32767;
    for (int t = 0; t <= 200; t += 2) {
        if (t % 8 == 0) slow.mouseMove(4, 0, t * ms);
        if (t >= 40) lo = std::min(lo, slow.state(t * ms).rightX);
    }
    check(lo > 0, "125 Hz mouse with a 4 ms window: never flickers to center while moving");
    check(slow.state(200 * ms + 30 * ms).rightX == 0, "and still centers once the mouse stops");
}

Profile layered();

Profile labelled() {
    Profile p = layered();
    p.labels.resize(p.layerNames.size());
    p.labels[0][Output::A] = "Jump";
    p.labels[0][Output::LeftStickUp] = "Move forward";
    p.labels[0][Output::LeftStickLeft] = "Move left";
    p.labels[1][Output::RightTrigger] = "Accelerate";
    return p;
}

void legendRows() {
    Mapper m(labelled());
    const auto find = [](const std::vector<Mapper::LegendRow>& rows, Output o, uint8_t arg = 0) -> const Mapper::LegendRow* {
        for (const auto& r : rows) if (r.output == o && r.arg == arg) return &r;
        return nullptr;
    };
    auto rows = m.legend();
    const auto* jump = find(rows, Output::A);
    check(jump && jump->label == "Jump" && jump->inputs.size() == 1 && jump->inputs[0].code == kSpace, "legend: A is Jump on Space");
    const auto* forward = find(rows, Output::LeftStickUp);
    check(forward && forward->label == "Move forward" && forward->inputs[0].code == 'W', "legend: W moves forward");
    check(find(rows, Output::LayerToggle, 1) != nullptr, "legend: the layer key is listed with its layer");
    check(rows.front().output == Output::A, "legend: controller order, face buttons first");
    check(find(rows, Output::DpadUp) == nullptr, "legend: an input nothing drives (D-pad up, held layer only) is left out");
    m.key(kCaps, true, 0); m.key(kCaps, false, 0);
    rows = m.legend();
    const auto* gas = find(rows, Output::RightTrigger);
    bool wDrivesGas = false;
    if (gas) for (const auto& in : gas->inputs) wDrivesGas = wDrivesGas || in.code == 'W';
    check(gas && gas->label == "Accelerate" && wDrivesGas, "legend in the vehicle layer: W accelerates");
    const auto* fwd = find(rows, Output::LeftStickUp);
    check(fwd == nullptr, "legend in the vehicle layer: W no longer moves forward");
    const auto* left = find(rows, Output::LeftStickLeft);
    check(left && left->inputs[0].code == 'A', "legend in the vehicle layer: A still steers (from the base)");
    check(left && left->label == "Move left", "legend: a base label shows in a higher layer that has none");
    check(find(rows, Output::A) == nullptr, "legend in the vehicle layer: Space is RB there, so nothing drives A");
}

void walkAndRightKeys() {
    Profile p = defaultProfile();
    p.bindings.push_back({{InputKind::Key, kLCtrl}, Output::Walk, 0, 0});
    p.bindings.push_back({{InputKind::Key, 0x27}, Output::RightStickRight, 0, 0});   // Right arrow
    Mapper m(p);
    m.key('W', true, 0);
    m.key(kLCtrl, true, 0);
    auto s = m.state(1 * ms);
    check(s.leftY == -16384 || s.leftY == -16383, "Walk halves the keyboard stick");
    m.key(0x27, true, 2 * ms);
    s = m.state(3 * ms);
    check(s.rightX == 32767, "keys can drive the right stick");
    m.mouseMove(-1, 0, 3 * ms);
    s = m.state(4 * ms);
    check(s.rightX == 32767, "the larger of keys and mouse wins on the right stick");
}

Profile layered() {
    Profile p = defaultProfile();
    p.layerNames = {"On foot", "Vehicle", "Menu"};
    p.bindings.push_back({{InputKind::Key, kCaps}, Output::LayerToggle, 0, 1});
    p.bindings.push_back({{InputKind::Key, 'W'}, Output::RightTrigger, 1, 0});
    p.bindings.push_back({{InputKind::Key, 'S'}, Output::LeftTrigger, 1, 0});
    p.bindings.push_back({{InputKind::Key, kSpace}, Output::RightBumper, 1, 0});
    p.bindings.push_back({{InputKind::Key, 'Q'}, Output::Unbound, 1, 0});
    p.bindings.push_back({{InputKind::Key, 'V'}, Output::LayerHold, 0, 2});
    p.bindings.push_back({{InputKind::Key, 'W'}, Output::DpadUp, 2, 0});
    return p;
}

void layers() {
    Mapper m(layered());
    check(m.activeLayer() == 0 && m.activeLayerName() == "On foot", "starts on the base layer");
    m.key(kCaps, true, 0);
    m.key(kCaps, false, 1 * ms);
    check(m.activeLayer() == 1 && m.activeLayerName() == "Vehicle", "CapsLock toggles the vehicle layer on");
    m.key('W', true, 2 * ms);
    auto s = m.state(3 * ms);
    check(s.r2 == 255 && s.leftY == 0, "vehicle layer: W is the accelerator, not the stick");
    m.key('A', true, 4 * ms);
    s = m.state(5 * ms);
    check(s.leftX == -32767, "vehicle layer: keys it does not bind fall through to the base (A steers)");
    m.key(kSpace, true, 6 * ms);
    check(m.state(7 * ms).buttons == CS::R1, "vehicle layer: Space is RB");
    m.key(kSpace, false, 8 * ms);
    m.key('Q', true, 9 * ms);
    check(m.state(10 * ms).buttons == 0, "None in a higher layer hides the base binding");
    m.key('Q', false, 11 * ms);
    m.key('W', false, 12 * ms);
    m.key('A', false, 12 * ms);
    m.key(kCaps, true, 13 * ms);
    m.key(kCaps, false, 14 * ms);
    check(m.activeLayer() == 0, "CapsLock again: back on foot");
    m.key('W', true, 15 * ms);
    s = m.state(16 * ms);
    check(s.leftY == -32767 && s.r2 == 0, "on foot again: W walks");
    m.key('V', true, 17 * ms);
    s = m.state(18 * ms);
    check(m.activeLayer() == 2 && s.buttons == CS::Up && s.leftY == 0, "a held layer applies at once, to keys already held");
    m.key('V', false, 19 * ms);
    s = m.state(20 * ms);
    check(m.activeLayer() == 0 && s.leftY == -32767 && s.buttons == 0, "releasing the hold returns to the base");
    m.key(kCaps, true, 21 * ms);
    m.key('W', true, 21 * ms);
    m.releaseInputs();
    check(m.activeLayer() == 1 && m.state(22 * ms).r2 == 0, "releaseInputs lets go of keys but keeps the vehicle layer");
    m.releaseAll();
    check(m.activeLayer() == 0, "releaseAll returns to the base layer");

    Profile p = layered();
    p.bindings.push_back({{InputKind::Key, 0x70}, Output::LayerSet, 0, 0});   // F1: on foot
    p.bindings.push_back({{InputKind::Key, 0x71}, Output::LayerSet, 0, 1});   // F2: vehicle
    p.bindings.push_back({{InputKind::Key, 0x70}, Output::LayerSet, 1, 0});
    p.bindings.push_back({{InputKind::Key, 0x71}, Output::LayerSet, 1, 1});
    m.setProfile(p);
    m.key(0x71, true, 0); m.key(0x71, false, 0);
    m.key(0x71, true, 0); m.key(0x71, false, 0);
    check(m.activeLayer() == 1, "SetLayer: pressing it twice stays on that layer (unlike a toggle)");
    m.key(0x70, true, 0); m.key(0x70, false, 0);
    check(m.activeLayer() == 0, "SetLayer to the base: back on foot");
    m.key(0x70, true, 0); m.key(0x70, false, 0);
    check(m.activeLayer() == 0, "and again: still on foot");
}

void wheel() {
    Profile p = defaultProfile();
    p.bindings.push_back({{InputKind::WheelUp, 0}, Output::DpadUp, 0, 0});
    p.bindings.push_back({{InputKind::WheelDown, 0}, Output::DpadDown, 0, 0});
    Mapper m(p);   // pulse 60 ms
    m.wheel(120, false, 0);
    check(m.state(1 * ms).buttons == CS::Up, "a wheel notch up presses its output");
    check(m.state(59 * ms).buttons == CS::Up, "for the pulse length");
    check(m.state(61 * ms).buttons == 0, "then releases it");
    check(!m.anythingHeld(), "nothing left held after a pulse");
    m.wheel(240, false, 200 * ms);   // two notches at once
    int presses = 0;
    bool was = false;
    for (int t = 200; t < 600; t += 4) {
        const bool now = m.state(t * ms).buttons == CS::Up;
        if (now && !was) ++presses;
        was = now;
    }
    check(presses == 2, "two notches: two separate presses with a release between");
    m.wheel(60, false, 700 * ms);
    check(m.state(701 * ms).buttons == 0, "half a notch (high-resolution wheel): nothing yet");
    m.wheel(60, false, 702 * ms);
    check(m.state(703 * ms).buttons == CS::Up, "the second half completes the notch");
    m.wheel(-120, false, 900 * ms);
    check(m.state(901 * ms).buttons == CS::Down, "a notch down presses its own output");
    for (int i = 0; i < 20; ++i) m.wheel(120, false, 1000 * ms);
    presses = 0; was = false;
    for (int t = 1000; t < 3000; t += 4) {
        const bool now = (m.state(t * ms).buttons & CS::Up) != 0;
        if (now && !was) ++presses;
        was = now;
    }
    check(presses == 4, "a fast spin queues at most four presses (no runaway scrolling)");
}

void mergeWithPad() {
    CS pad;
    pad.inputActive = true;
    pad.buttons = CS::Cross;
    pad.leftX = 10000;
    pad.r2 = 100;
    CS kbm;
    kbm.inputActive = true;
    kbm.buttons = CS::Circle;
    kbm.leftX = -32767;
    kbm.rightY = 2000;
    kbm.r2 = 0;
    kbm.l2 = 255;
    const auto out = merge(pad, kbm);
    check(out.buttons == (CS::Cross | CS::Circle), "merge: buttons from both");
    check(out.leftX == -32767, "merge: the larger stick deflection wins");
    check(out.rightY == 2000, "merge: keyboard right stick when the pad's is centered");
    check(out.r2 == 100 && out.l2 == 255, "merge: each trigger takes the larger value");
    CS inactive;
    inactive.buttons = CS::Triangle;   // stale values on an inactive pad
    inactive.leftX = 32767;
    const auto alone = merge(inactive, kbm);
    check(alone.inputActive && alone.buttons == CS::Circle && alone.leftX == -32767, "merge: an inactive pad contributes nothing");
    kbm.inputActive = false;
    check(merge(pad, kbm) == pad, "merge: keyboard and mouse off, the pad unchanged");
}

void wireFormat() {
    Mapper m;
    m.key('W', true, 0);
    m.key(kSpace, true, 0);
    m.mouseButton(1, true, 0);
    m.mouseMove(-80, 0, 0);
    const auto frame = gamepadFromController(m.state(1 * ms));
    check(frame.leftY == 32767, "on the wire, W is left stick up (the report's up is positive)");
    check((frame.buttons & BtnA) != 0, "on the wire, Space is A");
    check(frame.rightTrigger == 65535, "on the wire, left mouse is a full right trigger");
    check(frame.rightX < 0, "on the wire, mouse left is right stick left");
    const auto report = gamepadReport(1, 0, {frame});
    check(report.size() == 14 + 1 + 23, "one pad report is 38 bytes");
    m.releaseAll();
    const auto released = gamepadFromController(m.state(2 * ms));
    check(released == GamepadFrame{}, "released: the console gets an all-zero frame");
}

void names() {
    std::vector<Input> in;
    check(inputsFromName("w", in) && in.size() == 1 && in[0].code == 'W', "key names are case-insensitive");
    check(inputsFromName("Shift", in) && in.size() == 2, "Shift is either side");
    check(inputsFromName("F12", in) && in[0].code == 0x7B, "F12");
    check(inputsFromName("Mouse2", in) && in[0].kind == InputKind::MouseButton && in[0].code == 3, "Mouse2 is the right button, as in games");
    check(inputsFromName("MouseMiddle", in) && in[0].code == 2, "MouseMiddle");
    check(!inputsFromName("Banana", in), "unknown names are refused");
    Output o;
    check(outputFromName("rt", o) && o == Output::RightTrigger, "output names are case-insensitive");
    check(outputFromName("Start", o) && o == Output::Menu, "Start is Menu");
    check(inputName({InputKind::Key, 0xA0}) == "LShift" && inputName({InputKind::MouseButton, 3}) == "MouseRight", "names round-trip");
}

void profiles() {
    const char* good = R"({
      "format": "veyra-xbox-kbm", "version": 1, "name": "Test",
      // comments are allowed
      "_note": "ignored",
      "mouse": { "sensitivity": 1.5, "sensitivityY": 1.2, "antiDeadzone": 0.25, "windowMs": 8 },
      "keyboard": { "walkScale": 0.4 },
      "layers": [
        { "name": "On foot", "bindings": { "W": "LeftStickUp", "Shift": "LS", "MouseLeft": "RT",
                                           "CapsLock": "ToggleLayer:Vehicle", "Space": ["A", "RB"] } },
        { "name": "Vehicle", "bindings": { "W": "RT", "Q": null, "_x": "y" } }
      ]
    })";
    auto r = parseProfile(good);
    check(r.ok, "a valid profile loads");
    if (!r.ok) std::printf("  error: %s\n", r.error.c_str());
    check(r.profile.name == "Test" && r.profile.layerNames.size() == 2, "name and layers");
    check(r.profile.mouse.sensitivityX == 1.5 && r.profile.mouse.sensitivityY == 1.2, "sensitivity, then a per-axis override");
    check(r.profile.mouse.antiDeadzone == 0.25 && r.profile.mouse.windowMs == 8 && r.profile.keyboard.walkScale == 0.4, "settings");
    Mapper m(r.profile);
    m.key(kSpace, true, 0);
    check(m.state(1 * ms).buttons == (CS::Cross | CS::R1), "a list binds one key to several outputs");
    m.key(0xA1, true, 0);
    check((m.state(1 * ms).buttons & CS::L3) != 0, "\"Shift\" binds the right Shift too");
    m.releaseAll();
    m.key(kCaps, true, 0);
    m.key('W', true, 0);
    check(m.state(1 * ms).r2 == 255, "the loaded layer toggle works");

    const auto again = parseProfile(profileToJson(r.profile));
    check(again.ok && again.profile.bindings.size() == r.profile.bindings.size() && again.profile.layerNames == r.profile.layerNames,
          "save and load give the same profile");

    {
        const auto withLabels = parseProfile(profileToJson(labelled()));
        check(withLabels.ok && withLabels.profile.labels.size() == 3 && withLabels.profile.labels[1].at(Output::RightTrigger) == "Accelerate",
              "labels survive save and load");
        const auto odd = parseProfile(R"({"layers":[{"bindings":{},"labels":{"Jump":"x","A":"Jump"}}]})");
        check(odd.ok && !odd.warnings.empty() && odd.profile.labels[0].at(Output::A) == "Jump", "a label for an unknown input only warns");
    }

    auto bad = parseProfile(R"({"layers":[{"bindings":{"Banana":"A"}}]})");
    check(!bad.ok && bad.error.find("Banana") != std::string::npos, "unknown key: refused, and named");
    bad = parseProfile(R"({"layers":[{"bindings":{"W":"Jump"}}]})");
    check(!bad.ok && bad.error.find("Jump") != std::string::npos, "unknown controller input: refused, and named");
    bad = parseProfile(R"({"layers":[{"bindings":{"W":"ToggleLayer:Nope"}}]})");
    check(!bad.ok, "a toggle to a missing layer is refused");
    bad = parseProfile(R"({"layers":[]})");
    check(!bad.ok, "no layers: refused");
    bad = parseProfile("{ not json");
    check(!bad.ok && bad.error.find("JSON") != std::string::npos, "broken JSON: refused with a reason");
    auto clamped = parseProfile(R"({"mouse":{"antiDeadzone":5},"layers":[{"bindings":{}}]})");
    check(clamped.ok && clamped.profile.mouse.antiDeadzone == 0.9 && !clamped.warnings.empty(), "out-of-range values are clamped with a warning");
    auto unknown = parseProfile(R"({"mouse":{"sensitivy":2},"layers":[{"bindings":{}}]})");
    check(unknown.ok && !unknown.warnings.empty(), "a misspelled setting is reported");
}

bool loadsFile(const char* path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) { std::printf("FAIL: cannot open %s\n", path); return false; }
    std::stringstream text;
    text << in.rdbuf();
    const auto r = parseProfile(text.str());
    if (!r.ok) { std::printf("FAIL: %s: %s\n", path, r.error.c_str()); return false; }
    for (const auto& w : r.warnings) std::printf("warning: %s: %s\n", path, w.c_str());
    std::printf("loaded %s: \"%s\", %zu layers, %zu bindings\n", path, r.profile.name.c_str(), r.profile.layerNames.size(), r.profile.bindings.size());
    if (std::string(path).find("gta6") != std::string::npos) {
        // GTA 6 Default scheme, played through.
        Mapper m(r.profile);
        m.key(kLShift, true, 0); m.key('W', true, 0);
        auto s = m.state(1 * ms);
        check(s.buttons == CS::L3 && s.leftY == -32767, "gta6: Shift+W runs (LS click + stick up)");
        m.releaseAll();
        m.mouseButton(3, true, 0); m.mouseButton(1, true, 0);
        s = m.state(1 * ms);
        check(s.l2 == 255 && s.r2 == 255, "gta6 on foot: right mouse aims (LT), left mouse shoots (RT)");
        m.releaseAll();
        m.key(0x71, true, 0); m.key(0x71, false, 0);   // F2
        check(m.activeLayerName() == "Vehicle", "gta6: F2 switches to the vehicle layer");
        m.key('W', true, 0); m.key('A', true, 0); m.mouseButton(1, true, 0); m.key(kSpace, true, 0);
        s = m.state(1 * ms);
        check(s.r2 == 255 && s.leftX == -32767 && s.leftY == 0, "gta6 vehicle: W accelerates, A steers left");
        check(s.buttons == (CS::R1 | CS::Cross), "gta6 vehicle: left mouse shoots (RB), Space handbrake (A)");
        m.key('W', false, 0); m.key('A', false, 0); m.mouseButton(1, false, 0); m.key(kSpace, false, 0);
        m.key(0x70, true, 0); m.key(0x70, false, 0);   // F1
        check(m.activeLayer() == 0, "gta6: F1 returns on foot");
    }
    return r.warnings.empty();
}

} // namespace

int main(int argc, char** argv) {
    defaults();
    autoRepeat();
    normalize();
    mouseAlgorithm();
    mouseOverTime();
    mouseLatency();
    walkAndRightKeys();
    layers();
    legendRows();
    wheel();
    mergeWithPad();
    wireFormat();
    names();
    profiles();
    for (int i = 1; i < argc; ++i) check(loadsFile(argv[i]), "shipped profile loads without warnings");
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
