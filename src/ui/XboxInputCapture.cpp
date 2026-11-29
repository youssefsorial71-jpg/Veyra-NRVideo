// SPDX-License-Identifier: GPL-3.0-only
#include "veyra/ui/XboxInputCapture.h"

#include <QCoreApplication>
#include <QGuiApplication>

#include <chrono>
#include <string>

#include "veyra/Log.h"

namespace veyra::ui {

int64_t XboxInputCapture::nowUs() {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

XboxInputCapture::XboxInputCapture(xbox::kbm::Mapper& mapper, QObject* parent)
    : QObject(parent), mapper_(mapper), router_(*this) {
    QCoreApplication::instance()->installNativeEventFilter(this);
    // Focus lost (Alt+Tab, another window on top): give the keyboard and mouse back at once.
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state != Qt::ApplicationActive) {
            if (captured_) capture(false, "application inactive");
            listen(false);
        }
    });
}

XboxInputCapture::~XboxInputCapture() {
    onInput_ = nullptr;   // the bridge is being torn down: nothing to send to
    capture(false, "shutdown");
    if (auto* app = QCoreApplication::instance()) app->removeNativeEventFilter(this);
}

bool XboxInputCapture::capture(bool on, const char* reason) {
    if (on == captured_) return true;
    if (on) {
        if (!window_ || GetForegroundWindow() != window_) return false;
        RAWINPUTDEVICE device{0x01, 0x02, 0, window_};   // generic desktop / mouse
        if (!RegisterRawInputDevices(&device, 1, sizeof(device))) {
            veyra::log::warn("xbox-kbm", "RegisterRawInputDevices failed; keyboard and mouse capture not started");
            return false;
        }
        listening_ = false;
        captured_ = true;
        swallowedUp_ = 0;
        router_.reset();
        mapper_.releaseInputs();
        clipToWindow();
        SetCursor(nullptr);
        veyra::log::info("xbox-kbm", std::string("keyboard and mouse captured (") + reason + ")");
    } else {
        captured_ = false;
        RAWINPUTDEVICE device{0x01, 0x02, RIDEV_REMOVE, nullptr};
        RegisterRawInputDevices(&device, 1, sizeof(device));
        ClipCursor(nullptr);
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        router_.reset();
        // Nothing stays pressed on the console: the next input tick sends the pad alone (or nothing).
        mapper_.releaseInputs();
        changed();
        veyra::log::info("xbox-kbm", std::string("keyboard and mouse released (") + reason + ")");
    }
    emit capturedChanged(captured_);
    return true;
}

void XboxInputCapture::listen(bool on) {
    if (on && captured_) return;
    listening_ = on;
}

void XboxInputCapture::clipToWindow() {
    RECT client{};
    if (!window_ || !GetClientRect(window_, &client)) return;
    POINT topLeft{client.left, client.top}, bottomRight{client.right, client.bottom};
    ClientToScreen(window_, &topLeft);
    ClientToScreen(window_, &bottomRight);
    const RECT screen{topLeft.x, topLeft.y, bottomRight.x, bottomRight.y};
    ClipCursor(&screen);
}

bool XboxInputCapture::ownHotkey(const MSG& msg) {
    const bool down = msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN;
    const bool up = msg.message == WM_KEYUP || msg.message == WM_SYSKEYUP;
    if (!down && !up) return false;
    const auto vk = UINT(msg.wParam);
    if (up) {
        if (swallowedUp_ != 0 && swallowedUp_ == vk) { swallowedUp_ = 0; return true; }
        return false;
    }
    if (vk != 'D' && vk != 'H' && vk != 'C' && vk != 'R' && vk != 'K') return false;
    const bool all = (GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_MENU) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000);
    if (!all) return false;
    if ((msg.lParam >> 30) & 1) return true;   // auto-repeat of a hotkey already handled
    swallowedUp_ = vk;
    // The modifiers already went to the mapper as key presses; drop them so nothing stays held.
    mapper_.releaseInputs();
    changed();
    switch (vk) {
    case 'D': emit overlayRequested(); break;
    case 'H': emit legendRequested(); break;
    case 'R': emit reloadRequested(); break;
    case 'C': capture(false, "controls screen"); emit controlsRequested(); break;
    default: capture(false, "keyboard and mouse turned off"); emit disableRequested(); break;
    }
    return true;
}

bool XboxInputCapture::listenMessage(const MSG& msg) {
    if (msg.message != WM_KEYDOWN && msg.message != WM_SYSKEYDOWN) {
        // Keep the key-up of a listened key away from the UI too (Alt's would open the window menu).
        if ((msg.message == WM_KEYUP || msg.message == WM_SYSKEYUP) && swallowedUp_ != 0 && swallowedUp_ == UINT(msg.wParam)) {
            swallowedUp_ = 0;
            return true;
        }
        return false;
    }
    if (!listening_) return false;
    const auto vk = UINT(msg.wParam);
    if (vk == VK_LWIN || vk == VK_RWIN || vk == VK_APPS) return false;
    if ((msg.lParam >> 30) & 1) return true;   // auto-repeat
    const auto scan = uint32_t((msg.lParam >> 16) & 0xFF);
    const bool extended = ((msg.lParam >> 24) & 1) != 0;
    const uint32_t normalized = xbox::kbm::normalizeVirtualKey(vk, scan, extended);
    swallowedUp_ = vk;
    emit keyHeard(QString::fromStdString(xbox::kbm::inputName({xbox::kbm::InputKind::Key, uint16_t(normalized)})));
    return true;
}

bool XboxInputCapture::nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) {
    // Listening ends at the key press; its key-up (swallowedUp_) is still kept from the UI.
    if ((!captured_ && !listening_ && swallowedUp_ == 0) || eventType != "windows_generic_MSG") return false;
    const MSG* msg = static_cast<const MSG*>(message);
    if (!msg->hwnd || GetAncestor(msg->hwnd, GA_ROOT) != window_) return false;

    if (!captured_) {
        const bool consumed = listenMessage(*msg);
        if (consumed && result) *result = 0;
        return consumed;
    }

    switch (msg->message) {
    case WM_INPUT: {
        alignas(8) BYTE buffer[128];
        UINT size = sizeof(buffer);
        const UINT got = GetRawInputData(reinterpret_cast<HRAWINPUT>(msg->lParam), RID_INPUT, buffer, &size, sizeof(RAWINPUTHEADER));
        if (got != UINT(-1)) {
            const auto* raw = reinterpret_cast<const RAWINPUT*>(buffer);
            if (raw->header.dwType == RIM_TYPEMOUSE && (raw->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0)
                router_.rawMouse(raw->data.mouse.lLastX, raw->data.mouse.lLastY);
        }
        if (result) *result = 0;
        return true;
    }
    case WM_SETCURSOR:
        SetCursor(nullptr);
        if (result) *result = TRUE;
        return true;
    case WM_SIZE: case WM_MOVE:
        clipToWindow();
        return false;   // the UI still needs the resize
    case WM_ACTIVATE:
        if (LOWORD(msg->wParam) == WA_INACTIVE) capture(false, "window deactivated");
        return false;
    case WM_KILLFOCUS: {
        // Focus moving between Veyra's own windows (its video and UI surfaces) is not a focus loss.
        const auto next = reinterpret_cast<HWND>(msg->wParam);
        if (!next || GetAncestor(next, GA_ROOT) != window_) capture(false, "focus lost");
        return false;
    }
    default:
        break;
    }

    if (ownHotkey(*msg)) {
        if (result) *result = 0;
        return true;
    }
    const bool consumed = router_.message(msg->message, msg->wParam, msg->lParam);
    if (consumed && result) *result = 0;
    if (const auto reserved = router_.takeReserved(); reserved != moonlight::Reserved::None) {
        mapper_.releaseInputs();   // the hotkey's modifiers were pressed on the controller; let go of them
        changed();
        switch (reserved) {
        case moonlight::Reserved::ReleaseCapture: capture(false, "Ctrl+Alt+Shift+Z"); emit releaseRequested(); break;
        case moonlight::Reserved::Quit: capture(false, "Ctrl+Alt+Shift+Q"); emit quitRequested(); break;
        case moonlight::Reserved::ToggleStats: emit statsRequested(); break;
        case moonlight::Reserved::None: break;
        }
    }
    return consumed;
}

void XboxInputCapture::key(uint32_t virtualKey, uint32_t scanCode, bool extended, bool down) {
    mapper_.key(xbox::kbm::normalizeVirtualKey(virtualKey, scanCode, extended), down, nowUs());
    changed();
}
void XboxInputCapture::mouseMove(int dx, int dy) { mapper_.mouseMove(dx, dy, nowUs()); }
void XboxInputCapture::mouseButton(int button, bool down) { mapper_.mouseButton(button, down, nowUs()); changed(); }
void XboxInputCapture::scroll(int delta, bool horizontal) { mapper_.wheel(delta, horizontal, nowUs()); changed(); }

} // namespace veyra::ui
