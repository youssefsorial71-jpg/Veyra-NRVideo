// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Keyboard and mouse capture for an Xbox stream: the same capture as a PC (Moonlight) stream (raw
// relative mouse, hidden cursor kept inside the window, keys taken before Qt sees them, released when
// the window loses the focus), but the input goes to a kbm::Mapper that turns it into a controller.
// The bridge reads the mapper on its input timer, and right away when a key or button changes.
//
// Hotkeys while captured (never sent to the console):
//   Ctrl+Alt+Shift+Z  release the keyboard and mouse (click the picture to capture again)
//   Ctrl+Alt+Shift+Q  end the stream
//   Ctrl+Alt+Shift+S  stream statistics
//   Ctrl+Alt+Shift+D  controller debug overlay
//   Ctrl+Alt+Shift+H  key reminder
//   Ctrl+Alt+Shift+C  controls screen (releases the keyboard and mouse)
//   Ctrl+Alt+Shift+R  reload the keyboard-and-mouse profile
//   Ctrl+Alt+Shift+K  keyboard and mouse off (the pad keeps working)
// Not captured: the Windows key, Alt+Tab and Ctrl+Alt+Del. Losing the focus releases everything.
//
// Listening (the controls screen asking "press a key"): while not captured, the next key press in the
// window is reported by name and kept from the UI, so Esc, Tab or Alt can be bound too.
#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QString>
#include <windows.h>

#include <cstdint>
#include <functional>

#include "veyra/moonlight/InputRouter.h"
#include "veyra/xbox/KbmMapper.h"

namespace veyra::ui {

class XboxInputCapture final : public QObject, public QAbstractNativeEventFilter, private moonlight::InputSink {
    Q_OBJECT
public:
    explicit XboxInputCapture(xbox::kbm::Mapper& mapper, QObject* parent = nullptr);
    ~XboxInputCapture() override;

    void setWindow(HWND topLevel) { window_ = topLevel; }
    HWND window() const { return window_; }
    bool captured() const { return captured_; }
    // False when it cannot start (no window, or the window is not in the foreground). `reason` is logged.
    bool capture(bool on, const char* reason = "requested");
    void listen(bool on);
    bool listening() const { return listening_; }
    // Called after a key, mouse button or wheel change while captured, so the controller state goes out
    // at once instead of on the next timer tick (mouse movement waits for the tick: it is averaged anyway).
    void setOnInput(std::function<void()> onInput) { onInput_ = std::move(onInput); }

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

    // Microseconds on the steady clock: the time base of every mapper event and state() call.
    static int64_t nowUs();

signals:
    void capturedChanged(bool captured);
    void releaseRequested();   // Ctrl+Alt+Shift+Z (capture already released)
    void quitRequested();      // Ctrl+Alt+Shift+Q
    void statsRequested();     // Ctrl+Alt+Shift+S
    void overlayRequested();   // Ctrl+Alt+Shift+D
    void legendRequested();    // Ctrl+Alt+Shift+H
    void controlsRequested();  // Ctrl+Alt+Shift+C (capture already released)
    void reloadRequested();    // Ctrl+Alt+Shift+R
    void disableRequested();   // Ctrl+Alt+Shift+K (capture already released)
    void keyHeard(const QString& name);   // listening: the key pressed, by profile name ("LShift", "F2")

private:
    void key(uint32_t virtualKey, uint32_t scanCode, bool extended, bool down) override;
    void mouseMove(int dx, int dy) override;
    void mouseButton(int button, bool down) override;
    void scroll(int delta, bool horizontal) override;
    void clipToWindow();
    void changed() { if (onInput_) onInput_(); }
    // Ctrl+Alt+Shift+D/H/C/R/K: handled here and swallowed with their key-up. True when consumed.
    bool ownHotkey(const MSG& msg);
    bool listenMessage(const MSG& msg);

    xbox::kbm::Mapper& mapper_;
    moonlight::InputRouter router_;
    std::function<void()> onInput_;
    HWND window_ = nullptr;
    bool captured_ = false;
    bool listening_ = false;
    UINT swallowedUp_ = 0;
};

} // namespace veyra::ui
