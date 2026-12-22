#include "inputstatus.h"

#include <QKeyEvent>
#include <QWindow>
#include "streammenu.h"
#include "streampainter.h"
#include <QBuffer>

#include "SDL_compat.h"

#include <QCoreApplication>
#include <QEvent>
#include <QQmlEngine>
#include <QtMath>

#include <cmath>

namespace {

const int HOME_POLL_MS = 50;              // le rythme de SdlGamepadKeyNavigation
const int CONTROLLERS_POLL_MS = 2000;
const int NAVIGATION_POLL_MS = 10;        // lecture des manettes par la navigation upstream (50 d'origine)
const qint64 ACTIVITY_THROTTLE_MS = 500;
const int TRIGGER_PRESS = 16000;          // gâchette (0 à 32767) : enfoncée au-delà de la moitié
const double WHEEL_ENGAGE = 24000;        // roulette : stick poussé aux trois quarts pour qu'elle suive
const double WHEEL_RELEASE = 16000;       // et relâché sous la moitié pour qu'elle s'arrête
const double WHEEL_STEP = M_PI / 6;       // 30° par jaquette
const int STICK_CENTER = 8000;            // stick gauche vu au centre
const int STICK_PUSHED = 30000;           // le seuil de la navigation upstream

// Les sens que le stick gauche pousse, comme les lit la navigation upstream.
int stickDirections(const StuckSticks::Pad& p)
{
    return (p.y < -STICK_PUSHED ? StuckSticks::Up : 0) | (p.y > STICK_PUSHED ? StuckSticks::Down : 0)
         | (p.x < -STICK_PUSHED ? StuckSticks::Left : 0) | (p.x > STICK_PUSHED ? StuckSticks::Right : 0);
}

}

QList<int> StuckSticks::feed(const QList<Pad>& pads)
{
    QHash<int, int> next;           // les absentes sont oubliées
    QList<int> newlyStuck;
    for (const Pad& p : pads) {
        int s = state.value(p.id, 0);
        if (std::abs(p.x) < STICK_CENTER && std::abs(p.y) < STICK_CENTER) {
            s = 1;
        } else if (s == 0 && stickDirections(p) != 0) {
            s = 2;
            newlyStuck.append(p.id);
        }
        next.insert(p.id, s);
    }
    state = next;
    return newlyStuck;
}

bool StuckSticks::swallow(const QList<Pad>& pads, int direction, bool press, bool spontaneous)
{
    if (spontaneous) {
        return false;               // le vrai clavier passe toujours
    }
    if (!press) {
        return swallowed.remove(direction);   // relâchement d'un appui avalé
    }
    bool stuck = false, pushed = false;
    for (const Pad& p : pads) {
        if (state.value(p.id, 0) != 1 && stickDirections(p) != 0) {
            stuck = true;
        } else if ((p.dpad | stickDirections(p)) & direction) {
            pushed = true;          // une manette saine produit ce sens
        }
    }
    if (stuck && !pushed) {
        swallowed.insert(direction);
        return true;
    }
    return false;
}

int StickWheel::feed(int x, int y)
{
    const double r = std::hypot(double(x), double(y));
    if (r < (tracking ? WHEEL_RELEASE : WHEEL_ENGAGE)) {
        tracking = false;
        rest = 0;
        return 0;
    }
    const double angle = std::atan2(double(y), double(x));   // y vers le bas : horaire = croissant
    if (!tracking) {
        tracking = true;
        previous = angle;
        return 0;
    }
    double delta = angle - previous;
    if (delta > M_PI) delta -= 2 * M_PI;
    else if (delta < -M_PI) delta += 2 * M_PI;
    previous = angle;
    rest += delta;
    // (1e-9 : 30° tournés pile comptent pour un cran, malgré l'arrondi d'atan2)
    const int steps = int(rest / WHEEL_STEP + (rest > 0 ? 1e-9 : -1e-9));
    rest -= steps * WHEEL_STEP;
    return steps;
}

void InputStatus::prepareStreamMenu(const QString& game, const QStringList& powerActions,
                                    const QString& buttonLayout, QObject* system, const QVariantMap& info)
{
    StreamMenu::prepare(game, powerActions, buttonLayout, system, info);
}

QString InputStatus::takeStreamExit()
{
    return StreamMenu::takeExit();
}

QString InputStatus::renderMicPreview(const QVariantMap& state) const
{
    // Image en mémoire, recalculée seulement sur action : pas de fichier temporaire, pas d'audio.
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    if (!StreamPainter::paintMicPreview(state).save(&buffer, "PNG", 80)) return QString();
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(png.toBase64());
}

void InputStatus::feedback(const QString& sound, double level)
{
    StreamMenu::rumble(sound, level);
}

InputStatus::InputStatus(QObject* parent)
    : QObject(parent)
{
    QCoreApplication::instance()->installEventFilter(this);

    connect(&m_homeTimer, &QTimer::timeout, this, &InputStatus::pollButtons);
    m_homeTimer.start(HOME_POLL_MS);
    connect(&m_controllersTimer, &QTimer::timeout, this, &InputStatus::refreshControllers);
    m_controllersTimer.start(CONTROLLERS_POLL_MS);
    refreshControllers();
}

QString InputStatus::layoutForType(int sdlControllerType)
{
    switch (sdlControllerType) {
    case SDL_CONTROLLER_TYPE_PS3:
    case SDL_CONTROLLER_TYPE_PS4:
    case SDL_CONTROLLER_TYPE_PS5:
        return QStringLiteral("playstation");
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
        return QStringLiteral("nintendo");
    case SDL_CONTROLLER_TYPE_UNKNOWN:
        return QString();
    default:
        return QStringLiteral("xbox");
    }
}

int InputStatus::batteryForPowerLevel(int sdlPowerLevel)
{
    switch (sdlPowerLevel) {
    case SDL_JOYSTICK_POWER_EMPTY: return 0;
    case SDL_JOYSTICK_POWER_LOW: return 1;
    case SDL_JOYSTICK_POWER_MEDIUM: return 2;
    case SDL_JOYSTICK_POWER_FULL: return 3;
    default: return -1;      // filaire, inconnu
    }
}

bool InputStatus::eventFilter(QObject* watched, QEvent* event)
{
    // La touche power, une fois (à la fenêtre, avant les éléments), et gardée pour nous.
    if ((event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) && qobject_cast<QWindow*>(watched)) {
        const QKeyEvent* key = static_cast<const QKeyEvent*>(event);
        if (key->key() == Qt::Key_PowerOff || key->key() == Qt::Key_PowerDown
                || key->key() == Qt::Key_Sleep || key->key() == Qt::Key_Suspend) {
            if (!key->isAutoRepeat()) {
                emit powerKey(event->type() == QEvent::KeyPress);
            }
            return true;
        }
        // Navigation d'une manette au stick bloqué (StuckSticks) : avalée.
        int direction = 0;
        switch (key->key()) {
        case Qt::Key_Up: case Qt::Key_Backtab: direction = StuckSticks::Up; break;
        case Qt::Key_Tab: direction = key->modifiers() & Qt::ShiftModifier ? StuckSticks::Up : StuckSticks::Down; break;
        case Qt::Key_Down: direction = StuckSticks::Down; break;
        case Qt::Key_Left: direction = StuckSticks::Left; break;
        case Qt::Key_Right: direction = StuckSticks::Right; break;
        default: break;
        }
        if (direction != 0 && m_stuck.swallow(readPads(), direction, event->type() == QEvent::KeyPress,
                                              event->spontaneous())) {
            return true;
        }
    }
    switch (event->type()) {
    case QEvent::KeyPress:
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove:
    case QEvent::Wheel:
    case QEvent::TouchBegin:
        noteActivity();
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

void InputStatus::noteActivity()
{
    if (!m_activityTimer.isValid() || m_activityTimer.elapsed() >= ACTIVITY_THROTTLE_MS) {
        m_activityTimer.restart();
        emit activity();
    }
}

bool InputStatus::startHeld() const
{
    if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER)) {
        return false;
    }
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        SDL_GameController* gc = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (gc != nullptr && SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_START)) {
            return true;
        }
    }
    return false;
}

QList<StuckSticks::Pad> InputStatus::readPads()
{
    QList<StuckSticks::Pad> pads;
    if (SDL_WasInit(SDL_INIT_GAMECONTROLLER)) {
        for (int i = 0; i < SDL_NumJoysticks(); i++) {
            const int id = SDL_JoystickGetDeviceInstanceID(i);
            SDL_GameController* gc = SDL_GameControllerFromInstanceID(id);
            if (gc == nullptr) {
                continue;           // pas ouverte par la navigation : elle n'envoie rien
            }
            auto down = [gc](SDL_GameControllerButton b) { return SDL_GameControllerGetButton(gc, b) != 0; };
            pads.append({ id, SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX),
                          SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY),
                          (down(SDL_CONTROLLER_BUTTON_DPAD_UP) ? StuckSticks::Up : 0)
                              | (down(SDL_CONTROLLER_BUTTON_DPAD_DOWN) ? StuckSticks::Down : 0)
                              | (down(SDL_CONTROLLER_BUTTON_DPAD_LEFT) ? StuckSticks::Left : 0)
                              | (down(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) ? StuckSticks::Right : 0) });
        }
    }
    for (const int id : m_stuck.feed(pads)) {
        SDL_GameController* gc = SDL_GameControllerFromInstanceID(id);
        const char* name = SDL_GameControllerName(gc);
        qInfo().noquote() << QStringLiteral("InputStatus: manette \"%1\" (%2:%3) : stick gauche bloqué depuis sa connexion, sa navigation est ignorée")
                             .arg(QString::fromUtf8(name != nullptr ? name : ""))
                             .arg(SDL_GameControllerGetVendor(gc), 4, 16, QLatin1Char('0'))
                             .arg(SDL_GameControllerGetProduct(gc), 4, 16, QLatin1Char('0'));
    }
    return pads;
}

// La navigation upstream ne lit les manettes que toutes les 50 ms : chaque appui attendait
// 25 ms en moyenne avant d'agir (le clavier, lui, est immédiat ; ressenti par Marco). Sa
// minuterie repart à 50 ms à chaque reprise du focus (updateTimerState) : rappelé à chaque
// relevé. Le fichier upstream n'est pas touché ; le build vanilla n'a pas InputStatus.
bool InputStatus::speedUpNavigation(QObject* navigation)
{
    QTimer* timer = navigation ? navigation->findChild<QTimer*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
    if (timer == nullptr) {
        return false;
    }
    if (timer->isActive() && timer->interval() > NAVIGATION_POLL_MS) {
        timer->setInterval(NAVIGATION_POLL_MS);
    }
    return true;
}

void InputStatus::pollButtons()
{
    if (m_navigation == nullptr && !m_navigationMissing) {
        if (QQmlEngine* engine = qmlEngine(this)) {   // (pas encore là au premier relevé : on réessaie)
            const int type = qmlTypeId("SdlGamepadKeyNavigation", 1, 0, "SdlGamepadKeyNavigation");
            m_navigation = type >= 0 ? engine->singletonInstance<QObject*>(type) : nullptr;
            m_navigationMissing = !speedUpNavigation(m_navigation);
            if (m_navigationMissing) {
                qWarning("InputStatus: minuterie de la navigation upstream introuvable, manettes lues toutes les 50 ms");
            } else {
                qInfo("InputStatus: navigation des manettes lue toutes les %d ms", NAVIGATION_POLL_MS);
            }
        }
    }
    else if (m_navigation != nullptr) {
        speedUpNavigation(m_navigation);
    }
    readPads();                     // manettes au stick bloqué (StuckSticks)
    bool home = false, left = false, right = false, leftTrigger = false, rightTrigger = false;
    bool leftStick = false, rightStick = false;
    int wheelX = 0, wheelY = 0;           // le stick droit le plus poussé, toutes manettes
    if (SDL_WasInit(SDL_INIT_GAMECONTROLLER)) {
        for (int i = 0; i < SDL_NumJoysticks(); i++) {
            SDL_GameController* gc = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
            if (gc != nullptr) {
                home |= SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_GUIDE) != 0;
                left |= SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) != 0;
                right |= SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) != 0;
                leftTrigger |= SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > TRIGGER_PRESS;
                rightTrigger |= SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > TRIGGER_PRESS;
                leftStick |= SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_LEFTSTICK) != 0;
                rightStick |= SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_RIGHTSTICK) != 0;
                const int rx = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_RIGHTX);
                const int ry = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_RIGHTY);
                if (std::hypot(double(rx), double(ry)) > std::hypot(double(wheelX), double(wheelY))) {
                    wheelX = rx;
                    wheelY = ry;
                }
            }
        }
    }
    if (const int steps = m_wheel.feed(wheelX, wheelY)) {
        noteActivity();
        emit stickTurned(steps);
    }
    // Sur l'appui seulement (front montant)
    if (home && !m_homeDown) {
        noteActivity();
        emit homePressed();
    }
    if (left && !m_leftDown) {
        noteActivity();
        emit bumperPressed(-1);
    }
    if (right && !m_rightDown) {
        noteActivity();
        emit bumperPressed(1);
    }
    if (leftTrigger && !m_leftTriggerDown) {
        noteActivity();
        emit triggerPressed(-1);
    }
    if (rightTrigger && !m_rightTriggerDown) {
        noteActivity();
        emit triggerPressed(1);
    }
    if (leftStick && !m_leftStickDown) {
        noteActivity();
        emit stickPressed(-1);
    }
    if (rightStick && !m_rightStickDown) {
        noteActivity();
        emit stickPressed(1);
    }
    m_leftStickDown = leftStick;
    m_rightStickDown = rightStick;
    m_leftTriggerDown = leftTrigger;
    m_rightTriggerDown = rightTrigger;
    m_homeDown = home;
    m_leftDown = left;
    m_rightDown = right;
}

void InputStatus::refreshControllers()
{
    QVariantList controllers;
    if (SDL_WasInit(SDL_INIT_GAMECONTROLLER)) {
        for (int i = 0; i < SDL_NumJoysticks(); i++) {
            if (!SDL_IsGameController(i)) {
                continue;
            }
            SDL_Joystick* joystick = SDL_JoystickFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
            const char* name = SDL_GameControllerNameForIndex(i);
            controllers.append(QVariantMap {
                { QStringLiteral("name"), QString::fromUtf8(name != nullptr ? name : "") },
                { QStringLiteral("family"), layoutForType(SDL_GameControllerTypeForIndex(i)) },
                { QStringLiteral("battery"), joystick != nullptr
                      ? batteryForPowerLevel(SDL_JoystickCurrentPowerLevel(joystick)) : -1 },
            });
        }
    }
    // Famille et batterie : celles de la première.
    const QVariantMap first = controllers.isEmpty() ? QVariantMap() : controllers.first().toMap();
    const QString layout = first.value(QStringLiteral("family")).toString();
    const int battery = first.value(QStringLiteral("battery"), -1).toInt();
    const int count = controllers.size();
    if (controllers != m_controllers) {
        m_controllers = controllers;
        m_layout = layout;
        m_controllerBattery = battery;
        m_controllerCount = count;
        emit controllersChanged();
    }
}
