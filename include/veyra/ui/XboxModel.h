// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The "Xbox 串流" side of the UI (unofficial): Microsoft device-code sign-in, the consoles on the account,
// and starting a stream. Network work runs on worker threads and reports back on the UI thread.
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <thread>

#include "veyra/source/XboxSessionSource.h"
#include "veyra/xbox/Account.h"

namespace veyra::ui {

class XboxModel final : public QObject {
    Q_OBJECT
    // {signedIn, busy, status, code, verificationUri, selected, gamepad, streaming, stream{...}, lastLabel,
    //  keyboardMouse, kbmProfile, kbmProfiles[{id, label, error}], kbmFolder, kbmLegend}
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
    // [{id, name, type, power, selected}]
    Q_PROPERTY(QVariantList consoles READ consoles NOTIFY changed)
public:
    struct Launch {
        source::XboxConnectDesc desc;
        QString label;
        bool padForward = true;       // the PC's controller goes to the console
        bool keyboardMouse = false;   // keyboard and mouse as a controller
        QString kbmProfilePath;       // the profile file to load (empty: the built-in default)
    };
    using LaunchFn = std::function<bool(Launch)>;

    explicit XboxModel(QObject* parent = nullptr);
    ~XboxModel() override;

    void setLaunchHandler(LaunchFn handler) { launch_ = std::move(handler); }
    void updateStream(bool active, const source::XboxStats& stats);

    QVariantMap state() const;
    QVariantList consoles() const { return consoles_; }

    Q_INVOKABLE void load();
    Q_INVOKABLE void signIn();
    Q_INVOKABLE void openSignInPage();
    Q_INVOKABLE void signOut();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void select(const QString& id);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE bool connectStream();
    Q_INVOKABLE bool resumeLast();
    Q_INVOKABLE bool set(const QString& key, const QVariant& value);
    // Keyboard and mouse profiles: rescan the folder, open it in Explorer.
    Q_INVOKABLE void refreshKbmProfiles();
    Q_INVOKABLE void openKbmFolder();
    // The controls screen. id is a file name in the profile folder ("gta6.json").
    // read: {ok, error, doc (the file as an object), hasOriginal (a shipped original exists)}.
    Q_INVOKABLE QVariantMap readKbmProfile(const QString& id) const;
    // Checks the profile as the stream would load it, then writes it. Returns the problem, or "" when saved.
    Q_INVOKABLE QString saveKbmProfile(const QString& id, const QVariantMap& doc);
    // Copies a profile under a new name; returns the new id, or "" when it could not be written.
    Q_INVOKABLE QString copyKbmProfile(const QString& id, const QString& name);
    // Puts the shipped original back over an edited shipped profile. Returns the problem, or "".
    Q_INVOKABLE QString restoreKbmProfile(const QString& id);
    bool kbmLegendVisible() const { return kbmLegend_; }
    // %LOCALAPPDATA%\Veyra\xbox\kbm. The shipped profiles are copied in when missing (never over an
    // edited file); fresh copies of them are always kept in its "shipped" subfolder.
    static std::filesystem::path kbmDirectory();
    QString kbmProfilePath() const;

    QString lastLabel() const { return lastName_; }

signals:
    void changed();
    void started();
    void notice(const QString& text, bool isError);
    void kbmProfileSaved(const QString& id);

private:
    void startJob(const QString& status, std::function<std::function<void()>(const std::atomic<bool>&)> work);
    void loadSettings();
    void saveSettings() const;
    bool launchConsole(const QString& id, const QString& name);

    LaunchFn launch_;
    std::shared_ptr<xbox::Account> account_;
    QVariantList consoles_;
    QString selected_, status_, code_, verificationUri_, lastId_, lastName_;
    bool busy_ = false, gamepad_ = true, softwareDecode_ = false, loaded_ = false, streamActive_ = false, signingIn_ = false;
    bool keyboardMouse_ = false, kbmLegend_ = true;
    QString kbmProfile_ = QStringLiteral("gta6.json");
    QVariantList kbmProfiles_;
    QVariantMap stream_;
    std::atomic<bool> cancel_{false};
    std::jthread worker_;
};

} // namespace veyra::ui
