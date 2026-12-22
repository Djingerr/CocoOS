#pragma once

// Une seule console à la fois. Le 2026-12-15, une console lancée à 9 h 25 et oubliée sous celle de
// 14 h 07 a fermé le jeu de l'autre au bout de son délai d'inactivité. La première console écoute
// un socket local ; une deuxième s'y annonce (la fenêtre de la première revient devant) puis s'arrête.
// Sans moc : en-tête seul, appelé une fois par main.cpp (couture CONSOLE_UI).

#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QWindow>

namespace SingleInstance {

// (USERNAME : Windows)
inline QString name()
{
    return QStringLiteral("cocoos-console-") + qEnvironmentVariable("USER", qEnvironmentVariable("USERNAME"));
}

// false : une autre console tourne déjà (prévenue) ; l'appelant s'arrête.
inline bool claim(QGuiApplication& app)
{
    QLocalSocket other;
    other.connectToServer(name());
    if (other.waitForConnected(500)) {
        other.write("show\n");
        other.waitForBytesWritten(500);
        return false;
    }
    QLocalServer::removeServer(name());          // reste d'une console arrêtée net
    auto* server = new QLocalServer(&app);
    server->setSocketOptions(QLocalServer::UserAccessOption);
    // ponytail: sans socket (droits, /tmp plein), pas de garde ; la console démarre quand même.
    if (!server->listen(name())) return true;
    QObject::connect(server, &QLocalServer::newConnection, server, [server]() {
        while (QLocalSocket* s = server->nextPendingConnection()) {
            s->deleteLater();
            qInfo("[console-ui] Une autre console a voulu démarrer : celle-ci revient devant");
            for (QWindow* w : QGuiApplication::topLevelWindows())
                if (w->isVisible()) { w->raise(); w->requestActivate(); }
        }
    });
    return true;
}

}
