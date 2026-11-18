#ifndef LISTENADDRESS_H
#define LISTENADDRESS_H

#include <QHostAddress>
#include <QString>

// Bind address for wfview's unauthenticated control servers (rigctld, TCI).
//
// These servers accept commands that tune, key and power off the radio without any
// login, so by default they only listen on this computer. The "ControlListenAddress"
// setting can widen that:
//   empty or "127.0.0.1"  this computer only (default)
//   "0.0.0.0" or "any"    all network interfaces
//   any other IP address  that interface only
// An address that does not parse falls back to this computer only.
namespace listenAddress {

inline QHostAddress fromSetting(const QString& setting, bool* valid = nullptr)
{
    const QString value = setting.trimmed();
    if (valid != nullptr) {
        *valid = true;
    }
    if (value.isEmpty()) {
        return QHostAddress(QHostAddress::LocalHost);
    }
    if (value.compare(QStringLiteral("any"), Qt::CaseInsensitive) == 0) {
        return QHostAddress(QHostAddress::Any);
    }
    QHostAddress address;
    if (!address.setAddress(value)) {
        if (valid != nullptr) {
            *valid = false;
        }
        return QHostAddress(QHostAddress::LocalHost);
    }
    if (address == QHostAddress(QHostAddress::AnyIPv4)) {
        // "0.0.0.0": accept IPv4 and IPv6 connections, like the previous behaviour.
        return QHostAddress(QHostAddress::Any);
    }
    return address;
}

} // namespace listenAddress

#endif // LISTENADDRESS_H
