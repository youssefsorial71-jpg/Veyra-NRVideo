// SPDX-License-Identifier: GPL-3.0-only
#include "veyra/ui/XboxModel.h"
#include "veyra/ui/UiLanguage.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QSaveFile>
#include <QUrl>
#include <chrono>

#include "veyra/Log.h"
#include "veyra/xbox/KbmProfile.h"
#include "veyra/xbox/StreamApi.h"

namespace veyra::ui {
namespace {

QString qs(const std::string& text) { return QString::fromUtf8(text.data(), qsizetype(text.size())); }

QString describe(const std::exception& e) {
    if (const auto* service = dynamic_cast<const xbox::ServiceError*>(&e)) {
        const std::wstring xerr = xbox::describeXboxError(service->body);
        if (!xerr.empty()) return veyra::ui::i18n::text(xerr);
        if (service->status == 400 || service->status == 401 || service->status == 403) return QObject::tr("Xbox 登录已失效，请重新登录。");
        return QObject::tr("Xbox 服务返回错误（HTTP %1）。").arg(service->status);
    }
    if (dynamic_cast<const xbox::NetworkError*>(&e)) return QObject::tr("连不上 Xbox 服务，请检查网络。（%1）").arg(qs(e.what()));
    return QObject::tr("出错了：%1").arg(qs(e.what()));
}

QString powerText(const std::string& power) {
    if (power == "On") return QObject::tr("开机");
    if (power == "ConnectedStandby") return QObject::tr("睡眠（可唤醒）");
    if (power == "SystemUpdate") return QObject::tr("正在更新");
    if (power == "Off") return QObject::tr("关机");
    return qs(power);
}

QString typeText(const std::string& type) {
    if (type == "XboxSeriesX") return QStringLiteral("Xbox Series X");
    if (type == "XboxSeriesS") return QStringLiteral("Xbox Series S");
    if (type == "XboxOne") return QStringLiteral("Xbox One");
    if (type == "XboxOneS") return QStringLiteral("Xbox One S");
    if (type == "XboxOneX") return QStringLiteral("Xbox One X");
    return qs(type);
}

QString settingsPath() { return QString::fromStdWString((xbox::dataDirectory() / L"settings.json").wstring()); }

QString pathText(const std::filesystem::path& p) { return QString::fromStdWString(p.wstring()); }

// The shipped profiles (compiled in from config/xbox-kbm): copied into the profile folder when
// missing, and refreshed in its "shipped" subfolder so an edited copy can be compared or restored.
void installKbmProfiles(const std::filesystem::path& folder) {
    std::error_code ec;
    std::filesystem::create_directories(folder / L"shipped", ec);
    if (ec) { veyra::log::warn("xbox-kbm", "cannot create the profile folder: " + ec.message()); return; }
    const QDir shipped(QStringLiteral(":/xbox-kbm"));
    for (const QString& name : shipped.entryList({QStringLiteral("*.json")}, QDir::Files)) {
        QFile in(shipped.filePath(name));
        if (!in.open(QIODevice::ReadOnly)) continue;
        const QByteArray bytes = in.readAll();
        const auto write = [&](const std::filesystem::path& target) {
            QSaveFile out(pathText(target));
            if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size()) out.commit();
        };
        const auto readFile = [](const std::filesystem::path& p) {
            QFile f(pathText(p));
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        };
        const auto user = folder / name.toStdWString();
        const auto original = folder / L"shipped" / name.toStdWString();
        const QByteArray previous = readFile(original);
        if (previous != bytes) write(original);
        if (!std::filesystem::exists(user, ec)) {
            write(user);
        } else if (!previous.isEmpty() && previous != bytes && readFile(user) == previous) {
            // Never edited (still the previous shipped version): bring it up to date. Edited files stay.
            write(user);
            veyra::log::info("xbox-kbm", "updated the unedited shipped profile " + name.toStdString());
        }
    }
}

bool validProfileId(const QString& id) {
    return id.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive) && id.size() > 5 && id.size() < 120 && !id.contains('/') &&
           !id.contains('\\') && !id.contains(':') && !id.startsWith('.');
}

} // namespace

XboxModel::XboxModel(QObject* parent) : QObject(parent) {
    account_ = std::make_shared<xbox::Account>(xbox::makeWinHttpTransport(), xbox::dataDirectory() / L"account.bin");
}

XboxModel::~XboxModel() { cancel_ = true; }

void XboxModel::loadSettings() {
    QFile file(settingsPath());
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    lastId_ = o.value("lastConsole").toString();
    lastName_ = o.value("lastName").toString();
    gamepad_ = o.value("gamepad").toBool(true);
    softwareDecode_ = o.value("softwareDecode").toBool(false);
    keyboardMouse_ = o.value("keyboardMouse").toBool(false);
    kbmLegend_ = o.value("kbmLegend").toBool(true);
    const QString profile = o.value("kbmProfile").toString();
    // A file name inside the profile folder only.
    if (!profile.isEmpty() && !profile.contains('/') && !profile.contains('\\') && !profile.contains(':')) kbmProfile_ = profile;
}

void XboxModel::saveSettings() const {
    std::error_code ec;
    std::filesystem::create_directories(xbox::dataDirectory(), ec);
    QSaveFile file(settingsPath());
    if (!file.open(QIODevice::WriteOnly)) return;
    file.write(QJsonDocument(QJsonObject{{"lastConsole", lastId_}, {"lastName", lastName_}, {"gamepad", gamepad_}, {"softwareDecode", softwareDecode_},
                                         {"keyboardMouse", keyboardMouse_}, {"kbmProfile", kbmProfile_}, {"kbmLegend", kbmLegend_}}).toJson());
    file.commit();
}

QVariantMap XboxModel::state() const {
    return QVariantMap{
        {"signedIn", account_->signedIn()}, {"busy", busy_}, {"status", status_}, {"code", code_},
        {"verificationUri", verificationUri_}, {"signingIn", signingIn_}, {"selected", selected_}, {"gamepad", gamepad_},
        {"streaming", streamActive_}, {"stream", stream_}, {"lastLabel", lastName_}, {"softwareDecode", softwareDecode_},
        {"keyboardMouse", keyboardMouse_}, {"kbmProfile", kbmProfile_}, {"kbmProfiles", kbmProfiles_},
        {"kbmFolder", pathText(kbmDirectory())}, {"kbmLegend", kbmLegend_},
    };
}

void XboxModel::startJob(const QString& status, std::function<std::function<void()>(const std::atomic<bool>&)> work) {
    if (busy_) { status_ = tr("正在处理上一个操作，请稍候，或先点取消。"); emit changed(); return; }
    busy_ = true;
    cancel_ = false;
    status_ = status;
    emit changed();
    if (worker_.joinable()) worker_.join();
    worker_ = std::jthread([this, work = std::move(work)] {
        std::function<void()> done;
        try {
            done = work(cancel_);
        } catch (const std::exception& e) {
            const QString text = describe(e);
            done = [this, text] { status_ = text; };
        }
        QMetaObject::invokeMethod(this, [this, done = std::move(done)] {
            busy_ = false;
            if (done) done();
            emit changed();
        }, Qt::QueuedConnection);
    });
}

void XboxModel::cancel() {
    cancel_ = true;
    if (busy_) { status_ = tr("正在取消…"); emit changed(); }
}

std::filesystem::path XboxModel::kbmDirectory() { return xbox::dataDirectory() / L"kbm"; }

QString XboxModel::kbmProfilePath() const { return pathText(kbmDirectory() / kbmProfile_.toStdWString()); }

void XboxModel::refreshKbmProfiles() {
    installKbmProfiles(kbmDirectory());
    kbmProfiles_.clear();
    const QDir folder(pathText(kbmDirectory()));
    for (const QString& name : folder.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
        QFile file(folder.filePath(name));
        QString label = name, error;
        if (file.open(QIODevice::ReadOnly) && file.size() < 1024 * 1024) {
            const auto loaded = xbox::kbm::parseProfile(file.readAll().toStdString());
            if (loaded.ok) label = QString::fromStdString(loaded.profile.name) + QStringLiteral(" · ") + name;
            else error = QString::fromStdString(loaded.error);
        } else error = tr("无法读取");
        if (!error.isEmpty()) label = name + QStringLiteral(" · ") + tr("有错误");
        kbmProfiles_ << QVariantMap{{"id", name}, {"label", label}, {"error", error}};
    }
    emit changed();
}

QVariantMap XboxModel::readKbmProfile(const QString& id) const {
    QVariantMap out{{"ok", false}};
    if (!validProfileId(id)) { out["error"] = tr("方案名称无效"); return out; }
    QFile file(pathText(kbmDirectory() / id.toStdWString()));
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024) { out["error"] = tr("无法读取"); return out; }
    QJsonParseError err{};
    const auto doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        out["error"] = tr("这个文件不是控制界面能打开的格式（例如含有 // 注释），请用记事本修改：%1").arg(err.errorString());
        return out;
    }
    std::error_code ec;
    out["ok"] = true;
    out["doc"] = doc.object().toVariantMap();
    out["hasOriginal"] = std::filesystem::exists(kbmDirectory() / L"shipped" / id.toStdWString(), ec);
    return out;
}

QString XboxModel::saveKbmProfile(const QString& id, const QVariantMap& doc) {
    if (!validProfileId(id)) return tr("方案名称无效");
    const QByteArray text = QJsonDocument(QJsonObject::fromVariantMap(doc)).toJson(QJsonDocument::Indented);
    const auto checked = xbox::kbm::parseProfile(text.toStdString());
    if (!checked.ok) return QString::fromStdString(checked.error);
    std::error_code ec;
    std::filesystem::create_directories(kbmDirectory(), ec);
    QSaveFile out(pathText(kbmDirectory() / id.toStdWString()));
    if (!out.open(QIODevice::WriteOnly) || out.write(text) != text.size() || !out.commit()) return tr("无法写入方案文件");
    veyra::log::info("xbox-kbm", "saved profile " + id.toStdString() + " from the controls screen");
    refreshKbmProfiles();
    emit kbmProfileSaved(id);
    return {};
}

QString XboxModel::copyKbmProfile(const QString& id, const QString& name) {
    auto read = readKbmProfile(id);
    if (!read.value("ok").toBool()) return {};
    QString stem;
    for (const QChar c : name.trimmed())
        stem += (c.isLetterOrNumber() || c == '-' || c == '_') ? c.toLower() : QChar('-');
    while (stem.contains(QStringLiteral("--"))) stem.replace(QStringLiteral("--"), QStringLiteral("-"));
    stem = stem.left(60);
    if (stem.isEmpty() || stem == QStringLiteral("-")) stem = QStringLiteral("my-profile");
    std::error_code ec;
    QString newId = stem + QStringLiteral(".json");
    for (int n = 2; std::filesystem::exists(kbmDirectory() / newId.toStdWString(), ec) && n < 100; ++n)
        newId = stem + QStringLiteral("-%1.json").arg(n);
    QVariantMap doc = read.value("doc").toMap();
    doc["name"] = name.trimmed().isEmpty() ? newId : name.trimmed();
    if (!saveKbmProfile(newId, doc).isEmpty()) return {};
    set(QStringLiteral("kbmProfile"), newId);
    return newId;
}

QString XboxModel::restoreKbmProfile(const QString& id) {
    if (!validProfileId(id)) return tr("方案名称无效");
    QFile original(pathText(kbmDirectory() / L"shipped" / id.toStdWString()));
    if (!original.open(QIODevice::ReadOnly)) return tr("这个方案没有原始版本");
    const QByteArray bytes = original.readAll();
    QSaveFile out(pathText(kbmDirectory() / id.toStdWString()));
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) return tr("无法写入方案文件");
    veyra::log::info("xbox-kbm", "restored the original profile " + id.toStdString());
    refreshKbmProfiles();
    emit kbmProfileSaved(id);
    return {};
}

void XboxModel::openKbmFolder() {
    installKbmProfiles(kbmDirectory());
    QDesktopServices::openUrl(QUrl::fromLocalFile(pathText(kbmDirectory())));
}

void XboxModel::load() {
    if (!loaded_) { loadSettings(); loaded_ = true; }
    refreshKbmProfiles();   // the dialog opening picks up files added or edited since
    if (account_->signedIn() && consoles_.isEmpty()) refresh();
    emit changed();
}

void XboxModel::signIn() {
    signingIn_ = true;
    code_.clear();
    startJob(tr("正在向微软请求登录码…"), [this](const std::atomic<bool>& cancel) -> std::function<void()> {
        const xbox::DeviceCode code = account_->beginSignIn();
        const QString user = qs(code.userCode), uri = qs(code.verificationUri);
        QMetaObject::invokeMethod(this, [this, user, uri] {
            code_ = user;
            verificationUri_ = uri;
            status_ = tr("在手机或浏览器打开 %1，输入上面的登录码，用你的 Xbox（微软）账号登录。登录完成后这里会自动继续。").arg(uri);
            emit changed();
        }, Qt::QueuedConnection);
        int interval = code.intervalSeconds;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(code.expiresInSeconds);
        for (;;) {
            for (int i = 0; i < interval * 10; ++i) {
                if (cancel.load()) return [this] { signingIn_ = false; code_.clear(); status_ = tr("已取消登录。"); };
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            if (std::chrono::steady_clock::now() > deadline) return [this] { signingIn_ = false; code_.clear(); status_ = tr("登录码已过期，请重新点“登录”。"); };
            std::string detail;
            const xbox::SignInPoll result = account_->pollSignIn(code, &detail);
            if (result == xbox::SignInPoll::Pending) continue;
            if (result == xbox::SignInPoll::SlowDown) { interval += 5; continue; }
            if (result == xbox::SignInPoll::Done) break;
            const QString why = result == xbox::SignInPoll::Expired ? tr("登录码已过期，请重新点“登录”。")
                              : result == xbox::SignInPoll::Declined ? tr("登录被拒绝了。")
                              : tr("登录失败（%1）。").arg(qs(detail));
            return [this, why] { signingIn_ = false; code_.clear(); status_ = why; };
        }
        // Signed in: prove the streaming sign-in works and read the consoles straight away.
        const xbox::StreamingAccess access = account_->streamingAccess();
        const auto list = xbox::StreamApi(xbox::makeWinHttpTransport(&cancel), access.host, access.gsToken).consoles();
        QVariantList consoles;
        for (const auto& c : list)
            consoles << QVariantMap{{"id", qs(c.serverId)}, {"name", qs(c.name)}, {"type", typeText(c.consoleType)}, {"power", powerText(c.powerState)}};
        return [this, consoles] {
            signingIn_ = false;
            code_.clear();
            consoles_ = consoles;
            if (selected_.isEmpty() && !consoles_.isEmpty()) selected_ = consoles_.front().toMap().value("id").toString();
            status_ = consoles_.isEmpty() ? tr("已登录，但这个账号下没有找到主机。请在主机上用同一个账号登录，并在 设置 → 设备和连接 → 远程功能 里启用远程功能。")
                                          : tr("已登录。");
            emit notice(tr("已登录 Xbox"), false);
        };
    });
}

void XboxModel::openSignInPage() {
    QDesktopServices::openUrl(QUrl(verificationUri_.isEmpty() ? QStringLiteral("https://www.microsoft.com/link") : verificationUri_));
}

void XboxModel::signOut() {
    if (busy_) return;
    account_->signOut();
    consoles_.clear();
    selected_.clear();
    status_ = tr("已退出登录，本机保存的登录信息已删除。");
    emit changed();
}

void XboxModel::refresh() {
    if (!account_->signedIn()) { emit changed(); return; }
    startJob(tr("正在读取主机列表…"), [this](const std::atomic<bool>& cancel) -> std::function<void()> {
        const xbox::StreamingAccess access = account_->streamingAccess();
        const auto list = xbox::StreamApi(xbox::makeWinHttpTransport(&cancel), access.host, access.gsToken).consoles();
        QVariantList consoles;
        for (const auto& c : list)
            consoles << QVariantMap{{"id", qs(c.serverId)}, {"name", qs(c.name)}, {"type", typeText(c.consoleType)}, {"power", powerText(c.powerState)}};
        return [this, consoles] {
            consoles_ = consoles;
            bool known = false;
            for (const QVariant& c : std::as_const(consoles_)) known = known || c.toMap().value("id").toString() == selected_;
            if (!known) selected_ = consoles_.isEmpty() ? QString() : (lastId_.isEmpty() ? consoles_.front().toMap().value("id").toString() : lastId_);
            status_ = consoles_.isEmpty() ? tr("这个账号下没有找到主机。请在主机上用同一个账号登录，并启用远程功能。") : QString();
        };
    });
}

void XboxModel::select(const QString& id) {
    if (selected_ == id) return;
    selected_ = id;
    emit changed();
}

bool XboxModel::set(const QString& key, const QVariant& value) {
    if (key == "gamepad") { gamepad_ = value.toBool(); saveSettings(); emit changed(); return true; }
    if (key == "softwareDecode") { softwareDecode_ = value.toBool(); saveSettings(); emit changed(); return true; }
    if (key == "keyboardMouse") { keyboardMouse_ = value.toBool(); saveSettings(); emit changed(); return true; }
    if (key == "kbmLegend") { kbmLegend_ = value.toBool(); saveSettings(); emit changed(); return true; }
    if (key == "kbmProfile") {
        const QString name = value.toString();
        if (name.isEmpty() || name.contains('/') || name.contains('\\') || name.contains(':')) return false;
        kbmProfile_ = name;
        saveSettings();
        emit changed();
        return true;
    }
    return false;
}

bool XboxModel::launchConsole(const QString& id, const QString& name) {
    if (!account_->signedIn()) { status_ = tr("请先登录 Xbox 账号。"); emit changed(); return false; }
    if (!launch_ || id.isEmpty()) return false;
    Launch launch;
    launch.desc.account = account_;
    launch.desc.serverId = id.toStdString();
    launch.desc.consoleName = name.toStdString();
    // The session forwards controller input only when asked; keyboard and mouse arrive as controller input.
    launch.desc.gamepad = gamepad_ || keyboardMouse_;
    launch.desc.softwareDecode = softwareDecode_;
    launch.padForward = gamepad_;
    launch.keyboardMouse = keyboardMouse_;
    launch.kbmProfilePath = kbmProfilePath();
    launch.label = name.isEmpty() ? QStringLiteral("Xbox") : name;
    if (!launch_(std::move(launch))) { status_ = tr("无法开始串流，请查看日志。"); emit changed(); return false; }
    lastId_ = id;
    lastName_ = name;
    saveSettings();
    status_ = tr("正在连接主机…（主机在睡眠时唤醒需要一点时间）");
    emit changed();
    emit started();
    return true;
}

bool XboxModel::connectStream() {
    if (busy_) return false;
    QString name;
    for (const QVariant& c : std::as_const(consoles_)) if (c.toMap().value("id").toString() == selected_) name = c.toMap().value("name").toString();
    return launchConsole(selected_, name);
}

bool XboxModel::resumeLast() {
    if (!loaded_) { loadSettings(); loaded_ = true; }
    if (lastId_.isEmpty()) return false;
    return launchConsole(lastId_, lastName_);
}

void XboxModel::updateStream(bool active, const source::XboxStats& s) {
    QVariantMap now;
    if (active) {
        const char* names[] = {"idle", "starting", "connecting", "streaming", "ended", "failed"};
        now = QVariantMap{
            {"state", names[size_t(s.state)]}, {"message", veyra::ui::i18n::text(s.message)}, {"codec", "H.264"},
            {"hardware", s.hardwareDecode}, {"width", int(s.width)}, {"height", int(s.height)},
            {"receivedFps", s.receivedFps}, {"decodedFps", s.decodedFps}, {"videoMbps", s.videoMbps},
            {"decodeMs", s.decodeMs}, {"rttMs", s.rttMs}, {"dropped", double(s.dropped)},
            {"decodeErrors", double(s.decodeErrors)}, {"keyframes", double(s.keyframeRequests)},
        };
    }
    if (now == stream_ && active == streamActive_) return;
    stream_ = now;
    streamActive_ = active;
    emit changed();
}

} // namespace veyra::ui
