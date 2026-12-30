#pragma once

// Les animations avancent au rythme de l'écran. Sans cela, la boucle de rendu « basic » (exigée par Moonlight) les fait avancer
// par un minuteur de 16 ms : à 60 images par seconde (16,67 ms), deux ou trois fois par seconde deux pas tombaient dans la même
// image, et le défilement des jaquettes sautait, même sur une machine rapide.
// Ici, un pas par image, juste avant de la dessiner. Rien n'est redessiné en plus quand rien ne bouge : sans image, un minuteur
// de secours prend le relais (fenêtre cachée, flux en cours ; les Timer QML en dépendent aussi).
// Tant qu'on appuie, une image est préparée d'avance : cette réserve absorbe les images lentes à préparer. Elle est prise dès la première
// image du mouvement et rendue au repos : l'appui qui le lance n'attend rien, seuls les suivants arrivent une image plus tard. Sans cela,
// Qt entre et sort de cet état au hasard (d'un essai à l'autre : 2 ou 60 images répétées en 12 s). Seulement sous Wayland, où l'attente
// de l'écran se fait à l'envoi de l'image suivante : la réserve ne dépasse jamais une image.
// Sans moc : en-tête seul, posé une fois par main.cpp (couture CONSOLE_UI).

#include <QAnimationDriver>
#include <QBasicTimer>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QQuickWindow>
#include <QScreen>
#include <QTimerEvent>

class FrameDriver : public QAnimationDriver
{
public:
    explicit FrameDriver(QQuickWindow* window, bool reserve = QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
        : QAnimationDriver(window), m_window(window), m_reserve(reserve)
    {
        window->installEventFilter(this);
        if (m_reserve) connect(window, &QQuickWindow::frameSwapped, this, [this] { swapped(); });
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
        // Avec une image en réserve, celle-ci s'affichera une image plus tard, et un retard d'une image ne se voit pas.
        const double shown = real + (m_ahead ? frame : 0), behind = (shown - m_time) / frame;
        if (behind > -0.5) {
            m_time += frame * qMax(1, qRound(behind - (m_ahead ? 0.5 : 0)));
            m_time += (shown - m_time) * 0.05;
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
        if (event->timerId() == m_rescue.timerId()) { m_ahead = false; advance(); }
        else QAnimationDriver::timerEvent(event);
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::UpdateRequest && isRunning()) {
            // Au repos, et l'image d'avant vient de partir : Qt a pris une réserve de lui-même. La rendre : cette image attend l'écran.
            if (m_reserve && !m_ahead && !m_waited && m_sent.isValid() && m_sent.elapsed() < 2) {
                m_waited = true;
                m_window->requestUpdate();
                return true;
            }
            // (le minuteur de secours vient de passer : cette image a son pas ; le suivant attend la prochaine)
            if (!m_ahead && m_clock.nsecsElapsed() / 1e6 - m_last < frameMs() / 2) m_window->requestUpdate();
            else advance();
        } else if (event->type() == QEvent::KeyPress) {
            m_held = true;
            m_scroll.setRemainingTime(SCROLL_MS);
        } else if (event->type() == QEvent::KeyRelease && !static_cast<QKeyEvent*>(event)->isAutoRepeat()) {
            m_held = false;
            m_scroll.setRemainingTime(SCROLL_MS);
        }
        return QAnimationDriver::eventFilter(watched, event);
    }

private:
    static constexpr int SCROLL_MS = 600;       // le mouvement lancé par un appui est fini

    // Une image vient de partir : tant qu'on appuie, la suivante se prépare sans attendre l'écran (sauf si c'est déjà fait).
    void swapped()
    {
        m_frames++;
        m_sent.start();
        m_waited = false;
        m_ahead = isRunning() && (m_held || !m_scroll.hasExpired());
        if (!m_ahead || m_asked) return;
        m_asked = true;
        QMetaObject::invokeMethod(this, [this, seen = m_frames] {
            m_asked = false;
            if (seen != m_frames || !m_ahead) return;
            QEvent frame(QEvent::UpdateRequest);
            QCoreApplication::sendEvent(m_window, &frame);
        }, Qt::QueuedConnection);
    }

    double frameMs() const
    {
        const double hz = m_window->screen() ? m_window->screen()->refreshRate() : 0;
        return 1000 / (hz >= 24 && hz <= 500 ? hz : 60);
    }

    QQuickWindow* m_window;
    const bool m_reserve;
    QElapsedTimer m_clock;      // depuis le départ des animations
    double m_time = 0;          // l'heure des animations, ms
    double m_last = 0;          // dernier pas, à m_clock
    QBasicTimer m_rescue;
    QElapsedTimer m_sent;       // dernière image partie
    QDeadlineTimer m_scroll;    // mouvement en cours jusque-là
    bool m_held = false;        // une touche est tenue
    bool m_ahead = false;       // une image est en réserve, voulue
    bool m_waited = false;      // la réserve de Qt vient d'être rendue
    bool m_asked = false;
    quint32 m_frames = 0;
};
