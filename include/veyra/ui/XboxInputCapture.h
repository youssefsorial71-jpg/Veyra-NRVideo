// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Keyboard and mouse capture for an Xbox stream: the same capture as a PC (Moonlight) stream (raw
// relative mouse, hidden cursor kept inside the window, keys taken before Qt sees them, released when
// the window loses the focus), but the input goes to a kbm::Mapper that turns it into a controller.
// The Xbox input timer reads the mapper; nothing here talks to the console.
//
// Hotkeys while captured (never sent to the console):
//   Ctrl+Alt+Shift+Z  release the keyboard and mouse (click the picture to capture again)
//   Ctrl+Alt+Shift+Q  end the stream
//   Ctrl+Alt+Shift+S  stream statistics
//   Ctrl+Alt+Shift+D  controller debug overlay
//   Ctrl+Alt+Shift+R  reload the keyboard-and-mouse profile
//   Ctrl+Alt+Shift+K  keyboard and mouse off (the pad keeps working)
// Not captured: the Windows key, Alt+Tab and Ctrl+Alt+Del. Losing the focus releases everything.
#include <QAbstractNativeEventFilter>
#include <QObject>
#include <windows.h>

#include <cstdint>

#include "veyra/moonlight/InputRouter.h"
#include "veyra/xbox/KbmMapper.h"

namespace veyra::ui {

class XboxInputCapture final : public QObject, public QAbstractNativeEventFilter, private moonlight::InputSink {
    Q_OBJECT
public:
    explicit XboxInputCapture(xbox::kbm::Mapper& mapper, QObject* parent = nullptr);
    ~XboxInputCapture() override;

    void setWindow(HWND topLevel) { window_ = topLevel; }
    bool captured() const { return captured_; }
    // False when it cannot start (no window, or the window is not in the foreground).
    bool capture(bool on);

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

    // Microseconds on the steady clock: the time base of every mapper event and state() call.
    static int64_t nowUs();

signals:
    void capturedChanged(bool captured);
    void releaseRequested();   // Ctrl+Alt+Shift+Z (capture already released)
    void quitRequested();      // Ctrl+Alt+Shift+Q
    void statsRequested();     // Ctrl+Alt+Shift+S
    void overlayRequested();   // Ctrl+Alt+Shift+D
    void reloadRequested();    // Ctrl+Alt+Shift+R
    void disableRequested();   // Ctrl+Alt+Shift+K (capture already released)

private:
    void key(uint32_t virtualKey, uint32_t scanCode, bool extended, bool down) override;
    void mouseMove(int dx, int dy) override;
    void mouseButton(int button, bool down) override;
    void scroll(int delta, bool horizontal) override;
    void clipToWindow();
    // Ctrl+Alt+Shift+D/R/K: handled here and swallowed with their key-up. True when consumed.
    bool ownHotkey(const MSG& msg);

    xbox::kbm::Mapper& mapper_;
    moonlight::InputRouter router_;
    HWND window_ = nullptr;
    bool captured_ = false;
    UINT swallowedUp_ = 0;
};

} // namespace veyra::ui
