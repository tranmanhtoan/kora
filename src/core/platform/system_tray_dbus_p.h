#pragma once

#include "system_tray.h"
#include "app_identity.h"

#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QDBusVariant>

namespace Zalos::Core::Platform {

struct DbusMenuEvent {
    int id{0};
    QString eventId;
    QDBusVariant data;
    uint timestamp{0};
};
using DbusMenuEventList = QList<DbusMenuEvent>;

QDBusArgument& operator<<(QDBusArgument& arg, const SniPixmap& p);
const QDBusArgument& operator>>(const QDBusArgument& arg, SniPixmap& p);
QDBusArgument& operator<<(QDBusArgument& arg, const SniToolTip& t);
const QDBusArgument& operator>>(const QDBusArgument& arg, SniToolTip& t);
QDBusArgument& operator<<(QDBusArgument& arg, const DbusMenuLayoutItem& item);
const QDBusArgument& operator>>(const QDBusArgument& arg, DbusMenuLayoutItem& item);
QDBusArgument& operator<<(QDBusArgument& arg, const DbusMenuItemProps& props);
const QDBusArgument& operator>>(const QDBusArgument& arg, DbusMenuItemProps& props);
QDBusArgument& operator<<(QDBusArgument& arg, const DbusMenuRemovedProps& props);
const QDBusArgument& operator>>(const QDBusArgument& arg, DbusMenuRemovedProps& props);
QDBusArgument& operator<<(QDBusArgument& arg, const DbusMenuEvent& ev);
const QDBusArgument& operator>>(const QDBusArgument& arg, DbusMenuEvent& ev);

namespace Detail {

class StatusNotifierAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")
    Q_PROPERTY(QString Category READ category FINAL)
    Q_PROPERTY(QString Id READ id FINAL)
    Q_PROPERTY(QString Title READ title FINAL)
    Q_PROPERTY(QString Status READ status FINAL)
    Q_PROPERTY(quint32 WindowId READ windowId FINAL)
    Q_PROPERTY(bool ItemIsMenu READ itemIsMenu FINAL)
    Q_PROPERTY(QDBusObjectPath Menu READ menu FINAL)
    Q_PROPERTY(QString IconName READ iconName FINAL)
    Q_PROPERTY(Zalos::Core::Platform::SniPixmapList IconPixmap READ iconPixmap FINAL)
    Q_PROPERTY(QString IconThemePath READ iconThemePath FINAL)
    Q_PROPERTY(QString OverlayIconName READ overlayIconName FINAL)
    Q_PROPERTY(Zalos::Core::Platform::SniPixmapList OverlayIconPixmap READ overlayIconPixmap FINAL)
    Q_PROPERTY(QString AttentionIconName READ attentionIconName FINAL)
    Q_PROPERTY(Zalos::Core::Platform::SniPixmapList AttentionIconPixmap READ attentionIconPixmap FINAL)
    Q_PROPERTY(QString AttentionMovieName READ attentionMovieName FINAL)
    Q_PROPERTY(Zalos::Core::Platform::SniToolTip ToolTip READ toolTip FINAL)

public:
    explicit StatusNotifierAdaptor(SystemTrayController* owner);
    QString category() const { return QStringLiteral("Communications"); }
    QString id() const { return QStringLiteral(ZALOS_APP_SLUG); }
    QString title() const { return QStringLiteral(ZALOS_APP_NAME); }
    QString status() const { return QStringLiteral("Active"); }
    quint32 windowId() const { return 0; }
    bool itemIsMenu() const { return false; }
    QDBusObjectPath menu() const { return QDBusObjectPath(QStringLiteral("/MenuBar")); }
    QString iconName() const;
    Zalos::Core::Platform::SniPixmapList iconPixmap() const;
    QString iconThemePath() const;
    QString overlayIconName() const { return {}; }
    Zalos::Core::Platform::SniPixmapList overlayIconPixmap() const;
    QString attentionIconName() const { return {}; }
    Zalos::Core::Platform::SniPixmapList attentionIconPixmap() const { return {}; }
    QString attentionMovieName() const { return {}; }
    Zalos::Core::Platform::SniToolTip toolTip() const;

public Q_SLOTS:
    void Activate(int x, int y);
    void SecondaryActivate(int x, int y);
    void ContextMenu(int x, int y);
    void Scroll(int delta, const QString& orientation);
    void ProvideXdgActivationToken(const QString& token);

Q_SIGNALS:
    void NewTitle();
    void NewIcon();
    void NewOverlayIcon();
    void NewToolTip();
    void NewStatus(const QString& status);

private:
    SystemTrayController* m_owner{nullptr};
};

class DbusMenuAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")
    Q_PROPERTY(uint Version READ version FINAL)
    Q_PROPERTY(QString TextDirection READ textDirection FINAL)
    Q_PROPERTY(QString Status READ status FINAL)
    Q_PROPERTY(QStringList IconThemePath READ iconThemePath FINAL)

public:
    explicit DbusMenuAdaptor(SystemTrayController* owner);
    uint version() const { return 3u; }
    QString textDirection() const { return QStringLiteral("ltr"); }
    QString status() const { return QStringLiteral("normal"); }
    QStringList iconThemePath() const { return {}; }

public Q_SLOTS:
    uint GetLayout(int parentId, int recursionDepth, const QStringList& propertyNames,
                   Zalos::Core::Platform::DbusMenuLayoutItem& layout);
    Zalos::Core::Platform::DbusMenuItemPropsList GetGroupProperties(const QList<int>& ids,
                                                                    const QStringList& propertyNames);
    QDBusVariant GetProperty(int id, const QString& name);
    void Event(int id, const QString& eventId, const QDBusVariant& data, uint timestamp);
    QList<int> EventGroup(const Zalos::Core::Platform::DbusMenuEventList& events);
    bool AboutToShow(int id);
    void AboutToShowGroup(const QList<int>& ids, QList<int>& updatesNeeded, QList<int>& idErrors);

Q_SIGNALS:
    void ItemsPropertiesUpdated(const Zalos::Core::Platform::DbusMenuItemPropsList& updatedProps,
                                const Zalos::Core::Platform::DbusMenuRemovedPropsList& removedProps);
    void LayoutUpdated(uint revision, int parentId);
    void ItemActivationRequested(int id, uint timestamp);

private:
    SystemTrayController* m_owner{nullptr};
};

}

}

Q_DECLARE_METATYPE(Zalos::Core::Platform::SniPixmap)
Q_DECLARE_METATYPE(Zalos::Core::Platform::SniPixmapList)
Q_DECLARE_METATYPE(Zalos::Core::Platform::SniToolTip)
Q_DECLARE_METATYPE(Zalos::Core::Platform::DbusMenuLayoutItem)
Q_DECLARE_METATYPE(Zalos::Core::Platform::DbusMenuItemProps)
Q_DECLARE_METATYPE(Zalos::Core::Platform::DbusMenuItemPropsList)
Q_DECLARE_METATYPE(Zalos::Core::Platform::DbusMenuRemovedProps)
Q_DECLARE_METATYPE(Zalos::Core::Platform::DbusMenuRemovedPropsList)
Q_DECLARE_METATYPE(Zalos::Core::Platform::DbusMenuEvent)
Q_DECLARE_METATYPE(Zalos::Core::Platform::DbusMenuEventList)
