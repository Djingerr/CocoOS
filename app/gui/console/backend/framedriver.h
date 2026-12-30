#pragma once

// Les animations avancent au rythme de l'écran. Sans cela, la boucle de rendu « basic » (exigée par Moonlight) les fait avancer
// par un minuteur de 16 ms : à 60 images par seconde (16,67 ms), deux ou trois fois par seconde deux pas tombaient dans la même
// image, et le défilement des jaquettes sautait, même sur une machine rapide.
// Ici, un pas par image, juste avant de la dessiner. Rien n'est redessiné en plus quand rien ne bouge : sans image, un minuteur
// de secours prend le relais (fenêtre cachée, flux en cours ; les Timer QML en dépendent aussi).
// Sans moc : en-tête seul, posé une fois par main.cpp (couture CONSOLE_UI).

#include <QAnimationDriver>
#include <QBasicTimer>
#include <QElapsedTimer>
#include <QEvent>
#include <QScreen>
#include <QTimerEvent>
#include <QWindow>

class FrameDriver : public QAnimationDriver
{
public:
    explicit FrameDriver(QWindow* window) : QAnimationDriver(window), m_window(window)
    {
        window->installEventFilter(this);
        install();
    }
    ~FrameDriver() override { uninstall(); }

    qint64 elapsed() const override { return qRound64(m_time); }

    void advance() override
    {
        const double real = m_clock.nsecsElapsed() / 1e6, frame = frameMs();
        m_last = real;
        // Une durée d'écran entière, jamais le temps mesuré : l'heure où l'image se prépare varie, pas celle où elle s'affiche.
        // Image sautée : autant de pas que de retard ; en avance (images plus rapides qu'annoncé) : aucun. L'écart restant avec
        // l'horloge se résorbe sans se voir. L'heure ne recule jamais : Qt ajouterait l'écart au pas suivant.
        const double behind = (real - m_time) / frame;
        if (behind > -0.5) {
            m_time += frame * qMax(1, qRound(behind));
            m_time += (real - m_time) * 0.05;
        }
        m_rescue.start(qRound(frame * 1.5), Qt::PreciseTimer, this);
        advanceAnimation();
    }

protected:
    void start() override
    {
        m_time = 0;
        m_clock.start();
        m_last = -frameMs();
        m_rescue.start(qRound(frameMs() * 1.5), Qt::PreciseTimer, this);
        QAnimationDriver::start();
        m_window->requestUpdate();
    }

    void stop() override
    {
        m_rescue.stop();
        QAnimationDriver::stop();
    }

    void timerEvent(QTimerEvent* event) override
    {
        if (event->timerId() == m_rescue.timerId()) advance();
        else QAnimationDriver::timerEvent(event);
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::UpdateRequest && isRunning()) {
            // (le minuteur de secours vient de passer : cette image a son pas ; le suivant attend la prochaine)
            if (m_clock.nsecsElapsed() / 1e6 - m_last < frameMs() / 2) m_window->requestUpdate();
            else advance();
        }
        return QAnimationDriver::eventFilter(watched, event);
    }

private:
    double frameMs() const
    {
        const double hz = m_window->screen() ? m_window->screen()->refreshRate() : 0;
        return 1000 / (hz >= 24 && hz <= 500 ? hz : 60);
    }

    QWindow* m_window;
    QElapsedTimer m_clock;      // depuis le départ des animations
    double m_time = 0;          // l'heure des animations, ms
    double m_last = 0;          // dernier pas, à m_clock
    QBasicTimer m_rescue;
};
