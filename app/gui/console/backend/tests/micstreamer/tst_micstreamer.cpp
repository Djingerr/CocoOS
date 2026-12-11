// MicStreamer contre un récepteur TLS local : format des trames (docs/protocol.md de
// HostCompanion), authentification, empreinte, reconnexions et absence de micro.
// Ne prouve ni la capture réelle sur la console ni le rendu sous Windows.

#include "micstreamer.h"
#include "micsystem.h"

#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QPointer>
#include <QRegularExpression>
#include <QSettings>
#include <QSemaphore>
#include <QSignalSpy>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>
#include <QWebSocket>
#include <QWebSocketServer>
#include <QtMath>

#include <opus.h>

#include <memory>

namespace {

const int PCM_FRAME_BYTES = MicFrameBuilder::SAMPLES_PER_FRAME * 2;

quint16 sequenceOf(const QByteArray& frame)
{
    return quint16((uchar(frame[2]) << 8) | uchar(frame[3]));
}

quint32 timestampOf(const QByteArray& frame)
{
    return (quint32(uchar(frame[4])) << 24) | (quint32(uchar(frame[5])) << 16)
         | (quint32(uchar(frame[6])) << 8) | quint32(uchar(frame[7]));
}

QByteArray sine(int samples)
{
    QByteArray pcm(samples * 2, Qt::Uninitialized);
    auto* out = reinterpret_cast<qint16*>(pcm.data());
    for (int i = 0; i < samples; i++) {
        out[i] = qint16(12000 * qSin(2 * M_PI * 440 * i / 48000.0));
    }
    return pcm;
}

// Capture factice : assez de PCM pour plusieurs trames, puis reste ouverte.
QStringList fakeCaptureArguments()
{
    return { QStringLiteral("-c"), QStringLiteral("head -c 96000 /dev/zero; exec sleep 30") };
}

} // namespace

class TstMicStreamer : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("cocoos-test"));
        QVERIFY(m_dir.isValid());
        const QString cert = m_dir.filePath(QStringLiteral("cert.pem"));
        const QString key = m_dir.filePath(QStringLiteral("key.pem"));
        QProcess openssl;
        openssl.start(QStringLiteral("openssl"),
                      { "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1",
                        "-nodes", "-subj", "/CN=host-test", "-days", "1", "-keyout", key, "-out", cert });
        QVERIFY2(openssl.waitForFinished(15000) && openssl.exitCode() == 0, "openssl indisponible");

        QFile certFile(cert), keyFile(key);
        QVERIFY(certFile.open(QIODevice::ReadOnly) && keyFile.open(QIODevice::ReadOnly));
        m_certificate = QSslCertificate(&certFile);
        m_key = QSslKey(&keyFile, QSsl::Ec);
        m_fingerprint = QString::fromLatin1(m_certificate.digest(QCryptographicHash::Sha256).toHex());
    }

    void init()
    {
        MicController* mic = MicController::instance();
        mic->setSending(true);
        mic->setSupported(true);
        mic->systemMuteApplied(mic->muteRevision()); // aucun système réel dans les tests ordinaires
        m_server.reset(new QWebSocketServer(QStringLiteral("test"), QWebSocketServer::SecureMode));
        QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
        ssl.setLocalCertificate(m_certificate);
        ssl.setPrivateKey(m_key);
        ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
        m_server->setSslConfiguration(ssl);
        QVERIFY(m_server->listen(QHostAddress::LocalHost));

        m_clients.clear();
        m_frames.clear();
        m_closeWith = 0;
        connect(m_server.get(), &QWebSocketServer::newConnection, this, [this] {
            QWebSocket* client = m_server->nextPendingConnection();
            client->setParent(m_server.get());
            m_clients.append(client);
            if (m_closeWith != 0) {
                client->close(QWebSocketProtocol::CloseCode(m_closeWith));
                return;
            }
            connect(client, &QWebSocket::binaryMessageReceived, this, [this](const QByteArray& frame) {
                m_frames.append(frame);
            });
        });

        m_streamer.reset(new MicStreamer);
        m_streamer->setCaptureCommand(QStringLiteral("/bin/sh"), fakeCaptureArguments());
        m_streamer->setRetryDelays({ 20 });
    }

    void cleanup()
    {
        MicController* mic = MicController::instance();
        mic->setMonitorContext(MicController::NoContext);
        mic->setObserved(false);
        m_streamer.reset();
        m_server.reset();
        mic->setMuted(false);
        mic->systemMuteApplied(mic->muteRevision());
    }

    void builder_enTeteEtOpusDecodable()
    {
        MicFrameBuilder builder;
        QVERIFY(builder.isValid());
        const QVector<QByteArray> frames = builder.push(sine(MicFrameBuilder::SAMPLES_PER_FRAME * 2));
        QCOMPARE(frames.size(), 2);

        QCOMPARE(uchar(frames[0][0]), uchar(1));
        QCOMPARE(uchar(frames[0][1]), uchar(0));
        QCOMPARE(sequenceOf(frames[0]), quint16(0));
        QCOMPARE(timestampOf(frames[0]), quint32(0));
        QCOMPARE(sequenceOf(frames[1]), quint16(1));
        QCOMPARE(timestampOf(frames[1]), quint32(960));
        QVERIFY(frames[0].size() > MicFrameBuilder::HEADER_BYTES);
        QVERIFY(frames[0].size() <= MicFrameBuilder::MAX_FRAME_BYTES);

        int error = 0;
        OpusDecoder* decoder = opus_decoder_create(48000, 1, &error);
        QCOMPARE(error, int(OPUS_OK));
        opus_int16 pcm[MicFrameBuilder::SAMPLES_PER_FRAME];
        const int decoded = opus_decode(decoder,
                                        reinterpret_cast<const uchar*>(frames[1].constData()) + MicFrameBuilder::HEADER_BYTES,
                                        frames[1].size() - MicFrameBuilder::HEADER_BYTES,
                                        pcm, MicFrameBuilder::SAMPLES_PER_FRAME, 0);
        opus_decoder_destroy(decoder);
        QCOMPARE(decoded, MicFrameBuilder::SAMPLES_PER_FRAME);
    }

    void builder_accumuleLesMorceaux()
    {
        MicFrameBuilder builder;
        const QByteArray pcm = sine(MicFrameBuilder::SAMPLES_PER_FRAME);

        QVERIFY(builder.push(pcm.left(PCM_FRAME_BYTES - 1)).isEmpty());
        QCOMPARE(builder.push(pcm.right(1)).size(), 1);
    }

    void builder_seqBoucleEtResetRepartDeZero()
    {
        MicFrameBuilder builder;
        const QByteArray pcm(PCM_FRAME_BYTES, '\0');
        QByteArray last;
        for (int i = 0; i < 65537; i++) {
            last = builder.push(pcm).constLast();
        }
        QCOMPARE(sequenceOf(last), quint16(0));
        QCOMPARE(timestampOf(last), quint32(65536u * 960u));

        builder.reset();
        QCOMPARE(sequenceOf(builder.push(pcm).constLast()), quint16(0));
    }

    void streamer_tokenEnEnTete_TramesValides()
    {
        startStreamer();
        QTRY_VERIFY_WITH_TIMEOUT(m_frames.size() >= 5, 5000);

        const QNetworkRequest request = m_clients.first()->request();
        QCOMPARE(request.rawHeader("Authorization"), QByteArray("Bearer jeton-test"));
        QCOMPARE(request.url().path(), QStringLiteral("/v1/mic"));
        QVERIFY(!request.url().hasQuery());
        QCOMPARE(MicController::instance()->status(), MicController::Active);

        QCOMPARE(sequenceOf(m_frames.first()), quint16(0));
        for (int i = 1; i < m_frames.size(); i++) {
            QVERIFY(sequenceOf(m_frames[i]) > sequenceOf(m_frames[i - 1]));
            QCOMPARE(timestampOf(m_frames[i]), sequenceOf(m_frames[i]) * 960u);
        }
    }

    void streamer_rafale_FileBornee_SeqConserve()
    {
        startStreamer();    // la capture factice livre 50 trames d'un coup
        QTRY_VERIFY_WITH_TIMEOUT(!m_frames.isEmpty(), 5000);
        QTest::qWait(300);

        QVERIFY2(m_frames.size() < 50, "aucune trame abandonnée malgré la rafale");
        QVERIFY(sequenceOf(m_frames.last()) >= m_frames.size());
    }

    void streamer_mauvaiseEmpreinte_AucuneConnexion_SansReessai()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("certificat du host inattendu"));
        m_streamer->start(QStringLiteral("127.0.0.1"), m_server->serverPort(), QStringLiteral("jeton-test"),
                          QString(64, QLatin1Char('0')));
        QTRY_COMPARE_WITH_TIMEOUT(MicController::instance()->status(), MicController::Unavailable, 3000);
        QTest::qWait(150);

        QVERIFY(m_clients.isEmpty());
    }

    void streamer_sansEmpreinteNiToken_Refuse()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("démarrage refusé"));
        m_streamer->start(QStringLiteral("127.0.0.1"), m_server->serverPort(), QStringLiteral("jeton-test"), QString());
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("démarrage refusé"));
        m_streamer->start(QStringLiteral("127.0.0.1"), m_server->serverPort(), QString(), m_fingerprint);
        QTest::qWait(200);

        QVERIFY(m_clients.isEmpty());
    }

    void streamer_periphAbsent4503_SansReessai()
    {
        m_closeWith = 4503;
        startStreamer();
        QTRY_COMPARE_WITH_TIMEOUT(MicController::instance()->status(), MicController::Unavailable, 3000);
        QTest::qWait(150);

        QCOMPARE(m_clients.size(), 1);
    }

    void streamer_refusRepetes_SArrete()
    {
        m_closeWith = 4403;
        startStreamer();
        QTRY_COMPARE_WITH_TIMEOUT(m_clients.size(), 5, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(MicController::instance()->status(), MicController::Inactive, 3000);
        QTest::qWait(150);

        QCOMPARE(m_clients.size(), 5);
    }

    void streamer_coupureReseau_Reconnecte_SeqAZero()
    {
        startStreamer();
        QTRY_VERIFY_WITH_TIMEOUT(!m_frames.isEmpty(), 5000);

        m_clients.first()->abort();
        m_frames.clear();

        QTRY_COMPARE_WITH_TIMEOUT(m_clients.size(), 2, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!m_frames.isEmpty(), 5000);
        QCOMPARE(sequenceOf(m_frames.first()), quint16(0));
    }

    void streamer_hostInjoignableAuDepart_ReessaieJusquaLaConnexion()
    {
        const quint16 port = m_server->serverPort();
        m_server->close();

        m_streamer->start(QStringLiteral("127.0.0.1"), port, QStringLiteral("jeton-test"), m_fingerprint);
        QTest::qWait(100);
        QCOMPARE(MicController::instance()->status(), MicController::Connecting);

        QVERIFY(m_server->listen(QHostAddress::LocalHost, port));
        QTRY_VERIFY_WITH_TIMEOUT(!m_frames.isEmpty(), 5000);
        QCOMPARE(MicController::instance()->status(), MicController::Active);
    }

    void streamer_surFilDedie_CommeDansLApplication()
    {
        QThread thread;
        auto* streamer = new MicStreamer;
        streamer->setCaptureCommand(QStringLiteral("/bin/sh"), fakeCaptureArguments());
        streamer->moveToThread(&thread);
        connect(&thread, &QThread::finished, streamer, &QObject::deleteLater);
        thread.start();

        QMetaObject::invokeMethod(streamer, "start", Qt::QueuedConnection,
                                  Q_ARG(QString, QStringLiteral("127.0.0.1")),
                                  Q_ARG(quint16, m_server->serverPort()),
                                  Q_ARG(QString, QStringLiteral("jeton-test")),
                                  Q_ARG(QString, m_fingerprint));
        QTRY_VERIFY_WITH_TIMEOUT(!m_frames.isEmpty(), 5000);

        QMetaObject::invokeMethod(streamer, "stop", Qt::BlockingQueuedConnection);
        QCOMPARE(MicController::instance()->status(), MicController::Inactive);
        thread.quit();
        QVERIFY(thread.wait(3000));
    }

    void streamer_envoiDesactivePendantRetardDuFil()
    {
        QThread thread;
        QSemaphore entered, resume;
        auto* streamer = new MicStreamer;
        streamer->setCaptureCommand(QStringLiteral("/bin/sh"),
                                    { QStringLiteral("-c"), QStringLiteral("while :; do head -c 1920 /dev/zero; sleep 0.02; done") });
        streamer->moveToThread(&thread);
        connect(&thread, &QThread::finished, streamer, &QObject::deleteLater);
        const quint16 port = m_server->serverPort();
        const QString fingerprint = m_fingerprint;
        thread.start();
        QMetaObject::invokeMethod(streamer, [streamer, port, fingerprint] {
            streamer->start(QStringLiteral("127.0.0.1"), port, QStringLiteral("jeton-test"), fingerprint);
        }, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(!m_frames.isEmpty(), 5000);
        QMetaObject::invokeMethod(streamer, [&] { entered.release(); resume.acquire(); }, Qt::QueuedConnection);
        QVERIFY(entered.tryAcquire(1, 3000));
        QTest::qWait(200); // vider les trames déjà confiées au réseau avant la désactivation
        const int before = m_frames.size();
        MicController::instance()->setSending(false);
        resume.release();
        QTest::qWait(300); // la capture tourne encore, stop() n'a pas été exécuté
        const int after = m_frames.size();
        QMetaObject::invokeMethod(streamer, "stop", Qt::BlockingQueuedConnection);
        thread.quit();
        const bool finished = thread.wait(3000);
        MicController::instance()->setSending(true);
        QVERIFY(finished);
        QCOMPARE(after, before);
    }

    void streamer_programmeAbsent_AucunMicro()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("capture impossible"));
        m_streamer->setCaptureCommand(QStringLiteral("/chemin/inexistant"), {});
        startStreamer();
        QTRY_COMPARE_WITH_TIMEOUT(MicController::instance()->status(), MicController::NoDevice, 3000);
        QTest::qWait(100);

        QCOMPARE(m_clients.size(), 1);
    }

    void streamer_captureMuette_AucunMicro()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("capture impossible"));
        m_streamer->setCaptureCommand(QStringLiteral("/bin/sh"), { QStringLiteral("-c"), QStringLiteral("exec sleep 30") });
        startStreamer();

        QTRY_COMPARE_WITH_TIMEOUT(MicController::instance()->status(), MicController::NoDevice, 4000);
    }

    void streamer_stop_FermeTout_RedemarrageIdempotent()
    {
        startStreamer();
        startStreamer();    // déjà lancé : aucune seconde connexion
        QTRY_VERIFY_WITH_TIMEOUT(!m_frames.isEmpty(), 5000);
        QCOMPARE(m_clients.size(), 1);

        m_streamer->stop();
        QCOMPARE(MicController::instance()->status(), MicController::Inactive);
        QTRY_COMPARE_WITH_TIMEOUT(m_clients.first()->state(), QAbstractSocket::UnconnectedState, 3000);

        startStreamer();
        QTRY_COMPARE_WITH_TIMEOUT(m_clients.size(), 2, 5000);
    }

    void controller_reglagesPersistes()
    {
        MicController* mic = MicController::instance();
        QVERIFY(mic->sending());
        QCOMPARE(mic->gain(), 0.7);
        QVERIFY(mic->badge());
        QVERIFY(mic->voiceAlert());

        QSignalSpy wanted(mic, &MicController::sendWantedChanged);
        mic->setSending(false);
        QCOMPARE(wanted.size(), 1);
        QVERIFY(!QSettings().value("ConsoleUi/micSend").toBool());
        mic->setSending(true);

        mic->setGain(0.72);
        QCOMPARE(mic->gain(), 0.7);
        mic->setGain(0.43);
        QCOMPARE(QSettings().value("ConsoleUi/micGain").toDouble(), 0.45);
        mic->setGain(0.7);

        mic->setBadge(false);
        QVERIFY(!QSettings().value("ConsoleUi/micBadge").toBool());
        mic->setBadge(true);
        mic->setSource(MicController::Headset);
        QCOMPARE(QSettings().value("ConsoleUi/micSource").toInt(), int(MicController::Headset));
        mic->setSource(MicController::Auto);
        mic->setIntroShown(true);
        QVERIFY(QSettings().value("ConsoleUi/micIntroShown").toBool());
        mic->setIntroShown(false);

        mic->setMuted(true);
        QVERIFY(QSettings().value("ConsoleUi/micMuted").toBool());
        mic->setMuted(false);
    }

    void niveau_seuils_data()
    {
        QTest::addColumn<double>("db");
        QTest::addColumn<int>("state");
        QTest::newRow("silence") << -60.5 << int(MicLevel::Silence);
        QTest::newRow("bas de l'échelle") << -60.0 << int(MicLevel::TooLow);
        QTest::newRow("trop faible") << -24.1 << int(MicLevel::TooLow);
        QTest::newRow("bon, bas") << -24.0 << int(MicLevel::Good);
        QTest::newRow("bon, haut") << -9.1 << int(MicLevel::Good);
        QTest::newRow("fort, bas") << -9.0 << int(MicLevel::Loud);
        QTest::newRow("fort, haut") << -3.1 << int(MicLevel::Loud);
        QTest::newRow("trop fort") << -3.0 << int(MicLevel::TooLoud);
    }

    void niveau_seuils()
    {
        QFETCH(double, db);
        QFETCH(int, state);
        QCOMPARE(int(MicLevel::stateFor(db)), state);
    }

    void niveau_hysteresis400ms()
    {
        MicLevelState level;
        QCOMPARE(level.update(-5, 0), MicLevel::Loud);
        QCOMPARE(level.update(-14, 20), MicLevel::Loud);     // redescend : pas encore
        QCOMPARE(level.update(-14, 419), MicLevel::Loud);
        QCOMPARE(level.update(-14, 420), MicLevel::Good);
        QCOMPARE(level.update(-14, 440), MicLevel::Good);
        // Une remontée annule l'attente.
        QCOMPARE(level.update(-30, 500), MicLevel::Good);
        QCOMPARE(level.update(-14, 800), MicLevel::Good);
        QCOMPARE(level.update(-30, 900), MicLevel::Good);
        QCOMPARE(level.update(-30, 1299), MicLevel::Good);
        QCOMPARE(level.update(-30, 1300), MicLevel::TooLow);
        // Monter est immédiat.
        QCOMPARE(level.update(-2, 1320), MicLevel::TooLoud);
    }

    void niveau_balistique()
    {
        MicBallistics meter;
        meter.feed(-10, 0);
        QCOMPARE(meter.levelDb(), -10.0);
        QCOMPARE(meter.peakDb(), -10.0);
        meter.feed(-90, 150);   // 60 dB en 300 ms
        QCOMPARE(meter.levelDb(), -40.0);
        QCOMPARE(meter.peakDb(), -10.0);
        meter.feed(-90, 1500);  // crête tenue 1,5 s
        QCOMPARE(meter.peakDb(), -10.0);
        meter.feed(-90, 2000);  // puis 20 dB/s
        QCOMPARE(meter.peakDb(), -20.0);
    }

    void voix_400msSur1s_puisSilence45s()
    {
        MicVoiceDetector voice;
        qint64 now = 0;
        // 380 ms : trop court.
        for (int i = 0; i < 19; i++, now += 20) {
            QVERIFY(!voice.feed(-30, now));
        }
        // Sous le seuil, puis la fenêtre oublie.
        for (int i = 0; i < 60; i++, now += 20) {
            QVERIFY(!voice.feed(-50, now));
        }
        bool fired = false;
        for (int i = 0; i < 25 && !fired; i++, now += 20) {
            fired = voice.feed(-30, now);
        }
        QVERIFY(fired);
        const qint64 firedAt = now - 20;
        QVERIFY(!voice.feed(-30, firedAt + 44999));
        // Après le silence imposé, il faut de nouveau parler 400 ms.
        now = firedAt + 45000;
        fired = false;
        for (int i = 0; i < 25 && !fired; i++, now += 20) {
            fired = voice.feed(-30, now);
        }
        QVERIFY(fired);
    }

    void ecoute_refuseeHorsContexte()
    {
        MicController* mic = MicController::instance();
        QCOMPARE(mic->monitorContext(), int(MicController::NoContext));
        QVERIFY(!mic->setMonitoring(true));
        QVERIFY(!mic->monitoring());

        mic->setMonitorContext(MicController::PanelContext);
        QVERIFY(mic->setMonitoring(true));
        mic->setMonitorContext(MicController::NoContext);
        QVERIFY(!mic->monitoring());

        mic->setMonitorContext(MicController::SettingsContext);
        QVERIFY(mic->setMonitoring(true));
        mic->setMonitorContext(MicController::NoContext);
        QVERIFY(!mic->monitoring());
    }

    void ecoute_coupeeParLaCoupure_etJamaisPersistee()
    {
        MicController* mic = MicController::instance();
        mic->setMonitorContext(MicController::PanelContext);
        QVERIFY(mic->setMonitoring(true));
        mic->setMuted(true);
        QVERIFY(!mic->monitoring());
        QVERIFY(!mic->setMonitoring(true));     // micro coupé : refus
        mic->setMuted(false);
        QVERIFY(!mic->monitoring());

        mic->systemMuteApplied(mic->muteRevision());
        QVERIFY(mic->setMonitoring(true));
        mic->syncSystemMute(true);              // la touche du système aussi
        QVERIFY(!mic->monitoring());
        mic->syncSystemMute(false);
        mic->setMonitorContext(MicController::NoContext);

        const QStringList keys = QSettings().allKeys();
        for (const QString& key : keys) {
            QVERIFY2(!key.contains(QLatin1String("monitor"), Qt::CaseInsensitive), qPrintable(key));
        }
    }

    void coupure_suitLeSysteme_etLeDemande()
    {
        MicController* mic = MicController::instance();
        QSignalSpy wanted(mic, &MicController::systemMuteWanted);

        mic->syncSystemMute(true);      // la touche du PC
        QVERIFY(mic->muted());
        QCOMPARE(wanted.size(), 0);     // pas d'aller-retour
        mic->syncSystemMute(false);
        QVERIFY(!mic->muted());

        mic->setMuted(true);            // la tuile du menu
        QCOMPARE(wanted.size(), 1);
        QVERIFY(wanted.takeFirst().at(0).toBool());
        mic->setMuted(false);
        QVERIFY(!wanted.takeFirst().at(0).toBool());
    }

    void coupure_relevePerimeNeRouvrePasLeMicro()
    {
        MicController* mic = MicController::instance();
        const quint64 before = mic->muteRevision();
        mic->setMuted(true);
        const quint64 command = mic->muteRevision();
        mic->syncSystemMute(false, before); // relevé commencé avant la demande SDL
        QVERIFY(mic->muted());
        mic->syncSystemMute(false, command); // même après la demande, tant que pactl n'a pas fini
        QVERIFY(mic->muted());
        mic->systemMuteApplied(before);
        QVERIFY(mic->systemMutePending());
        mic->systemMuteApplied(command);
        QVERIFY(!mic->systemMutePending());
        mic->syncSystemMute(false, before); // acquittement reçu : l'ancien relevé reste périmé
        QVERIFY(mic->muted());
        mic->syncSystemMute(false, command); // nouvelle action système : elle fait foi
        QVERIFY(!mic->muted());
    }

    void ecoute_notificationRetardeeNeRelancePasLeRetour()
    {
        MicController* mic = MicController::instance();
        mic->setMonitorContext(MicController::PanelContext);
        // Reproduit une notification « true » émise par SDL avant la fermeture, mais livrée après.
        QMetaObject::invokeMethod(mic, [mic] { emit mic->monitoringChanged(true); }, Qt::QueuedConnection);
        mic->setMonitorContext(MicController::NoContext);
        QCoreApplication::sendPostedEvents();
        QVERIFY(!mic->monitoringAllowed());
        QVERIFY(m_streamer->findChild<QProcess*>(QStringLiteral("microMonitor")) == nullptr);
        mic->setMonitorContext(-1);
        QVERIFY(!mic->setMonitoring(true));
    }

    void ecoute_fileBorneeMemeAvecUnGrosBlocPcm()
    {
        // Le faux lecteur ne consomme rien : la file est observable sans périphérique audio.
        m_streamer->setMonitorCommand(QStringLiteral("/bin/sh"),
                                      { QStringLiteral("-c"), QStringLiteral("exec sleep 30") });
        m_streamer->setCaptureCommand(QStringLiteral("/bin/sh"),
                                      { QStringLiteral("-c"), QStringLiteral("head -c 960000 /dev/zero; exec sleep 30") });
        MicController* mic = MicController::instance();
        mic->setMonitorContext(MicController::PanelContext);
        QVERIFY(mic->setMonitoring(true));
        QPointer<QProcess> monitor = m_streamer->findChild<QProcess*>(QStringLiteral("microMonitor"));
        QVERIFY(monitor != nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(monitor && monitor->bytesToWrite() > 0, 1500);
        QVERIFY(monitor->bytesToWrite() <= 9600); // 100 ms de PCM 48 kHz mono s16, file incluse
        mic->setMonitorContext(MicController::NoContext);
    }

    void streamer_captureBloqueeApresDemarrage_RetireEtatActif()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("capture impossible"));
        startStreamer(); // PCM factice puis processus vivant sans nouveaux octets
        QTRY_VERIFY_WITH_TIMEOUT(!m_frames.isEmpty(), 3000);
        QCOMPARE(MicController::instance()->status(), MicController::Active);
        QTRY_COMPARE_WITH_TIMEOUT(MicController::instance()->status(), MicController::NoDevice, 4000);
        QCOMPARE(MicController::instance()->hostReceiving(), int(MicController::ReceivingFailed));
    }

    void systeme_lectureDePactl()
    {
        const QByteArray info = R"({"default_sink_name":"alsa_output.HiFi__Speaker__sink",
                                    "default_source_name":"alsa_input.HiFi__Mic1__source"})";
        const QByteArray sources = R"([
            {"name":"alsa_output.HiFi__Speaker__sink.monitor","mute":false,"properties":{"device.bus":"pci"}},
            {"name":"alsa_input.HiFi__Mic1__source","mute":true,"active_port":"[In] Mic1","properties":{"device.bus":"pci"}},
            {"name":"bluez_input.AA_BB","mute":false,"properties":{"device.api":"bluez5"}}])";
        const QByteArray speaker = R"([{"name":"alsa_output.HiFi__Speaker__sink","active_port":"[Out] Speaker",
                                        "properties":{"device.bus":"pci"}}])";

        MicSnapshot snapshot = MicSnapshot::parse(info, speaker, sources);
        QVERIFY(snapshot.valid);
        QVERIFY(snapshot.defaultSourceMuted);
        QVERIFY(!snapshot.headset);                     // haut-parleurs
        QCOMPARE(snapshot.builtinSource, QStringLiteral("alsa_input.HiFi__Mic1__source"));
        QCOMPARE(snapshot.headsetSource, QStringLiteral("bluez_input.AA_BB"));

        const auto sinkFor = [&](const QByteArray& extra) {
            return MicSnapshot::parse(info, R"([{"name":"alsa_output.HiFi__Speaker__sink",)" + extra + "}]", sources).headset;
        };
        QVERIFY(sinkFor(R"("active_port":"analog-output-headphones","properties":{"device.bus":"pci"})"));   // jack
        QVERIFY(sinkFor(R"("properties":{"device.bus":"usb"})"));
        QVERIFY(sinkFor(R"("properties":{"device.api":"bluez5"})"));

        QVERIFY(!MicSnapshot::parse("pas du json", speaker, sources).valid);
    }

    // Sur la vraie source par défaut : MIC_LIVE=1, jamais par défaut (elle coupe le micro du poste).
    void systeme_reel_synchroDansLesDeuxSens()
    {
        if (qEnvironmentVariableIsEmpty("MIC_LIVE")) {
            QSKIP("MIC_LIVE non défini");
        }
        const auto systemMuted = [] {
            QProcess wpctl;
            wpctl.start(QStringLiteral("wpctl"), { QStringLiteral("get-volume"), QStringLiteral("@DEFAULT_AUDIO_SOURCE@") });
            wpctl.waitForFinished(1000);
            return wpctl.readAllStandardOutput().contains("[MUTED]");
        };
        const auto setSystemMuted = [](bool muted) {
            QProcess::execute(QStringLiteral("wpctl"), { QStringLiteral("set-mute"), QStringLiteral("@DEFAULT_AUDIO_SOURCE@"),
                                                         muted ? QStringLiteral("1") : QStringLiteral("0") });
        };
        const bool initial = systemMuted();
        MicController* mic = MicController::instance();
        m_streamer->startSystem();
        QTRY_COMPARE_WITH_TIMEOUT(mic->muted(), initial, 2000);

        setSystemMuted(true);           // ce que fait la touche du PC
        QTRY_VERIFY_WITH_TIMEOUT(mic->muted(), 2000);
        setSystemMuted(false);
        QTRY_VERIFY_WITH_TIMEOUT(!mic->muted(), 2000);

        mic->setMuted(true);            // ce que fera la tuile du menu
        QTRY_VERIFY_WITH_TIMEOUT(systemMuted(), 2000);
        mic->setMuted(false);
        QTRY_VERIFY_WITH_TIMEOUT(!systemMuted(), 2000);

        setSystemMuted(initial);
    }

    void builder_gainEtCoupure()
    {
        MicFrameBuilder builder;
        const QByteArray pcm = sine(MicFrameBuilder::SAMPLES_PER_FRAME);

        MicFrameBuilder::Options half;
        half.gain = 0.5;
        QVector<MicFrameBuilder::Level> levels;
        QByteArray processed;
        QCOMPARE(builder.push(pcm, half, &levels, &processed).size(), 1);
        QCOMPARE(levels.size(), 1);
        // Crête de 12000 : −8,7 dBFS brut, 6 dB de moins après le gain ; RMS mesuré avant.
        QVERIFY(qAbs(levels[0].peakDb - (-14.7)) < 0.2);
        QVERIFY(qAbs(levels[0].rawRmsDb - (-11.7)) < 0.2);
        QCOMPARE(reinterpret_cast<const qint16*>(processed.constData())[100],
                 qint16(qRound(reinterpret_cast<const qint16*>(pcm.constData())[100] * 0.5)));

        MicFrameBuilder::Options muted;
        muted.muted = true;
        levels.clear();
        processed.clear();
        const QVector<QByteArray> frames = builder.push(pcm, muted, &levels, &processed);
        QCOMPARE(frames.size(), 1);                     // seq et tsSamples continuent
        QCOMPARE(sequenceOf(frames[0]), quint16(1));
        QCOMPARE(levels[0].peakDb, MicLevel::FLOOR_DB); // le PC ne reçoit rien
        QVERIFY(levels[0].rawRmsDb > -20);              // la détection de voix entend, en local
        QCOMPARE(processed, QByteArray(PCM_FRAME_BYTES, '\0'));

        MicFrameBuilder::Options local;
        local.encode = false;
        QVERIFY(builder.push(pcm, local).isEmpty());
        QCOMPARE(sequenceOf(builder.push(pcm).constFirst()), quint16(2));
    }

    void builder_echantillonCoupeEnDeux()
    {
        MicFrameBuilder builder;
        const QByteArray pcm = sine(MicFrameBuilder::SAMPLES_PER_FRAME);
        MicFrameBuilder::Options half;
        half.gain = 0.5;
        QByteArray processed;
        QVERIFY(builder.push(pcm.left(101), half, nullptr, &processed).isEmpty());
        QCOMPARE(builder.push(pcm.mid(101), half, nullptr, &processed).size(), 1);
        QCOMPARE(reinterpret_cast<const qint16*>(processed.constData())[50],
                 qint16(qRound(reinterpret_cast<const qint16*>(pcm.constData())[50] * 0.5)));
    }

    void captureLocale_sansSocket_puisArret()
    {
        MicController* mic = MicController::instance();
        QSignalSpy notified(mic, &MicController::levelChanged);
        mic->setObserved(true);
        QVERIFY(notified.wait(3000));
        QCOMPARE(mic->status(), MicController::Inactive);   // rien ne part vers le PC
        QVERIFY(m_frames.isEmpty());
        mic->setObserved(false);
        QTRY_COMPARE_WITH_TIMEOUT(mic->levelDb(), MicLevel::FLOOR_DB, 1000);
    }

    void ecoute_recoitLePcmApresGain()
    {
        const QString out = m_dir.filePath(QStringLiteral("monitor.raw"));
        m_streamer->setMonitorCommand(QStringLiteral("/bin/sh"),
                                      { QStringLiteral("-c"), QStringLiteral("exec cat > '%1'").arg(out) });
        MicController* mic = MicController::instance();
        mic->setMonitorContext(MicController::SettingsContext);
        QVERIFY(mic->setMonitoring(true));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(out).size() > 0, 3000);
        mic->setMonitorContext(MicController::NoContext);
        QVERIFY(!mic->monitoring());
    }

    void couper_envoieDuSilenceSansFermer()
    {
        MicController* mic = MicController::instance();
        mic->setMuted(true);
        startStreamer();
        QTRY_VERIFY_WITH_TIMEOUT(m_frames.size() >= 3, 5000);
        QCOMPARE(m_clients.size(), 1);
        QCOMPARE(mic->hostReceiving(), int(MicController::ReceivingOk));
        mic->setMuted(false);
    }

    void pcInjoignable_ditQuilNeRecoitPas_puisRetry()
    {
        MicController* mic = MicController::instance();
        m_closeWith = 4503;
        startStreamer();
        QTRY_COMPARE_WITH_TIMEOUT(mic->hostReceiving(), int(MicController::ReceivingFailed), 3000);
        m_closeWith = 0;
        m_streamer->retry();
        QTRY_COMPARE_WITH_TIMEOUT(mic->hostReceiving(), int(MicController::ReceivingOk), 5000);
    }

    // Reconnexions manquées : m_wanted reste vrai, une reprise est programmée ; « Réessayer » ne
    // l'attend pas.
    void retry_apresReconnexionsManquees_reconnecteSansAttendre()
    {
        MicController* mic = MicController::instance();
        const quint16 port = m_server->serverPort();
        m_server->close();
        m_streamer->start(QStringLiteral("127.0.0.1"), port, QStringLiteral("jeton-test"), m_fingerprint);
        QTRY_COMPARE_WITH_TIMEOUT(mic->hostReceiving(), int(MicController::ReceivingFailed), 3000);
        m_streamer->setRetryDelays({ 60000 });   // la reprise automatique suivante : bien trop tard
        QTest::qWait(100);

        QVERIFY(m_server->listen(QHostAddress::LocalHost, port));
        m_streamer->retry();
        QTRY_VERIFY_WITH_TIMEOUT(!m_frames.isEmpty(), 3000);
        QCOMPARE(mic->hostReceiving(), int(MicController::ReceivingOk));
    }

    // Capture locale (Réglages) qui ne livre rien : pas de session, donc ni « aucun micro » ni
    // « le PC ne reçoit pas ».
    void captureLocaleMuette_horsSession_neChangePasLEtat()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("capture impossible"));
        m_streamer->setCaptureCommand(QStringLiteral("/bin/sh"), { QStringLiteral("-c"), QStringLiteral("exec sleep 30") });
        MicController* mic = MicController::instance();
        mic->setObserved(true);
        QTest::qWait(2600);     // au-delà de SILENCE_TIMEOUT_MS
        QCOMPARE(mic->status(), MicController::Inactive);
        QCOMPARE(mic->hostReceiving(), int(MicController::ReceivingUnknown));
        QCOMPARE(mic->levelDb(), MicLevel::FLOOR_DB);
        mic->setObserved(false);
    }

    // CPP-01 / SEC-C-03 : un relevé des sources qui échoue ne dit rien du micro, jamais « ouvert ».
    void systeme_releveIncompletNeRouvrePasLeMicro()
    {
        MicController* mic = MicController::instance();
        FakePactl pactl(this);
        QVERIFY(pactl.valid());
        pactl.touch(QStringLiteral("subscribe-sleep"));
        MicSystem system;
        system.setProgram(pactl.script);
        system.start();
        QTRY_VERIFY_WITH_TIMEOUT(pactl.count(QStringLiteral("--format=json list sources")) >= 1, 3000);

        mic->setMuted(true);
        QTRY_COMPARE_WITH_TIMEOUT(pactl.muteState(), QStringLiteral("1"), 3000);
        QTRY_VERIFY_WITH_TIMEOUT(!mic->systemMutePending(), 3000);

        pactl.touch(QStringLiteral("no-sources"));
        const int before = pactl.count(QStringLiteral("--format=json list sources"));
        emit mic->sourceChanged();      // provoque un nouveau relevé
        QTRY_VERIFY_WITH_TIMEOUT(pactl.count(QStringLiteral("--format=json list sources")) > before, 3000);
        QTest::qWait(300);
        QVERIFY(mic->muted());
    }

    void systeme_releveIncompletSansMute_resteInconnu()
    {
        const QByteArray info = R"({"default_sink_name":"s","default_source_name":"src"})";
        QVERIFY(!MicSnapshot::parse(info, "[]", "[]").defaultSourceMuteKnown);
        QVERIFY(!MicSnapshot::parse(info, "[]", R"([{"name":"src"}])").defaultSourceMuteKnown);
        QVERIFY(MicSnapshot::parse(info, "[]", R"([{"name":"src","mute":false}])").defaultSourceMuteKnown);
        QVERIFY(!MicSnapshot::parse(info, "[]", "[]").headsetKnown);
        QVERIFY(MicSnapshot::parse(info, R"([{"name":"s"}])", "[]").headsetKnown);
    }

    // CPP-11 / SEC-C-06 : un pactl lent ne fige pas le fil du micro.
    void systeme_pactlLentNeBloquePasLeFil()
    {
        FakePactl pactl(this);
        QVERIFY(pactl.valid());
        pactl.touch(QStringLiteral("subscribe-sleep"));
        pactl.touch(QStringLiteral("slow-info"));
        MicSystem system;
        system.setProgram(pactl.script);
        QElapsedTimer elapsed;
        elapsed.start();
        system.start();
        QVERIFY2(elapsed.elapsed() < 500, qPrintable(QString::number(elapsed.elapsed())));
        int ticks = 0;
        QTimer timer;
        connect(&timer, &QTimer::timeout, this, [&ticks] { ticks++; });
        timer.start(20);
        QTest::qWait(500);
        QVERIFY(ticks >= 10);
    }

    // Deux demandes de coupure rapprochées : la dernière gagne, jamais l'ordre inverse.
    void systeme_coupuresRapprocheesLaDerniereGagne()
    {
        MicController* mic = MicController::instance();
        FakePactl pactl(this);
        QVERIFY(pactl.valid());
        pactl.touch(QStringLiteral("subscribe-sleep"));
        MicSystem system;
        system.setProgram(pactl.script);
        system.start();
        QTRY_VERIFY_WITH_TIMEOUT(pactl.count(QStringLiteral("--format=json list sources")) >= 1, 3000);

        mic->setMuted(true);
        mic->setMuted(false);
        mic->setMuted(true);
        QTRY_VERIFY_WITH_TIMEOUT(!mic->systemMutePending(), 3000);
        QCOMPARE(pactl.muteState(), QStringLiteral("1"));
        QVERIFY(mic->muted());
    }

    void systeme_coupureEchoueUneFoisPuisReessaieSansEvenement()
    {
        MicController* mic = MicController::instance();
        FakePactl pactl(this);
        QVERIFY(pactl.valid());
        pactl.touch(QStringLiteral("subscribe-sleep"));
        pactl.touch(QStringLiteral("fail-mute-once"));
        MicSystem system;
        system.setProgram(pactl.script);
        system.start();
        QTRY_VERIFY_WITH_TIMEOUT(pactl.count(QStringLiteral("--format=json list sources")) >= 1, 3000);
        mic->setMuted(true);
        QTRY_COMPARE_WITH_TIMEOUT(pactl.muteState(), QStringLiteral("1"), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!mic->systemMutePending(), 1000);
        QCOMPARE(pactl.count(QStringLiteral("set-source-mute src 1"))
                 + pactl.count(QStringLiteral("set-source-mute @DEFAULT_SOURCE@ 1")), 2);
    }

    // CPP-12 / SEC-C-07 : l'abonnement mort repart.
    void systeme_abonnementMortRepart()
    {
        FakePactl pactl(this);
        QVERIFY(pactl.valid());
        MicSystem system;
        system.setProgram(pactl.script);
        system.start();
        QTRY_VERIFY_WITH_TIMEOUT(pactl.count(QStringLiteral("subscribe")) >= 2, 4000);
    }

    // SEC-C-13 : le serveur n'a aucune donnée à envoyer ; un gros message coupe la connexion.
    void socket_grosMessageEntrantRompt()
    {
        m_closeWith = 0;
        connect(m_server.get(), &QWebSocketServer::newConnection, this, [this] {
            m_clients.last()->sendBinaryMessage(QByteArray(200000, 'x'));
        });
        startStreamer();
        QTRY_VERIFY_WITH_TIMEOUT(m_clients.size() >= 2, 4000);  // coupé puis reconnecté
    }

    // SEC-C-13 : un host qui accepte la connexion sans jamais répondre ne bloque pas en « connexion ».
    void socket_hostMuetALOuverture_repliParRetry()
    {
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost));
        int accepted = 0;
        connect(&silent, &QTcpServer::newConnection, this, [&] {
            accepted++;
            silent.nextPendingConnection()->setParent(&silent);     // jamais de réponse
        });
        m_streamer->setOpenTimeout(300);
        m_streamer->start(QStringLiteral("127.0.0.1"), silent.serverPort(), QStringLiteral("jeton-test"), m_fingerprint);
        QTRY_VERIFY_WITH_TIMEOUT(accepted >= 2, 4000);
    }

private:
    // Faux pactl : journalise ses arguments, garde l'état de la coupure dans un fichier.
    struct FakePactl {
        explicit FakePactl(QObject*)
        {
            if (!dir.isValid()) return;
            script = dir.filePath(QStringLiteral("pactl"));
            log = dir.filePath(QStringLiteral("log"));
            QFile file(script);
            if (!file.open(QIODevice::WriteOnly)) return;
            file.write("#!/bin/sh\n");
            file.write(R"(D=${0%/pactl}
echo "$*" >> "$D/log"
case "$*" in
  subscribe)
    [ -f "$D/subscribe-sleep" ] && exec sleep 30
    exit 0 ;;
  *" info")
    [ -f "$D/slow-info" ] && sleep 3
    echo '{"default_sink_name":"s","default_source_name":"src"}' ;;
  *"list sinks") echo '[{"name":"s","properties":{"device.bus":"pci"}}]' ;;
  *"list sources")
    [ -f "$D/no-sources" ] && exit 1
    m=false; v=; { read v < "$D/mute"; } 2>/dev/null; [ "$v" = 1 ] && m=true
    printf '[{"name":"src","mute":%s,"properties":{"device.bus":"pci"}}]\n' $m ;;
  set-source-mute*)
    if [ -f "$D/fail-mute-once" ] && [ ! -f "$D/mute-failed" ]; then
      : > "$D/mute-failed"; exit 1
    fi
    echo "$3" > "$D/mute" ;;
esac
)");
            file.close();
            file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        }
        bool valid() const { return QFileInfo(script).isExecutable(); }
        void touch(const QString& name) const { QFile file(dir.filePath(name)); QVERIFY(file.open(QIODevice::WriteOnly)); }
        int count(const QString& line) const
        {
            QFile file(log);
            if (!file.open(QIODevice::ReadOnly)) return 0;
            return file.readAll().split('\n').count(line.toUtf8());
        }
        QString muteState() const
        {
            QFile file(dir.filePath(QStringLiteral("mute")));
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
        }
        QTemporaryDir dir;
        QString script;
        QString log;
    };

    void startStreamer()
    {
        m_streamer->start(QStringLiteral("127.0.0.1"), m_server->serverPort(), QStringLiteral("jeton-test"), m_fingerprint);
    }

    QTemporaryDir m_dir;
    QSslCertificate m_certificate;
    QSslKey m_key;
    QString m_fingerprint;
    std::unique_ptr<QWebSocketServer> m_server;
    std::unique_ptr<MicStreamer> m_streamer;
    QList<QWebSocket*> m_clients;
    QList<QByteArray> m_frames;
    int m_closeWith = 0;
};

QTEST_GUILESS_MAIN(TstMicStreamer)
#include "tst_micstreamer.moc"
