#pragma once

#include <QtQml/qqmlregistration.h>

#include <QDeadlineTimer>
#include <QFileSystemWatcher>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include <functional>
#include <memory>
#include <optional>

class QImage;
class QLockFile;

namespace Zalos::Core::Platform {

struct AccountEntry {
    QString id;
    QString uid;
    QString name;
    QString avatar;
    QString label;
    QString color;
    qint64 picture{0};
    int unread{0};
    bool open{false};

    QString title() const { return label.isEmpty() ? name : label; }
    bool operator==(const AccountEntry&) const = default;
};

struct AccountList {
    QList<AccountEntry> accounts;
    QString last;
    bool pick{false};

    bool operator==(const AccountList&) const = default;
};

struct AccountStart {
    QString profile;
    bool pick{false};
    bool openOthers{false};
};

class AccountProfiles : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QVariantList others READ others NOTIFY changed FINAL)
    Q_PROPERTY(QVariantList all READ all NOTIFY changed FINAL)
    Q_PROPERTY(bool several READ several NOTIFY changed FINAL)
    Q_PROPERTY(int unreadElsewhere READ unreadElsewhere NOTIFY changed FINAL)
    Q_PROPERTY(bool canAdd READ canAdd NOTIFY changed FINAL)
    Q_PROPERTY(QString title READ title NOTIFY changed FINAL)
    Q_PROPERTY(QString color READ color NOTIFY changed FINAL)
    Q_PROPERTY(bool pickAtStart READ pickAtStart WRITE setPickAtStart NOTIFY changed FINAL)
    Q_PROPERTY(QString removing READ removing NOTIFY removingChanged FINAL)
    Q_PROPERTY(bool closingOthers READ closingOthers NOTIFY closingOthersChanged FINAL)
    Q_PROPERTY(QStringList palette READ palette CONSTANT FINAL)
    Q_PROPERTY(int maxLabelLength READ maxLabelLength CONSTANT FINAL)
    Q_PROPERTY(bool canMakeShortcut READ canMakeShortcut CONSTANT FINAL)

public:
    static constexpr int kMaxAccounts = 8;

    static inline AccountProfiles* s_instance = nullptr;

    explicit AccountProfiles(QObject* parent = nullptr);
    AccountProfiles(const QString& directory, const QString& ownId, QObject* parent = nullptr);
    ~AccountProfiles() override;

    static QString sharedDirectory();
    static std::optional<QString> fromArguments(int argc, char* argv[]);
    static QStringList argumentsFor(const QString& id);
    static AccountStart chooseStart(const QString& directory, bool quiet, const std::function<bool(const QString&)>& running);
    static bool isRunning(const QString& id);
    static bool severalAllowed();

    void setLauncher(std::function<bool(const QStringList& arguments)> launcher) { m_launcher = std::move(launcher); }

    QVariantList others() const { return rows(false); }
    QVariantList all() const { return rows(true); }
    bool several() const;
    int unreadElsewhere() const;
    bool canAdd() const;
    QString ownId() const { return m_ownId; }
    QString ownName() const;
    QString title() const;
    QString color() const;
    QString picturePath() const;
    QString iconPath() const;
    bool pickAtStart() const { return m_list.pick; }
    void setPickAtStart(bool pick);
    QString removing() const { return m_removing; }
    bool closingOthers() const { return m_closingOthers; }
    static QStringList palette();
    static int maxLabelLength() { return 40; }
    static bool canMakeShortcut();

    Q_INVOKABLE void open(const QString& id);
    Q_INVOKABLE void openOnly(const QString& id);
    Q_INVOKABLE void add();
    Q_INVOKABLE void decorate(const QString& id, const QString& label, const QString& color);
    Q_INVOKABLE bool makeShortcut(const QString& id) const;
    Q_INVOKABLE void remove(const QString& id);
    Q_INVOKABLE void setOpen(bool open);

    void signedIn(const QString& uid, const QString& name, const QString& avatar);
    void signedOut();
    void setPicture(const QImage& picture);
    void setUnread(int unread);
    void used();
    void startOthers();
    void quitOthers() const;
    void closeOthers(int timeoutMs);
    bool leadsUpdates();

signals:
    void changed();
    void removingChanged();
    void removed(bool done);
    void closingOthersChanged();
    void othersClosed();
    void alreadySignedIn(const QString& name);

private:
    const AccountEntry* find(const QString& id) const;
    QVariantList rows(bool withOwn) const;
    bool launch(const QString& id, const QStringList& more = {});
    void copyPreferences(const QString& id) const;
    void finishRemoving();
    void finishClosing();
    bool edit(const std::function<void(AccountList&)>& change);
    void adopt(AccountList list);
    void save();

    QString m_directory;
    QString m_file;
    QString m_ownId;
    AccountEntry m_own;
    bool m_dirty{false};
    AccountList m_list;
    QString m_removing;
    int m_removeTries{0};
    bool m_closingOthers{false};
    QDeadlineTimer m_closeBy;
    QTimer m_close;
    QFileSystemWatcher m_watcher;
    QTimer m_reload;
    QTimer m_save;
    QTimer m_remove;
    std::unique_ptr<QLockFile> m_lead;
    std::function<bool(const QStringList&)> m_launcher;
};

}
