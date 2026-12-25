#include "wifisetup.h"

// WifiSetup sous Windows : le réseau se choisit dans Windows. `available` reste faux, ce qui masque
// le choix du Wi-Fi dans les Réglages et la première configuration ; seul `online` est suivi.
// Sous Linux : wifisetup.cpp.

#include <QNetworkInterface>

namespace {

const int STATE_POLL_MS = 5000;

bool onLocalNetwork()
{
    const auto cards = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& card : cards) {
        const auto flags = card.flags();
        if (!(flags & QNetworkInterface::IsRunning) || (flags & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        const auto entries = card.addressEntries();
        for (const QNetworkAddressEntry& entry : entries) {
            if (!entry.ip().isLinkLocal()) {
                return true;
            }
        }
    }
    return false;
}

}

WifiSetup::WifiSetup(QObject* parent)
    : QObject(parent)
{
    connect(&m_stateTimer, &QTimer::timeout, this, &WifiSetup::refreshState);
}

void WifiSetup::start()
{
    if (m_started) {
        return;
    }
    m_started = true;
    m_stateTimer.start(STATE_POLL_MS);
    refreshState();
}

void WifiSetup::refreshState()
{
    const bool online = onLocalNetwork();
    if (online != m_online) {
        m_online = online;
        emit stateChanged();
    }
}

void WifiSetup::scan()
{
}

void WifiSetup::connectTo(const QString&, const QString&)
{
    emit connectFinished(false, QString(), false);    // (jamais proposé : `available` est faux)
}

void WifiSetup::readNetworks()
{
}

void WifiSetup::onDeviceStateChanged(uint, uint, uint)
{
}

void WifiSetup::forgetAdded()           // (CocoOS n'ajoute jamais de réseau à Windows)
{
}

void WifiSetup::purgeForgotten()
{
}
