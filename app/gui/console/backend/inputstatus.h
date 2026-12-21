#pragma once

// InputStatus — ce que fait l'utilisateur, pour l'UI console. Compilé dans le build
// `embedded` seulement, comme le reste de app/gui/console/ (singleton QML
// `InputStatus`).
//
//   - activité : toute touche, clic ou mouvement (la manette arrive en touches par
//     SdlGamepadKeyNavigation), pour l'écran de veille ;
//   - boutons Home (Guide), L1 et R1 de la manette : SdlGamepadKeyNavigation ne les
//     traduit en aucune touche, on lit donc leur état dans SDL (que cette navigation
//     met à jour toutes les 50 ms). Pendant un flux, Qt est suspendu : rien n'est lu ici ;
//   - manette branchée : sa famille (disposition des boutons) et sa batterie ;
//   - menu en jeu (StreamMenu) : l'accueil le prépare avant chaque flux et lit au
//     retour l'action qui a fait quitter le jeu.
// Rien n'est ouvert ni modifié côté SDL : on lit l'état des manettes que
// SdlGamepadKeyNavigation a déjà ouvertes.

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

// Roulette : des cercles au stick droit font tourner le carrousel, une jaquette tous les 30°
// (12 par tour, sens horaire = la suivante). feed() reçoit la position du stick à chaque relevé
// et rend les crans passés depuis le précédent (négatifs en sens antihoraire).
struct StickWheel
{
    int feed(int x, int y);
    bool tracking = false;
    double previous = 0;     // angle au relevé précédent (radians)
    double rest = 0;         // rotation pas encore comptée en crans
};

// Manette au stick bloqué : certains clones, recréés par Linux en appareil générique, ont leurs
// axes au minimum, et la navigation upstream envoie alors « Haut » en boucle. Une vraie manette
// est au centre à sa connexion : celle jamais vue au centre et poussée à fond est bloquée, ses
// touches de navigation (synthétiques) sont avalées, sauf si une autre manette pousse ce sens.
struct StuckSticks
{
    enum { Up = 1, Down = 2, Left = 4, Right = 8 };
    struct Pad { int id; int x; int y; int dpad; };   // stick gauche, croix enfoncée (Up|Down…)
    // Relevé de toutes les manettes : oublie les absentes ; rend celles qui viennent d'être
    // vues bloquées (pour le journal, une fois chacune).
    QList<int> feed(const QList<Pad>& pads);
    // Touche de navigation `direction`, appui ou relâchement : l'avaler ?
    bool swallow(const QList<Pad>& pads, int direction, bool press, bool spontaneous);
    QHash<int, int> state;       // par manette : 0 jamais vue au centre, 1 vue au centre, 2 bloquée
    QSet<int> swallowed;         // sens dont l'appui a été avalé : son relâchement le sera aussi
};

class InputStatus : public QObject
{
    Q_OBJECT

    // Famille de la première manette : "xbox", "playstation" ou "nintendo" ;
    // vide sans manette (ou famille inconnue).
    Q_PROPERTY(QString layout READ layout NOTIFY controllersChanged)
    // Batterie de la première manette sans fil : 0 (vide) à 3 (pleine) ; -1 si
    // filaire, sans manette ou niveau inconnu.
    Q_PROPERTY(int controllerBattery READ controllerBattery NOTIFY controllersChanged)
    // Manettes branchées (l'île de notification de la barre haute en suit les arrivées).
    Q_PROPERTY(int controllerCount READ controllerCount NOTIFY controllersChanged)
    // Les manettes branchées, dans l'ordre de SDL : { name, family, battery (0 à 3, -1) }.
    Q_PROPERTY(QVariantList controllers READ controllers NOTIFY controllersChanged)

public:
    explicit InputStatus(QObject* parent = nullptr);

    QString layout() const { return m_layout; }
    int controllerBattery() const { return m_controllerBattery; }
    int controllerCount() const { return m_controllerCount; }
    QVariantList controllers() const { return m_controllers; }

    // Menu en jeu (StreamMenu) : le nom du jeu, les actions d'alimentation et les
    // glyphes à montrer, avant chaque flux ; au retour, l'action choisie ("home",
    // "quit", "suspend", "reboot", "poweroff"), vide si le flux s'est fini autrement.
    Q_INVOKABLE void prepareStreamMenu(const QString& game, const QStringList& powerActions,
                                       const QString& buttonLayout, QObject* system = nullptr,
                                       const QVariantMap& info = QVariantMap());
    Q_INVOKABLE QString takeStreamExit();
    Q_INVOKABLE QString renderMicPreview(const QVariantMap& state) const;
    // Un son de l'interface vient d'être joué (Sounds.played) : la manette vibre selon son
    // motif (StreamMenu::rumble), à l'intensité `level` (0 : coupées, 0,6 : légères, 1 : fortes).
    Q_INVOKABLE void feedback(const QString& sound, double level);
    // Start (≡) enfoncé sur une manette, à l'instant : la navigation upstream envoie la même
    // touche Qt (Key_Hangup) pour Y et Start, le clavier à l'écran les distingue ainsi.
    Q_INVOKABLE bool startHeld() const;

    // Correspondances SDL → UI (statiques pour être vérifiables seules).
    static QString layoutForType(int sdlControllerType);
    static int batteryForPowerLevel(int sdlPowerLevel);
    // Navigation upstream (SdlGamepadKeyNavigation) : sa minuterie de lecture des manettes,
    // son seul QTimer enfant, passe de 50 à 10 ms quand elle tourne. Rend false sans minuterie.
    static bool speedUpNavigation(QObject* navigation);

signals:
    void activity();            // l'utilisateur a agi (au plus une fois toutes les 500 ms)
    void homePressed();         // bouton Home de la manette
    void bumperPressed(int direction);   // L1 (-1) ou R1 (+1)
    void triggerPressed(int direction);  // L2 (-1) ou R2 (+1), enfoncée au-delà de la moitié
    void stickPressed(int side);         // clic du stick gauche (-1, L3) ou droit (+1, R3)
    void stickTurned(int steps);         // roulette au stick droit : crans tournés (StickWheel)
    void controllersChanged();
    // Touche power de la console (Qt::Key_PowerOff, Key_PowerDown, Key_Sleep, Key_Suspend),
    // enfoncée puis relâchée ; prise avant tout le reste (elle n'atteint aucun écran).
    void powerKey(bool pressed);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void pollButtons();
    void refreshControllers();

private:
    void noteActivity();
    QList<StuckSticks::Pad> readPads();   // relevé SDL des manettes, passé à m_stuck (journal)

    QTimer m_homeTimer;
    QTimer m_controllersTimer;
    QElapsedTimer m_activityTimer;
    bool m_homeDown = false;
    bool m_leftDown = false;
    bool m_rightDown = false;
    bool m_leftTriggerDown = false;
    bool m_leftStickDown = false;
    bool m_rightStickDown = false;
    bool m_rightTriggerDown = false;
    StickWheel m_wheel;
    StuckSticks m_stuck;
    QPointer<QObject> m_navigation;       // SdlGamepadKeyNavigation (speedUpNavigation)
    bool m_navigationMissing = false;
    QString m_layout;
    int m_controllerBattery = -1;
    int m_controllerCount = 0;
    QVariantList m_controllers;
};
