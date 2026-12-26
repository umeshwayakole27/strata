#pragma once
#include <QDBusConnection>
#include <QDBusMessage>
#include <QString>
namespace ipc
{
constexpr auto path = "/Strata";
constexpr auto iface = "org.stratawm.Control1";
inline QDBusMessage request(QString action, QString screen = {})
{
    auto msg = QDBusMessage::createMethodCall("org.kde.KWin", path, iface, "Command");
    return msg << action << screen;
}
} // namespace ipc
