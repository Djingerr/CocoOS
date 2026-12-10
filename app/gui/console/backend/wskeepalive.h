#pragma once

// Un WebSocket dont la liaison meurt sans fermeture (console mise en veille, Wi-Fi perdu) reste
// « connecté » pour Qt : plus aucun événement n'arrive et rien ne le signale. On le sonde donc :
// deux pings sans réponse, et il est abandonné (disconnected → la reconnexion habituelle).
// Deux et non un : le fil Qt est suspendu pendant un flux, une réponse peut attendre dans la file.

#include <QDebug>
#include <QTimer>
#include <QWebSocket>

#include <memory>

inline void keepWebSocketAlive(QWebSocket* socket, int intervalMs)
{
    auto* timer = new QTimer(socket);
    auto unanswered = std::make_shared<int>(0);
    timer->setInterval(intervalMs);
    QObject::connect(socket, &QWebSocket::connected, timer, [timer, unanswered] {
        *unanswered = 0;
        timer->start();
    });
    QObject::connect(socket, &QWebSocket::disconnected, timer, &QTimer::stop);
    QObject::connect(socket, &QWebSocket::pong, timer, [unanswered] { *unanswered = 0; });
    QObject::connect(timer, &QTimer::timeout, socket, [socket, unanswered] {
        if (*unanswered >= 2) {
            qInfo() << "WebSocket sans réponse aux pings : abandonné";
            socket->abort();
            return;
        }
        ++*unanswered;
        socket->ping();
    });
}
