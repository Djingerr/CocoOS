// Le pas des animations : un par image, tous égaux ; sans image, le minuteur de secours les fait avancer quand même.
#include "framedriver.h"

#include <QTest>
#include <QVariantAnimation>

class TestFrameDriver : public QObject
{
    Q_OBJECT

    static constexpr double FRAME = 1000.0 / 60;

    QList<qreal> m_values;

    // Une animation d'une valeur par milliseconde ; chaque valeur posée est notée.
    void prepare(QVariantAnimation& animation, int ms)
    {
        m_values.clear();
        animation.setStartValue(0.0);
        animation.setEndValue(double(ms));
        animation.setDuration(ms);
        connect(&animation, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { m_values.append(v.toReal()); });
    }

private slots:
    // Les images arrivent toutes les 16,67 ms, préparées tantôt tôt, tantôt tard : les pas restent d'une image chacun.
    void evenSteps()
    {
        QQuickWindow window;
        FrameDriver driver(&window);
        QVariantAnimation animation;
        prepare(animation, 2000);
        animation.start();
        QTRY_VERIFY(!m_values.isEmpty());                                   // (partie : le minuteur de secours l'a lancée)
        const double from = m_values.last();
        QElapsedTimer clock;
        clock.start();
        for (int i = 1; i <= 60; i++) {
            const double at = i * FRAME + (i % 3) * 1.5;
            while (clock.nsecsElapsed() / 1e6 < at) { }
            QEvent frame(QEvent::UpdateRequest);
            QCoreApplication::sendEvent(&window, &frame);
        }
        QVERIFY2(m_values.size() >= 55, qPrintable(QString::number(m_values.size())));
        for (int i = m_values.indexOf(from) + 2; i < m_values.size(); i++) {
            const double step = m_values[i] - m_values[i - 1];
            QVERIFY2(qAbs(step - FRAME) < 2, qPrintable(QStringLiteral("pas %1 : %2 ms").arg(i).arg(step)));
        }
        QVERIFY(qAbs(m_values.last() - from - clock.elapsed()) < 2 * FRAME);    // et l'heure reste juste
    }

    // Images deux fois plus rapides que l'écran ne l'annonce (sans synchronisation verticale) : l'animation reste à l'heure.
    void fasterThanAnnounced()
    {
        QQuickWindow window;
        FrameDriver driver(&window);
        QVariantAnimation animation;
        prepare(animation, 2000);
        QElapsedTimer clock;
        clock.start();
        animation.start();
        QTRY_VERIFY(!m_values.isEmpty());
        const double from = clock.nsecsElapsed() / 1e6;
        for (int i = 1; i <= 80; i++) {
            while (clock.nsecsElapsed() / 1e6 < from + i * FRAME * 0.52) { }
            QEvent frame(QEvent::UpdateRequest);
            QCoreApplication::sendEvent(&window, &frame);
        }
        const double ahead = m_values.last() - clock.elapsed();
        QVERIFY2(qAbs(ahead) < 2 * FRAME, qPrintable(QStringLiteral("%1 ms d'avance").arg(ahead)));
    }

    // Trois images sautées d'un coup : l'animation rattrape son retard, elle ne ralentit pas.
    void catchesUp()
    {
        QQuickWindow window;
        FrameDriver driver(&window);
        QVariantAnimation animation;
        prepare(animation, 2000);
        animation.start();
        QTRY_VERIFY(!m_values.isEmpty());                                   // (partie : le minuteur de secours l'a lancée)
        const double from = m_values.last();
        QThread::msleep(120);
        QEvent frame(QEvent::UpdateRequest);
        QCoreApplication::sendEvent(&window, &frame);
        QVERIFY2(m_values.last() - from >= 100, qPrintable(QString::number(m_values.last() - from)));
    }

    // Fenêtre cachée, ou flux en cours : aucune image, et l'animation finit à l'heure.
    void runsWithoutFrames()
    {
        QQuickWindow window;
        FrameDriver driver(&window);
        QVariantAnimation animation;
        prepare(animation, 200);
        QElapsedTimer clock;
        clock.start();
        animation.start();
        QTRY_COMPARE_WITH_TIMEOUT(animation.state(), QAbstractAnimation::Stopped, 2000);
        QVERIFY2(clock.elapsed() >= 150 && clock.elapsed() < 400, qPrintable(QString::number(clock.elapsed())));
        QTRY_VERIFY(!driver.isRunning());                                   // et le minuteur s'arrête avec elle
    }

    // Dès la première image d'un appui, la suivante se prépare sans attendre l'écran, d'un pas elle aussi.
    void oneFrameAhead()
    {
        QQuickWindow window;
        FrameDriver driver(&window, true);
        QVariantAnimation animation;
        prepare(animation, 5000);
        animation.start();
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
        QCoreApplication::sendEvent(&window, &press);
        QTRY_VERIFY(m_values.size() >= 3);
        QThread::msleep(12);
        QEvent frame(QEvent::UpdateRequest);
        QCoreApplication::sendEvent(&window, &frame);
        int seen = m_values.size();
        emit window.frameSwapped();
        QCoreApplication::sendPostedEvents(&driver);
        QCOMPARE(m_values.size(), seen + 1);
        QVERIFY(qAbs(m_values[seen] - m_values[seen - 1] - FRAME) < 2);
        // La réserve est là : une image préparée avec presque une image de retard n'a rien fait sauter, son pas reste simple.
        QThread::msleep(31);
        QCoreApplication::sendEvent(&window, &frame);
        QCOMPARE(m_values.size(), seen + 2);
        QVERIFY2(m_values.last() - m_values[seen] < 1.3 * FRAME, qPrintable(QString::number(m_values.last() - m_values[seen])));
        // Déjà en avance (une image est partie entre-temps) : rien de plus.
        emit window.frameSwapped();
        emit window.frameSwapped();
        seen = m_values.size();
        QCoreApplication::sendPostedEvents(&driver);
        QCOMPARE(m_values.size(), seen);
    }

    // Au repos, pas de réserve : une image demandée aussitôt après la précédente attend l'écran, une seule fois. Après un appui, si.
    void noReserveAtRest()
    {
        QQuickWindow window;
        FrameDriver driver(&window, true);
        QVariantAnimation animation;
        prepare(animation, 5000);
        animation.start();
        QEvent frame(QEvent::UpdateRequest);
        QTRY_VERIFY(m_values.size() >= 3);
        QThread::msleep(12);
        int seen = m_values.size();
        emit window.frameSwapped();
        QCoreApplication::sendPostedEvents(&driver);
        QCoreApplication::sendEvent(&window, &frame);
        QCOMPARE(m_values.size(), seen);
        QCoreApplication::sendEvent(&window, &frame);
        QCOMPARE(m_values.size(), seen + 1);
    }

    // Le pilote parti, Qt reprend son minuteur.
    void uninstalls()
    {
        { QQuickWindow window; new FrameDriver(&window); }
        QVariantAnimation animation;
        prepare(animation, 100);
        animation.start();
        QTRY_COMPARE_WITH_TIMEOUT(animation.state(), QAbstractAnimation::Stopped, 2000);
    }
};

QTEST_MAIN(TestFrameDriver)
#include "tst_framedriver.moc"
