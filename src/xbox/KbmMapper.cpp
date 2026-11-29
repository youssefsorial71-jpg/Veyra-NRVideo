// SPDX-License-Identifier: GPL-3.0-only
#include "veyra/xbox/KbmMapper.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>

namespace veyra::xbox::kbm {
namespace {

using CS = remoteplay::ControllerState;

// Windows virtual-key codes used here (no <windows.h> in this pure file).
constexpr uint32_t kVkShift = 0x10, kVkControl = 0x11, kVkMenu = 0x12;
constexpr uint32_t kVkLShift = 0xA0, kVkRShift = 0xA1, kVkLControl = 0xA2, kVkRControl = 0xA3, kVkLMenu = 0xA4, kVkRMenu = 0xA5;
constexpr uint32_t kRightShiftScan = 0x36;

constexpr int kWheelDelta = 120;
constexpr int kMaxPendingPulses = 4;
constexpr size_t kMaxSamples = 4096;

struct KeyName { const char* name; uint16_t vk; };
// The first name for a code is the one inputName() reports.
constexpr KeyName kKeyNames[] = {
    {"Space", 0x20}, {"Enter", 0x0D}, {"Return", 0x0D}, {"Escape", 0x1B}, {"Esc", 0x1B}, {"Tab", 0x09},
    {"Backspace", 0x08}, {"CapsLock", 0x14},
    {"LShift", kVkLShift}, {"LeftShift", kVkLShift}, {"RShift", kVkRShift}, {"RightShift", kVkRShift},
    {"LCtrl", kVkLControl}, {"LeftCtrl", kVkLControl}, {"RCtrl", kVkRControl}, {"RightCtrl", kVkRControl},
    {"LAlt", kVkLMenu}, {"LeftAlt", kVkLMenu}, {"RAlt", kVkRMenu}, {"RightAlt", kVkRMenu},
    {"Left", 0x25}, {"Up", 0x26}, {"Right", 0x27}, {"Down", 0x28},
    {"Insert", 0x2D}, {"Delete", 0x2E}, {"Home", 0x24}, {"End", 0x23}, {"PageUp", 0x21}, {"PageDown", 0x22},
    {"Numpad0", 0x60}, {"Numpad1", 0x61}, {"Numpad2", 0x62}, {"Numpad3", 0x63}, {"Numpad4", 0x64},
    {"Numpad5", 0x65}, {"Numpad6", 0x66}, {"Numpad7", 0x67}, {"Numpad8", 0x68}, {"Numpad9", 0x69},
    {"NumpadMultiply", 0x6A}, {"NumpadAdd", 0x6B}, {"NumpadSubtract", 0x6D}, {"NumpadDecimal", 0x6E}, {"NumpadDivide", 0x6F},
    {"Semicolon", 0xBA}, {"Equals", 0xBB}, {"Comma", 0xBC}, {"Minus", 0xBD}, {"Period", 0xBE}, {"Slash", 0xBF},
    {"Grave", 0xC0}, {"Backtick", 0xC0}, {"LBracket", 0xDB}, {"Backslash", 0xDC}, {"RBracket", 0xDD}, {"Quote", 0xDE},
};

struct OutputName { const char* name; Output output; };
// The first name for an output is the one outputName() reports.
constexpr OutputName kOutputNames[] = {
    {"A", Output::A}, {"B", Output::B}, {"X", Output::X}, {"Y", Output::Y},
    {"LB", Output::LeftBumper}, {"LeftBumper", Output::LeftBumper},
    {"RB", Output::RightBumper}, {"RightBumper", Output::RightBumper},
    {"LS", Output::LeftStickClick}, {"LeftStickClick", Output::LeftStickClick}, {"L3", Output::LeftStickClick},
    {"RS", Output::RightStickClick}, {"RightStickClick", Output::RightStickClick}, {"R3", Output::RightStickClick},
    {"View", Output::View}, {"Back", Output::View},
    {"Menu", Output::Menu}, {"Start", Output::Menu},
    {"Nexus", Output::Nexus}, {"Guide", Output::Nexus}, {"Xbox", Output::Nexus},
    {"DpadUp", Output::DpadUp}, {"DpadDown", Output::DpadDown}, {"DpadLeft", Output::DpadLeft}, {"DpadRight", Output::DpadRight},
    {"LT", Output::LeftTrigger}, {"LeftTrigger", Output::LeftTrigger},
    {"RT", Output::RightTrigger}, {"RightTrigger", Output::RightTrigger},
    {"LeftStickUp", Output::LeftStickUp}, {"LeftStickDown", Output::LeftStickDown},
    {"LeftStickLeft", Output::LeftStickLeft}, {"LeftStickRight", Output::LeftStickRight},
    {"RightStickUp", Output::RightStickUp}, {"RightStickDown", Output::RightStickDown},
    {"RightStickLeft", Output::RightStickLeft}, {"RightStickRight", Output::RightStickRight},
    {"Walk", Output::Walk},
};

bool equalNoCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

double clampFinite(double v, double lo, double hi, double fallback) {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}

Profile sanitized(Profile p) {
    const MouseSettings d;
    auto& m = p.mouse;
    m.countsPerSecondAtFull = clampFinite(m.countsPerSecondAtFull, 100, 1e6, d.countsPerSecondAtFull);
    m.sensitivityX = clampFinite(m.sensitivityX, 0.01, 100, d.sensitivityX);
    m.sensitivityY = clampFinite(m.sensitivityY, 0.01, 100, d.sensitivityY);
    m.curve = clampFinite(m.curve, 0.2, 5, d.curve);
    m.antiDeadzone = clampFinite(m.antiDeadzone, 0, 0.9, d.antiDeadzone);
    m.outerLimit = clampFinite(m.outerLimit, 0.1, 1, d.outerLimit);
    m.minimumSpeed = clampFinite(m.minimumSpeed, 0, 1e6, d.minimumSpeed);
    m.windowMs = clampFinite(m.windowMs, 1, 100, d.windowMs);
    const KeyboardSettings k;
    p.keyboard.walkScale = clampFinite(p.keyboard.walkScale, 0.05, 1, k.walkScale);
    p.keyboard.wheelPulseMs = clampFinite(p.keyboard.wheelPulseMs, 10, 500, k.wheelPulseMs);
    if (p.layerNames.empty()) p.layerNames.push_back("Base");
    if (p.layerNames.size() > kMaxLayers) p.layerNames.resize(kMaxLayers);
    p.labels.resize(p.layerNames.size());
    const auto layers = uint8_t(p.layerNames.size());
    std::erase_if(p.bindings, [layers](const Binding& b) {
        if (b.layer >= layers || b.output == Output::None || b.output >= Output::Count) return true;
        if ((b.output == Output::LayerToggle || b.output == Output::LayerHold) && (b.arg == 0 || b.arg >= layers)) return true;
        if (b.output == Output::LayerSet && b.arg >= layers) return true;
        return false;
    });
    return p;
}

uint32_t buttonBit(Output o) {
    switch (o) {
    case Output::A: return CS::Cross;
    case Output::B: return CS::Circle;
    case Output::X: return CS::Square;
    case Output::Y: return CS::Triangle;
    case Output::LeftBumper: return CS::L1;
    case Output::RightBumper: return CS::R1;
    case Output::LeftStickClick: return CS::L3;
    case Output::RightStickClick: return CS::R3;
    case Output::View: return CS::Share;
    case Output::Menu: return CS::Options;
    case Output::Nexus: return CS::PS;
    case Output::DpadUp: return CS::Up;
    case Output::DpadDown: return CS::Down;
    case Output::DpadLeft: return CS::Left;
    case Output::DpadRight: return CS::Right;
    default: return 0;
    }
}

int64_t magnitude2(int16_t x, int16_t y) { return int64_t(x) * x + int64_t(y) * y; }

// One direction's state while building a digital stick: held, and the latest press time.
struct Direction { bool held = false; int64_t since = 0; };
int axisFrom(const Direction& negative, const Direction& positive, bool lastPressedWins) {
    if (negative.held && positive.held) {
        if (!lastPressedWins) return 0;
        return positive.since >= negative.since ? 1 : -1;
    }
    return positive.held ? 1 : (negative.held ? -1 : 0);
}

} // namespace

Profile defaultProfile() {
    Profile p;
    p.name = "Default";
    const auto key = [&](uint16_t vk, Output o) { p.bindings.push_back({{InputKind::Key, vk}, o, 0, 0}); };
    const auto mouse = [&](uint16_t b, Output o) { p.bindings.push_back({{InputKind::MouseButton, b}, o, 0, 0}); };
    key('W', Output::LeftStickUp);
    key('A', Output::LeftStickLeft);
    key('S', Output::LeftStickDown);
    key('D', Output::LeftStickRight);
    key(0x20, Output::A);           // Space
    key('E', Output::B);
    key('R', Output::X);
    key('F', Output::Y);
    key('Q', Output::LeftBumper);
    key(kVkLShift, Output::LeftStickClick);
    key(0x1B, Output::Menu);        // Escape
    key(0x09, Output::View);        // Tab
    mouse(1, Output::RightTrigger);
    mouse(3, Output::LeftTrigger);
    mouse(2, Output::RightStickClick);
    return p;
}

uint32_t normalizeVirtualKey(uint32_t vk, uint32_t scanCode, bool extended) {
    switch (vk) {
    case kVkShift: return scanCode == kRightShiftScan ? kVkRShift : kVkLShift;
    case kVkControl: return extended ? kVkRControl : kVkLControl;
    case kVkMenu: return extended ? kVkRMenu : kVkLMenu;
    default: return vk;
    }
}

Stick mouseStick(double cx, double cy, const MouseSettings& s) {
    if (!std::isfinite(cx) || !std::isfinite(cy)) return {};
    if (std::hypot(cx, cy) <= s.minimumSpeed) return {};
    double nx = cx * s.sensitivityX / s.countsPerSecondAtFull;
    double ny = cy * s.sensitivityY / s.countsPerSecondAtFull;
    if (s.invertY) ny = -ny;
    const double m = std::hypot(nx, ny);
    if (!(m > 0)) return {};
    const double anti = std::clamp(s.antiDeadzone, 0.0, 0.9);
    const double outer = std::clamp(s.outerLimit, 0.1, 1.0);
    const double shaped = std::pow(std::min(m, 1.0), s.curve);
    const double out = std::min(anti + (1 - anti) * shaped, outer);
    return {nx / m * out, ny / m * out};
}

Stick digitalStick(int h, int v) {
    if (h != 0 && v != 0) {
        constexpr double d = 0.70710678118654752;
        return {h * d, v * d};
    }
    return {double(h), double(v)};
}

int16_t toAxis(double value) {
    if (!std::isfinite(value)) return 0;
    return int16_t(std::lround(std::clamp(value, -1.0, 1.0) * 32767.0));
}

remoteplay::ControllerState merge(const remoteplay::ControllerState& pad, const remoteplay::ControllerState& kbm) {
    if (!kbm.inputActive) return pad;
    remoteplay::ControllerState out = pad;
    out.inputActive = true;
    out.buttons = pad.inputActive ? (pad.buttons | kbm.buttons) : kbm.buttons;
    const auto padOr = [&](auto value) { return pad.inputActive ? value : decltype(value){}; };
    out.l2 = std::max(padOr(pad.l2), kbm.l2);
    out.r2 = std::max(padOr(pad.r2), kbm.r2);
    const int16_t plx = padOr(pad.leftX), ply = padOr(pad.leftY), prx = padOr(pad.rightX), pry = padOr(pad.rightY);
    if (magnitude2(kbm.leftX, kbm.leftY) > magnitude2(plx, ply)) { out.leftX = kbm.leftX; out.leftY = kbm.leftY; }
    else { out.leftX = plx; out.leftY = ply; }
    if (magnitude2(kbm.rightX, kbm.rightY) > magnitude2(prx, pry)) { out.rightX = kbm.rightX; out.rightY = kbm.rightY; }
    else { out.rightX = prx; out.rightY = pry; }
    return out;
}

Mapper::Mapper(Profile initial) : profile_(sanitized(std::move(initial))) {}

void Mapper::setProfile(Profile next) {
    releaseAll();
    profile_ = sanitized(std::move(next));
}

void Mapper::releaseInputs() {
    held_.clear();
    pulses_.clear();
    samples_.clear();
    wheelRemainder_[0] = wheelRemainder_[1] = 0;
    lastSpeedX_ = lastSpeedY_ = 0;
    lastMoveUs_ = 0;
    moveIntervalUs_ = 0;
}

void Mapper::releaseAll() {
    releaseInputs();
    toggledLayers_ = 0;
}

void Mapper::resolve(const Input& input, uint32_t mask, std::vector<const Binding*>& out) const {
    out.clear();
    for (int layer = int(kMaxLayers) - 1; layer >= 0; --layer) {
        if (!(mask & (1u << layer))) continue;
        for (const auto& b : profile_.bindings)
            if (b.layer == layer && b.input == input) out.push_back(&b);
        if (!out.empty()) return;
    }
}

uint32_t Mapper::activeMask() const {
    // Hold layers are resolved against the base and toggled layers only (no chains of holds).
    uint32_t mask = baseMask();
    std::vector<const Binding*> found;
    for (const auto& h : held_) {
        resolve(h.input, baseMask(), found);
        for (const auto* b : found) if (b->output == Output::LayerHold) mask |= 1u << b->arg;
    }
    return mask;
}

uint8_t Mapper::activeLayer() const {
    const uint32_t mask = activeMask();
    for (int layer = int(kMaxLayers) - 1; layer > 0; --layer)
        if (mask & (1u << layer)) return uint8_t(layer);
    return 0;
}

const std::string& Mapper::activeLayerName() const {
    const auto layer = activeLayer();
    return profile_.layerNames[std::min<size_t>(layer, profile_.layerNames.size() - 1)];
}

bool Mapper::anythingHeld() const {
    return !held_.empty() || std::any_of(pulses_.begin(), pulses_.end(), [](const Pulse& p) { return p.pressed; });
}

void Mapper::press(Input input, int64_t nowUs) {
    if (std::any_of(held_.begin(), held_.end(), [&](const Held& h) { return h.input == input; }))
        return;   // keyboard auto-repeat
    // Layer toggles act on the press, with the layers active just before it.
    uint32_t mask = baseMask();
    for (const auto& h : held_) {
        resolve(h.input, baseMask(), scratch_);
        for (const auto* b : scratch_) if (b->output == Output::LayerHold) mask |= 1u << b->arg;
    }
    resolve(input, mask, scratch_);
    for (const auto* b : scratch_) {
        if (b->output == Output::LayerToggle) toggledLayers_ ^= 1u << b->arg;
        else if (b->output == Output::LayerSet) toggledLayers_ = b->arg == 0 ? 0u : 1u << b->arg;
    }
    held_.push_back({input, nowUs});
}

void Mapper::release(Input input) {
    std::erase_if(held_, [&](const Held& h) { return h.input == input; });
}

void Mapper::key(uint32_t vk, bool down, int64_t nowUs) {
    if (vk == 0 || vk > 0xFE) return;
    const Input input{InputKind::Key, uint16_t(vk)};
    if (down) press(input, nowUs); else release(input);
}

void Mapper::mouseButton(int button, bool down, int64_t nowUs) {
    if (button < 1 || button > 5) return;
    const Input input{InputKind::MouseButton, uint16_t(button)};
    if (down) press(input, nowUs); else release(input);
}

void Mapper::wheel(int delta, bool horizontal, int64_t nowUs) {
    int& remainder = wheelRemainder_[horizontal ? 1 : 0];
    // A notch in the other direction discards a partial one (high-resolution wheels).
    if ((remainder > 0 && delta < 0) || (remainder < 0 && delta > 0)) remainder = 0;
    remainder += delta;
    const int notches = remainder / kWheelDelta;
    remainder -= notches * kWheelDelta;
    if (notches == 0) return;
    // Mouse wheel: positive is away from the user (up); horizontal wheel: positive is right.
    const InputKind kind = horizontal ? (notches > 0 ? InputKind::WheelRight : InputKind::WheelLeft)
                                      : (notches > 0 ? InputKind::WheelUp : InputKind::WheelDown);
    const Input input{kind, 0};
    auto it = std::find_if(pulses_.begin(), pulses_.end(), [&](const Pulse& p) { return p.input == input; });
    if (it == pulses_.end()) { pulses_.push_back({input, 0, nowUs, false}); it = std::prev(pulses_.end()); }
    // At most kMaxPendingPulses presses outstanding, counting one in progress.
    it->pending = std::min(kMaxPendingPulses - (it->pressed ? 1 : 0), it->pending + std::abs(notches));
    advancePulses(nowUs);
}

void Mapper::advancePulses(int64_t nowUs) {
    const auto length = int64_t(profile_.keyboard.wheelPulseMs * 1000.0);
    for (auto& p : pulses_) {
        if (nowUs < p.phaseUntilUs) continue;
        if (p.pressed) { p.pressed = false; p.phaseUntilUs = nowUs + length; }   // the gap between presses
        else if (p.pending > 0) { p.pressed = true; --p.pending; p.phaseUntilUs = nowUs + length; }
    }
    std::erase_if(pulses_, [&](const Pulse& p) { return !p.pressed && p.pending == 0 && nowUs >= p.phaseUntilUs; });
}

void Mapper::mouseMove(int dx, int dy, int64_t nowUs) {
    if (dx == 0 && dy == 0) return;
    // The mouse's report interval while it keeps moving (a pause longer than 50 ms starts over).
    if (lastMoveUs_ != 0 && nowUs > lastMoveUs_ && nowUs - lastMoveUs_ < 50000) {
        const double gap = double(nowUs - lastMoveUs_);
        moveIntervalUs_ = moveIntervalUs_ > 0 ? moveIntervalUs_ * 0.8 + gap * 0.2 : gap;
    }
    lastMoveUs_ = nowUs;
    samples_.push_back({nowUs, dx, dy});
    while (samples_.size() > kMaxSamples) samples_.pop_front();
}

remoteplay::ControllerState Mapper::state(int64_t nowUs) {
    advancePulses(nowUs);
    remoteplay::ControllerState s;
    s.inputActive = true;

    // Active layers: the base, toggled ones, and those held.
    uint32_t mask = baseMask();
    for (const auto& h : held_) {
        resolve(h.input, baseMask(), scratch_);
        for (const auto* b : scratch_) if (b->output == Output::LayerHold) mask |= 1u << b->arg;
    }

    std::array<Direction, 8> dir{};   // left up/down/left/right, right up/down/left/right
    bool walk = false;
    const auto apply = [&](const Input& input, int64_t since) {
        resolve(input, mask, scratch_);
        for (const auto* b : scratch_) {
            const Output o = b->output;
            if (const uint32_t bit = buttonBit(o)) { s.buttons |= bit; continue; }
            int index = -1;
            switch (o) {
            case Output::LeftTrigger: s.l2 = 255; break;
            case Output::RightTrigger: s.r2 = 255; break;
            case Output::Walk: walk = true; break;
            case Output::LeftStickUp: index = 0; break;
            case Output::LeftStickDown: index = 1; break;
            case Output::LeftStickLeft: index = 2; break;
            case Output::LeftStickRight: index = 3; break;
            case Output::RightStickUp: index = 4; break;
            case Output::RightStickDown: index = 5; break;
            case Output::RightStickLeft: index = 6; break;
            case Output::RightStickRight: index = 7; break;
            default: break;
            }
            if (index >= 0) {
                auto& d = dir[size_t(index)];
                d.since = d.held ? std::max(d.since, since) : since;
                d.held = true;
            }
        }
    };
    for (const auto& h : held_) apply(h.input, h.sinceUs);
    for (const auto& p : pulses_) if (p.pressed) apply(p.input, p.phaseUntilUs);

    const bool lpw = profile_.keyboard.lastPressedWins;
    Stick left = digitalStick(axisFrom(dir[2], dir[3], lpw), axisFrom(dir[0], dir[1], lpw));
    if (walk) { left.x *= profile_.keyboard.walkScale; left.y *= profile_.keyboard.walkScale; }
    const Stick keysRight = digitalStick(axisFrom(dir[6], dir[7], lpw), axisFrom(dir[4], dir[5], lpw));

    // Mouse: the average speed over the window. With no movement for a window, the stick is centered.
    const int64_t window = windowUs();
    while (!samples_.empty() && samples_.front().timeUs <= nowUs - window) samples_.pop_front();
    long sx = 0, sy = 0;
    for (const auto& sample : samples_) { sx += sample.dx; sy += sample.dy; }
    const double seconds = double(window) / 1e6;
    lastSpeedX_ = double(sx) / seconds;
    lastSpeedY_ = double(sy) / seconds;
    const Stick mouse = mouseStick(lastSpeedX_, lastSpeedY_, profile_.mouse);
    const Stick right = std::hypot(keysRight.x, keysRight.y) > std::hypot(mouse.x, mouse.y) ? keysRight : mouse;

    s.leftX = toAxis(left.x);
    s.leftY = toAxis(left.y);
    s.rightX = toAxis(right.x);
    s.rightY = toAxis(right.y);
    return s;
}

int64_t Mapper::windowUs() const {
    const double configured = profile_.mouse.windowMs * 1000.0;
    // At least 1.6 report intervals of this mouse, at most 100 ms.
    return int64_t(std::min(100000.0, std::max(configured, moveIntervalUs_ * 1.6)));
}

std::vector<Mapper::LegendRow> Mapper::legend() const {
    static constexpr Output order[] = {
        Output::A, Output::B, Output::X, Output::Y, Output::LeftBumper, Output::RightBumper,
        Output::LeftTrigger, Output::RightTrigger, Output::LeftStickClick, Output::RightStickClick,
        Output::View, Output::Menu, Output::Nexus,
        Output::DpadUp, Output::DpadDown, Output::DpadLeft, Output::DpadRight,
        Output::LeftStickUp, Output::LeftStickDown, Output::LeftStickLeft, Output::LeftStickRight,
        Output::RightStickUp, Output::RightStickDown, Output::RightStickLeft, Output::RightStickRight,
        Output::Walk, Output::LayerSet, Output::LayerToggle, Output::LayerHold,
    };
    const uint32_t mask = activeMask();
    // Every distinct input the profile mentions, in file order.
    std::vector<Input> inputs;
    for (const auto& b : profile_.bindings)
        if (std::find(inputs.begin(), inputs.end(), b.input) == inputs.end()) inputs.push_back(b.input);
    std::vector<LegendRow> rows;
    std::vector<const Binding*> found;
    for (const Output o : order) {
        const bool layered = o == Output::LayerSet || o == Output::LayerToggle || o == Output::LayerHold;
        for (uint8_t arg = 0; arg < (layered ? uint8_t(profile_.layerNames.size()) : uint8_t(1)); ++arg) {
            LegendRow row{o, arg, {}, {}};
            for (const auto& input : inputs) {
                resolve(input, mask, found);
                for (const auto* b : found)
                    if (b->output == o && (!layered || b->arg == arg)) { row.inputs.push_back(input); break; }
            }
            if (row.inputs.empty()) continue;
            if (!layered) {
                for (int layer = int(profile_.labels.size()) - 1; layer >= 0 && row.label.empty(); --layer) {
                    if (!(mask & (1u << layer))) continue;
                    const auto& map = profile_.labels[size_t(layer)];
                    if (const auto it = map.find(o); it != map.end()) row.label = it->second;
                }
            }
            rows.push_back(std::move(row));
        }
    }
    return rows;
}

const char* outputName(Output output) {
    if (output == Output::LayerToggle) return "ToggleLayer";
    if (output == Output::LayerHold) return "HoldLayer";
    if (output == Output::LayerSet) return "SetLayer";
    if (output == Output::Unbound) return "None";
    for (const auto& n : kOutputNames) if (n.output == output) return n.name;
    return "None";
}

std::string inputName(const Input& input) {
    switch (input.kind) {
    case InputKind::WheelUp: return "WheelUp";
    case InputKind::WheelDown: return "WheelDown";
    case InputKind::WheelLeft: return "WheelLeft";
    case InputKind::WheelRight: return "WheelRight";
    case InputKind::MouseButton:
        switch (input.code) {
        case 1: return "MouseLeft";
        case 2: return "MouseMiddle";
        case 3: return "MouseRight";
        case 4: return "MouseBack";
        case 5: return "MouseForward";
        default: return "Mouse?";
        }
    case InputKind::Key: break;
    }
    const uint16_t vk = input.code;
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, char(vk));
    if (vk >= 0x70 && vk <= 0x87) return "F" + std::to_string(vk - 0x70 + 1);
    for (const auto& n : kKeyNames) if (n.vk == vk) return n.name;
    char hex[8];
    static const char* digits = "0123456789ABCDEF";
    hex[0] = 'V'; hex[1] = 'K'; hex[2] = digits[(vk >> 4) & 15]; hex[3] = digits[vk & 15]; hex[4] = 0;
    return hex;
}

bool inputsFromName(std::string_view name, std::vector<Input>& out) {
    out.clear();
    const auto key = [&](uint16_t vk) { out.push_back({InputKind::Key, vk}); };
    if (name.size() == 1) {
        const char c = char(std::toupper(static_cast<unsigned char>(name[0])));
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) { key(uint16_t(c)); return true; }
        return false;
    }
    if ((name[0] == 'F' || name[0] == 'f') && name.size() <= 3) {
        int n = 0;
        for (size_t i = 1; i < name.size(); ++i) {
            if (!std::isdigit(static_cast<unsigned char>(name[i]))) { n = 0; break; }
            n = n * 10 + (name[i] - '0');
        }
        if (n >= 1 && n <= 24) { key(uint16_t(0x70 + n - 1)); return true; }
    }
    // Either side of a modifier.
    if (equalNoCase(name, "Shift")) { key(kVkLShift); key(kVkRShift); return true; }
    if (equalNoCase(name, "Ctrl") || equalNoCase(name, "Control")) { key(kVkLControl); key(kVkRControl); return true; }
    if (equalNoCase(name, "Alt")) { key(kVkLMenu); key(kVkRMenu); return true; }
    for (const auto& n : kKeyNames) if (equalNoCase(name, n.name)) { key(n.vk); return true; }
    // Mouse buttons. Numbered names follow games' convention: 1 left, 2 right, 3 middle, 4 back, 5 forward.
    struct MouseName { const char* name; uint16_t button; };
    static constexpr MouseName mice[] = {
        {"MouseLeft", 1}, {"Mouse1", 1}, {"LMB", 1},
        {"MouseRight", 3}, {"Mouse2", 3}, {"RMB", 3},
        {"MouseMiddle", 2}, {"Mouse3", 2}, {"MMB", 2},
        {"MouseBack", 4}, {"Mouse4", 4}, {"MouseForward", 5}, {"Mouse5", 5},
    };
    for (const auto& m : mice) if (equalNoCase(name, m.name)) { out.push_back({InputKind::MouseButton, m.button}); return true; }
    if (equalNoCase(name, "WheelUp")) { out.push_back({InputKind::WheelUp, 0}); return true; }
    if (equalNoCase(name, "WheelDown")) { out.push_back({InputKind::WheelDown, 0}); return true; }
    if (equalNoCase(name, "WheelLeft")) { out.push_back({InputKind::WheelLeft, 0}); return true; }
    if (equalNoCase(name, "WheelRight")) { out.push_back({InputKind::WheelRight, 0}); return true; }
    return false;
}

bool outputFromName(std::string_view name, Output& out) {
    for (const auto& n : kOutputNames) if (equalNoCase(name, n.name)) { out = n.output; return true; }
    return false;
}

} // namespace veyra::xbox::kbm
