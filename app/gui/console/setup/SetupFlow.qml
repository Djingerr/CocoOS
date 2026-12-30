import QtQuick
import QtQuick.Effects
import ".."

// Première configuration CocoOS (SPEC 5.9) : Bonjour → Langue → Wi-Fi → PC → code → Bibliothèque
// → « Tout est prêt » → accueil. Plein écran, par-dessus l'accueil, sur le canevas. Les étapes
// (`step`) : "hello", "language", "wifi", "pc", "pair", "library". La flèche simple (A : étape
// suivante, B : précédente) est ici ; ce qui touche au système (réseau, PC, appairage) est
// signalé, et l'appelant fait avancer (`go`) quand c'est fait. Aucune dépendance Moonlight.
FocusScope {
    id: root

    property string step: "hello"
    // La première étape : "hello" ; "pc" pour « Ajouter un PC » (B y referme, et le code fait
    // revenir à l'accueil : `closeRequested`).
    property string firstStep: "hello"
    property bool shown: false
    property bool padReady: false

    // Langue : [{ label }], la choisie, et la ligne « Région … · clavier … · format … ».
    property var languages: []
    property int languageIndex: 0
    property string regionText: ""
    // Wi-Fi : sans Wi-Fi (NetworkManager absent), l'étape est sautée.
    property bool wifiAvailable: true
    property var networks: []            // WifiSetup.networks
    property bool wifiScanning: false
    // PC : [{ name, detail, pill: { text, accent } }], le réseau (« LIVEBOX-7A3C »).
    property var hosts: []
    // Connexion (test de débit) et comptes de jeux : les lignes, faites par l'appelant ; ses lignes
    // d'action et de choix lui reviennent (« continue » fait avancer ici).
    property var speedRows: []
    property var accountRows: []
    // Profil : le prénom et la photo du profil actif (ProfileAvatar), les lignes (faites par l'appelant).
    property var profileRows: []
    property string profileName: ""
    property string profilePhoto: ""
    property color profileColor: Theme.accent
    signal profileAction(string key)
    // Compte Steam du profil (écran « Votre compte Steam ») : les lignes, faites par l'appelant.
    property var steamRows: []
    property string steamText: ""
    signal steamAction(string key)
    // Récapitulatif de la fin (« Marco · Steam : Djinger · 42 jeux »).
    property alias summary: finishPage.summary
    signal speedAction(string key)
    signal speedChanged(string key, int index)
    signal accountAction(string key)
    property bool hostScanning: false
    property string lanName: ""
    property string notice: ""           // sous la liste : échec d'un ajout, d'une connexion
    // « Installer Apollo et HostCompanion » : l'adresse et son code QR (lignes de « 0 » / « 1 »,
    // SystemStatus.qrRows) ; sans adresse, la ligne n'apparaît pas.
    property string installUrl: ""
    property var installQr: []
    // Code : cf. SetupPair.
    property alias pair: pairPage
    // Bibliothèque : cf. SetupLibrary ; `libraryText` sous le titre.
    property alias library: libraryPage
    property string libraryText: ""
    property bool libraryReady: false    // toutes les jaquettes sont là

    signal languageChosen(int index)
    signal networkChosen(string ssid)
    signal otherNetwork()
    signal rescanNetworks()
    signal hostChosen(int index)
    signal addHost()
    signal rescanHosts()
    signal pairCancelled()
    signal prefChanged(string key, int index)
    signal prefAction(string key)
    signal closeRequested()
    signal homeReturn()                  // la fin : l'accueil revient (en éventail)
    signal finished()

    function helloDiscRect() { return helloPage.discRect() }
    // L'étape `next` s'affiche (et prend la manette).
    function go(next) {
        if ((shown && finishing) || next === step) return
        helloPage.pressing = false
        libraryPage.pressing = false
        forward = order.indexOf(next) > order.indexOf(step)
        step = next
        notice = ""
        if (next === "wifi" || next === "pc") lists[next].reset()
        if (next === "pair") pairPage.reset()
        Qt.callLater(focusStep)
    }
    function focusStep() {
        var page = { hello: helloPage, language: languageList, wifi: wifiList, pc: pcList, install: installPage,
                     pair: pairPage, profile: profileList, steam: steamList, speed: speedList, accounts: accountList, library: libraryPage.list }[step]
        if (page) page.forceActiveFocus()
    }
    function back() {
        if (!shown || finishing || (step === "pair" && pairPage.done)) return
        if (step === firstStep && step !== "hello") {
            Sounds.play("back")
            closeRequested()
            return
        }
        var prev = { language: "hello", wifi: "language", pc: wifiAvailable ? "wifi" : "language",
                     install: "pc", pair: "pc", speed: "pc", profile: "speed", steam: "profile", accounts: "steam", library: "accounts" }[step]
        if (!prev) return
        Sounds.play("back")
        if (step === "pair") pairCancelled()
        go(prev)
    }
    function finish() {
        if (finishing) return
        finishing = true
        Sounds.play("select")
        finishPage.start()
    }
    property bool finishing: false
    property bool forward: true
    readonly property var order: ["hello", "language", "wifi", "pc", "install", "pair", "speed", "profile", "steam", "accounts", "library"]
    readonly property var lists: ({ wifi: wifiList, pc: pcList })

    readonly property bool present: shown || fade.running
    visible: present
    opacity: shown ? 1 : 0
    Behavior on opacity { NumberAnimation { id: fade; duration: Theme.setupSwapIn } }
    onShownChanged: {
        if (shown) {
            finishing = false
            finishPage.reset()
            Sounds.ambiance("amb_appairage")
        } else {
            finishing = false
            Sounds.ambiance("")
        }
    }
    onActiveFocusChanged: if (!activeFocus) { helloPage.pressing = false; libraryPage.pressing = false }

    Keys.onEscapePressed: if (shown && !finishing) back()
    // Y : actualiser (Wi-Fi, PC) ; Start (même touche) : commencer, à la bibliothèque.
    property var startDown: null
    Keys.onPressed: function(event) {
        if (!shown || finishing || event.key !== Qt.Key_Hangup || event.isAutoRepeat) return
        event.accepted = true
        if (step === "library") {
            if (startDown === null || startDown()) libraryPage.pressing = true
        } else if (step === "wifi") {
            Sounds.play("select")
            rescanNetworks()
        } else if (step === "pc") {
            Sounds.play("select")
            rescanHosts()
        } else if (step === "speed") {
            Sounds.play("select")
            speedAction("retest")
        } else if (step === "accounts") {
            Sounds.play("select")
            accountAction("refresh")
        } else if (step === "steam") {
            Sounds.play("select")
            steamAction("refresh")
        }
    }
    Keys.onReleased: function(event) {
        if (event.key === Qt.Key_Hangup && !event.isAutoRepeat && libraryPage.pressing) {
            libraryPage.pressing = false
            if (shown && !finishing && step === "library")
                finish()
        }
    }

    Rectangle { anchors.fill: parent; color: Theme.background }

    // Lueurs : l'orange en bas, un bleu en haut à droite ; elles dérivent lentement.
    Item {
        id: aurora
        anchors.fill: parent
        visible: !Theme.lite
        opacity: finishPage.running && finishPage.leaving ? 0.6 : 1
        property real drift: 0
        SequentialAnimation on drift {
            running: root.shown && !Theme.reducedMotion && !Theme.lite
            loops: Animation.Infinite
            NumberAnimation { to: 1; duration: Theme.setupDrift; easing.type: Easing.InOutSine }
            NumberAnimation { to: 0; duration: Theme.setupDrift; easing.type: Easing.InOutSine }
        }
        transform: [
            Scale { origin.x: aurora.width / 2; origin.y: aurora.height / 2
                    xScale: 1 + (Theme.setupDriftScale - 1) * aurora.drift; yScale: xScale },
            Translate { x: Theme.setupDriftBy.x * aurora.drift; y: Theme.setupDriftBy.y * aurora.drift }
        ]
        readonly property bool hello: root.step === "hello"
        Glow {
            x: parent.width / 2 + (aurora.hello ? Theme.helloGlowLow.x : Theme.setupGlowLow.x)
            y: aurora.hello ? Theme.helloGlowLow.y : Theme.setupGlowLow.y
            width: Theme.setupGlowLow.width
            height: aurora.hello ? Theme.helloGlowLow.height : Theme.setupGlowLow.height
            color: aurora.hello ? Theme.helloGlowAccent : Theme.setupGlowAccent
            Behavior on y { NumberAnimation { duration: Theme.setupGlowShift; easing.type: Easing.InOutQuad } }
            Behavior on height { NumberAnimation { duration: Theme.setupGlowShift; easing.type: Easing.InOutQuad } }
        }
        Glow {
            x: parent.width / 2 + Theme.setupGlowHigh.x; y: Theme.setupGlowHigh.y
            width: Theme.setupGlowHigh.width; height: Theme.setupGlowHigh.height
            color: Theme.setupGlowBlue
        }
        Glow {
            x: Theme.helloGlowCorner.x; y: Theme.helloGlowCorner.y
            width: Theme.helloGlowCorner.width; height: Theme.helloGlowCorner.height
            color: Theme.helloGlowCornerInk
            opacity: aurora.hello ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.setupGlowShift } }
        }
    }

    // Le contenu des étapes ; il s'efface en se floutant à la fin (MotionSetupFin).
    Item {
        id: content
        anchors.fill: parent
        enabled: root.shown && !root.finishing
        opacity: finishPage.leaving ? 0 : 1
        scale: finishPage.leaving ? 1 - (1 - Theme.finScale) * Theme.move : 1
        property real blurPx: finishPage.leaving && !Theme.reducedMotion ? Theme.finBlur : 0
        Behavior on opacity { enabled: root.visible; NumberAnimation { duration: Theme.finFade } }
        Behavior on scale { enabled: root.visible; NumberAnimation { duration: Theme.finShrink; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveExit } }
        Behavior on blurPx { enabled: root.visible; NumberAnimation { duration: Theme.finFade } }
        layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software && GraphicsInfo.api !== GraphicsInfo.Unknown
                       && !Theme.reducedMotion && opacity > 0 && blurPx > 0.05
        layer.smooth: true
        layer.textureSize: Qt.size(Math.max(1, Math.ceil(width * Theme.scale * Math.max(1, Screen.devicePixelRatio))),
                                   Math.max(1, Math.ceil(height * Theme.scale * Math.max(1, Screen.devicePixelRatio))))
        layer.effect: MultiEffect { blurEnabled: true; blurMax: 16; blur: content.blurPx / 16 }

        // En-tête : trois points (l'étape en cours étirée, les faites plus claires) et le libellé.
        readonly property int stepNumber: ({ wifi: 1, pc: 2, install: 2, pair: 2, speed: 2, profile: 3, steam: 3, accounts: 3, library: 4 })[root.step] || 0
        readonly property var stepNames: [qsTr("RÉSEAU"), qsTr("PC"), qsTr("VOUS"), qsTr("CONSOLE")]
        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.setupDotsTop
            spacing: Theme.setupStepGap
            opacity: content.stepNumber > 0 ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.setupSwapOut } }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.setupDotGap
                Repeater {
                    model: 4
                    Rectangle {
                        required property int index
                        readonly property int n: index + 1
                        width: n === content.stepNumber ? Theme.setupDotActive : Theme.setupDot
                        height: Theme.setupDot; radius: height / 2
                        color: n === content.stepNumber ? Theme.accent : n < content.stepNumber ? Theme.setupDotDone : Theme.setupDotTodo
                        Behavior on width { NumberAnimation { duration: Theme.setupSwapIn; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveMain } }
                        Behavior on color { ColorAnimation { duration: Theme.setupSwapIn } }
                    }
                }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                // Un nouveau profil (« + » de Qui joue ?) rejoue seulement « Vous » : pas d'étapes à compter.
                text: root.firstStep === "profile" ? qsTr("NOUVEAU PROFIL")
                    : qsTr("ÉTAPE %1 SUR %2 · %3").arg(Math.max(1, content.stepNumber)).arg(4)
                          .arg(content.stepNames[Math.max(1, content.stepNumber) - 1])
                color: Theme.ink3
                font.family: Theme.fontUi; font.pixelSize: Theme.setupStepSize; font.weight: Font.DemiBold
                font.letterSpacing: 0.08 * Theme.setupStepSize
            }
        }

        // Une étape : elle s'efface vite, la suivante monte de 12 px en apparaissant.
        component Page: FocusScope {
            id: page
            property string key
            property string title
            property string text
            readonly property bool on: root.step === key
            readonly property real titleTop: key === "language" ? Theme.setupTitleTopBare : Theme.setupTitleTop
            anchors.fill: parent
            enabled: on && !root.finishing
            opacity: 0
            visible: opacity > 0
            property real rise: 0
            transform: Translate { y: page.rise }
            // (à la main : une pause qui dépendrait de `on` serait lue périmée, cf. CLAUDE.md)
            Component.onCompleted: if (on) opacity = 1
            onOnChanged: {
                enter.stop(); leave.stop()
                var shift = (root.forward ? Theme.setupSwapShift : -Theme.setupSwapShift) * Theme.move
                if (on) {
                    rise = shift
                    enter.restart()
                } else {
                    leaveRise.to = -shift
                    leave.restart()
                }
            }
            SequentialAnimation {
                id: enter
                PauseAnimation { duration: Theme.setupSwapOut }
                ParallelAnimation {
                    NumberAnimation { target: page; property: "opacity"; to: 1; duration: Theme.setupSwapIn }
                    NumberAnimation { target: page; property: "rise"; to: 0; duration: Theme.setupSwapIn; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveMain }
                }
            }
            ParallelAnimation {
                id: leave
                NumberAnimation { target: page; property: "opacity"; to: 0; duration: Theme.setupSwapOut }
                NumberAnimation { id: leaveRise; target: page; property: "rise"; duration: Theme.setupSwapOut; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveExit }
            }
            Text {
                textFormat: Text.PlainText
                visible: page.title !== ""
                width: parent.width
                y: page.titleTop
                horizontalAlignment: Text.AlignHCenter
                text: page.title
                color: Theme.ink
                font.family: Theme.fontUi; font.pixelSize: Theme.setupTitleSize; font.weight: Font.DemiBold
                font.letterSpacing: -0.03 * Theme.setupTitleSize
            }
            Text {
                textFormat: Text.PlainText
                visible: page.text !== ""
                x: (parent.width - width) / 2
                y: page.titleTop + Theme.setupTextGap
                width: Theme.setupTextWidth
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                lineHeightMode: Text.FixedHeight
                lineHeight: 1.5 * Theme.setupTextSize
                text: page.text
                color: Theme.ink2
                font.family: Theme.fontUi; font.pixelSize: Theme.setupTextSize; font.weight: Font.Medium
            }
        }
        component Legend: ControllerLegend {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.canvasHeight - Theme.legendBottomCoco - height
            spacing: Theme.offlineLegendGap
            textSize: Theme.legendSizeCoco
            glyphGap: Theme.legendGlyphGapCoco
        }
        component Notice: Text {
            textFormat: Text.PlainText
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: root.notice
            visible: text !== ""
            color: Theme.poor
            font.family: Theme.fontUi; font.pixelSize: Theme.setupNoteSize; font.weight: Font.Medium
        }

        // --- Bonjour ---
        Page {
            key: "hello"
            SetupHello {
                id: helloPage
                anchors.fill: parent
                focus: true
                running: root.shown && root.step === "hello"
                padReady: root.padReady
                Keys.onReturnPressed: function(event) { if (!event.isAutoRepeat) pressing = true }
                Keys.onEnterPressed: function(event) { if (!event.isAutoRepeat) pressing = true }
                Keys.onReleased: function(event) {
                    if (!pressing || event.isAutoRepeat || event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter) return
                    pressing = false
                    Sounds.play("select")
                    root.go("language")
                }
                HoverArea { anchors.fill: parent; onClicked: { Sounds.play("select"); root.go("language") } }
            }
        }

        // --- Langue ---
        Page {
            key: "language"
            title: qsTr("Choisissez votre langue")
            text: qsTr("Vous pourrez la changer plus tard dans Réglages › Général.")
            Column {
                x: (parent.width - width) / 2
                y: Theme.setupListTopBare
                width: Theme.setupLanguageWidth
                spacing: Theme.setupNoteGap
                SettingsList {
                    id: languageList
                    width: parent.width; height: contentHeight
                    metrics: Theme.listSettings
                    built: visible
                    focus: true
                    rows: root.languages.map(function(l, i) {
                        return { key: "" + i, label: l.label, action: true, chevron: false, check: i === root.languageIndex, group: "languages" }
                    })
                    onActionRequested: function(key) {
                        root.languageChosen(Number(key))
                        root.go(root.wifiAvailable ? "wifi" : "pc")
                    }
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: root.regionText
                    color: Theme.setupNoteInk
                    font.family: Theme.fontUi; font.pixelSize: Theme.setupNoteSize; font.weight: Font.Medium
                }
            }
            Legend { hints: [ { glyph: "A", label: qsTr("Choisir") }, { glyph: "B", label: qsTr("Retour") } ]
                     pressing: languageList.pressing
                     onTriggered: function(glyph) { if (glyph === "A") languageList.activate(); else if (glyph === "B") root.back() } }
        }

        // --- Wi-Fi ---
        Page {
            key: "wifi"
            title: qsTr("Connectez la console à Internet")
            text: qsTr("Pour une latence minimale, branchez le PC en Ethernet et placez la console sur le même réseau en 5 GHz.")
            Column {
                x: (parent.width - width) / 2
                y: Theme.setupListTop
                width: Theme.setupWifiWidth
                spacing: Theme.setupNoteGap
                SettingsList {
                    id: wifiList
                    width: parent.width
                    height: Math.min(contentHeight, wifiLegend.y - Theme.setupListTop - Theme.setupNoteGap
                                     - (wifiNotice.visible ? wifiNotice.height + Theme.setupNoteGap : 0))
                    metrics: Theme.listSettings
                    built: visible
                    focus: true
                    rows: {
                        var nets = root.networks
                        // La bande, seulement quand un réseau voisin porte presque le même nom
                        // (« Livebox-7A3C » et « Livebox-7A3C_2.4G »).
                        var twin = function(a) {
                            return nets.some(function(b) { return b !== a && (b.ssid.indexOf(a.ssid) === 0 || a.ssid.indexOf(b.ssid) === 0) })
                        }
                        var band = function(f) { return f > 5900 ? qsTr("6 GHz") : f > 4900 ? qsTr("5 GHz") : f > 0 ? qsTr("2,4 GHz") : "" }
                        var rows = nets.map(function(n) {
                            return { key: "wifi:" + n.ssid, label: n.ssid, action: true, chevron: false, lock: n.secured,
                                     bars: n.bars, check: n.active, value: twin(n) ? band(n.frequency || 0) : "",
                                     group: "networks", section: qsTr("Réseaux Wi-Fi"), sectionBusy: root.wifiScanning }
                        })
                        if (rows.length === 0 && root.wifiScanning)
                            rows.push({ key: "none", label: qsTr("Recherche des réseaux…"), group: "networks",
                                        section: qsTr("Réseaux Wi-Fi"), sectionBusy: true })
                        return rows.concat([ { key: "other", label: qsTr("Autre réseau…"), action: true,
                                               tile: { color: "transparent", icon: "plus" },
                                               group: "others", section: qsTr("Autres options") } ])
                    }
                    onActionRequested: function(key) {
                        if (key === "other") root.otherNetwork()
                        else if (key.indexOf("wifi:") === 0) root.networkChosen(key.slice(5))
                    }
                }
                Notice { id: wifiNotice }
            }
            Legend { id: wifiLegend
                     built: true
                     hints: [ { glyph: "A", label: qsTr("Choisir") }, { glyph: "Y", label: qsTr("Actualiser") },
                              { glyph: "B", label: qsTr("Retour") } ]
                     pressing: wifiList.pressing
                     onTriggered: function(glyph) {
                         if (glyph === "A") wifiList.activate()
                         else if (glyph === "Y") root.rescanNetworks()
                         else if (glyph === "B") root.back()
                     } }
        }

        // --- PC ---
        Page {
            key: "pc"
            title: qsTr("Choisissez votre PC")
            text: qsTr("Lancez Apollo sur le PC. HostCompanion ajoute vos jeux Playnite, leurs jaquettes et leurs informations.")
            Column {
                x: (parent.width - width) / 2
                y: Theme.setupListTop
                width: Theme.setupPcWidth
                spacing: Theme.setupNoteGap
                SettingsList {
                    id: pcList
                    width: parent.width
                    height: Math.min(contentHeight, pcLegend.y - Theme.setupListTop - Theme.setupNoteGap
                                     - (pcNotice.visible ? pcNotice.height + Theme.setupNoteGap : 0))
                    metrics: Theme.listSettings
                    built: visible
                    focus: true
                    rows: {
                        var section = root.lanName !== "" ? qsTr("PC trouvés sur %1").arg(root.lanName) : qsTr("PC trouvés sur le réseau")
                        var rows = root.hosts.map(function(h, i) {
                            return { key: "pc:" + i, label: h.name, sub: h.detail, action: true, pill: h.pill,
                                     height: Theme.setupPcRow, tile: { color: "transparent", icon: "monitor", size: Theme.setupPcIcon },
                                     group: "hosts", section: section, sectionBusy: root.hostScanning }
                        })
                        if (rows.length === 0 && root.hostScanning)
                            rows.push({ key: "none", label: qsTr("Recherche de votre PC…"), group: "hosts",
                                        section: section, sectionBusy: true })
                        return rows.concat([ { key: "address", label: qsTr("Ajouter avec une adresse IP"), action: true,
                                               tile: { color: "transparent", icon: "globe", size: 18 },
                                               group: "others", section: qsTr("Autres options") } ],
                                           root.installUrl === "" ? [] : [
                                             { key: "install", label: qsTr("Installer Apollo et HostCompanion"), action: true,
                                               value: qsTr("Code QR"), tile: { color: "transparent", icon: "qr", size: 18 },
                                               group: "others" } ])
                    }
                    onActionRequested: function(key) {
                        if (key === "address") root.addHost()
                        else if (key === "install") root.go("install")
                        else if (key.indexOf("pc:") === 0) root.hostChosen(Number(key.slice(3)))
                    }
                }
                Notice { id: pcNotice }
            }
            Legend { id: pcLegend
                     built: true
                     hints: [ { glyph: "A", label: qsTr("Associer") }, { glyph: "Y", label: qsTr("Actualiser") },
                              { glyph: "B", label: qsTr("Retour") } ]
                     pressing: pcList.pressing
                     onTriggered: function(glyph) {
                         if (glyph === "A") pcList.activate()
                         else if (glyph === "Y") root.rescanHosts()
                         else if (glyph === "B") root.back()
                     } }
        }

        // --- Installer Apollo et HostCompanion (hors maquette) : le code QR de la page ---
        Page {
            id: installPage
            key: "install"
            title: qsTr("Installer Apollo et HostCompanion")
            text: qsTr("Scannez ce code avec votre téléphone pour ouvrir la page d’installation, ou saisissez l’adresse dans le navigateur du PC.")
            QrCard {
                id: qrCard
                x: (parent.width - width) / 2
                y: Theme.setupListTop + Theme.qrTopGap
                rows: root.installQr
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                y: qrCard.y + qrCard.height + Theme.qrUrlGap
                horizontalAlignment: Text.AlignHCenter
                text: root.installUrl
                color: Theme.ink2
                font.family: Theme.fontUi; font.pixelSize: Theme.setupTextSize; font.weight: Font.Medium
            }
            Legend { hints: [ { glyph: "B", label: qsTr("Retour") } ]
                     onTriggered: function(glyph) { if (glyph === "B") root.back() } }
        }

        // --- Code ---
        Page {
            key: "pair"
            SetupPair {
                id: pairPage
                anchors.fill: parent
                focus: true
                onContinued: root.firstStep === "pc" ? root.closeRequested() : root.go("speed")
                onBackRequested: root.back()
            }
        }

        // --- Profil : qui êtes-vous ? (prénom, photo) ---
        Page {
            key: "profile"
            title: qsTr("Qui êtes-vous ?")
            text: qsTr("Votre prénom et votre photo s'affichent sur l'accueil, pour changer de profil d'un geste.")
            ProfileAvatar {
                x: (parent.width - width) / 2
                y: Theme.setupListTop - 34
                size: 96
                name: root.profileName
                photo: root.profilePhoto
                color: root.profileColor
            }
            SettingsList {
                id: profileList
                x: (parent.width - width) / 2
                y: Theme.setupListTop + 82
                width: Theme.setupLanguageWidth; height: contentHeight
                metrics: Theme.listSettings
                built: visible
                focus: true
                rows: root.profileRows
                onActionRequested: function(key) { root.profileAction(key) }   // (« continue » : le code d'abord, puis go("speed"))
            }
            Legend { hints: [ { glyph: "A", label: qsTr("Choisir") }, { glyph: "B", label: qsTr("Retour") } ]
                     pressing: profileList.pressing
                     onTriggered: function(glyph) {
                         if (glyph === "A") profileList.activate()
                         else if (glyph === "B") root.back()
                     } }
        }

        // --- Votre compte Steam : celui dont le profil voit les jeux (« continue » : décidé par l'appelant) ---
        Page {
            key: "steam"
            title: qsTr("Votre compte Steam")
            text: root.steamText
            SettingsList {
                id: steamList
                x: (parent.width - width) / 2
                y: Theme.setupListTop
                width: Theme.setupLanguageWidth
                height: Math.min(contentHeight, root.height - Theme.setupListTop - Theme.libPrefsBottom)
                metrics: Theme.listSettings
                built: visible
                focus: true
                rows: root.steamRows
                onActionRequested: function(key) { root.steamAction(key) }
            }
            Legend { hints: [ { glyph: "A", label: qsTr("Choisir") }, { glyph: "Y", label: qsTr("Actualiser") },
                              { glyph: "B", label: qsTr("Retour") } ]
                     pressing: steamList.pressing
                     onTriggered: function(glyph) {
                         if (glyph === "A") steamList.activate()
                         else if (glyph === "Y") root.steamAction("refresh")
                         else if (glyph === "B") root.back()
                     } }
        }

        // --- Connexion : le débit vers le PC, la qualité d'image conseillée ---
        Page {
            key: "speed"
            title: qsTr("Test de la connexion")
            text: qsTr("Quelques secondes pour choisir la meilleure image entre la console et votre PC.")
            SettingsList {
                id: speedList
                x: (parent.width - width) / 2
                y: Theme.setupListTop
                width: Theme.setupLanguageWidth; height: contentHeight
                metrics: Theme.listSettings
                built: visible
                focus: true
                rows: root.speedRows
                onChanged: function(key, index) { root.speedChanged(key, index) }
                onActionRequested: function(key) { if (key === "continue") root.go("profile"); else root.speedAction(key) }
            }
            Legend { hints: [ { glyph: "A", label: qsTr("Choisir") }, { glyph: "Y", label: qsTr("Refaire le test") },
                              { glyph: "B", label: qsTr("Retour") } ]
                     pressing: speedList.pressing
                     onTriggered: function(glyph) {
                         if (glyph === "A") speedList.activate()
                         else if (glyph === "Y") root.speedAction("retest")
                         else if (glyph === "B") root.back()
                     } }
        }

        // --- Comptes de jeux : les magasins de Playnite sur le PC ---
        Page {
            key: "accounts"
            title: qsTr("Vos autres magasins")
            text: qsTr("Epic, GOG… connectés sur votre PC. Pour l'instant, leurs jeux sont partagés par tous les profils.")
            SettingsList {
                id: accountList
                x: (parent.width - width) / 2
                y: Theme.setupListTop
                width: Theme.setupLanguageWidth
                height: Math.min(contentHeight, root.height - Theme.setupListTop - Theme.libPrefsBottom)
                metrics: Theme.listSettings
                built: visible
                focus: true
                rows: root.accountRows
                onActionRequested: function(key) { if (key === "continue") root.go("library"); else root.accountAction(key) }
            }
            Legend { hints: [ { glyph: "A", label: qsTr("Choisir") }, { glyph: "Y", label: qsTr("Actualiser") },
                              { glyph: "B", label: qsTr("Retour") } ]
                     pressing: accountList.pressing
                     onTriggered: function(glyph) {
                         if (glyph === "A") accountList.activate()
                         else if (glyph === "Y") root.accountAction("refresh")
                         else if (glyph === "B") root.back()
                     } }
        }

        // --- Bibliothèque ---
        Page {
            key: "library"
            title: root.libraryReady ? qsTr("Votre bibliothèque est prête") : qsTr("Votre bibliothèque arrive")
            text: root.libraryText
            SetupLibrary {
                id: libraryPage
                anchors.fill: parent
                focus: true
                active: content.opacity > 0
                onChanged: function(key, index) { root.prefChanged(key, index) }
                onAction: function(key) { root.prefAction(key) }
                onStarted: root.finish()
            }
            Legend { hints: [ { glyph: "A", label: qsTr("Modifier") }, { glyph: "≡", label: qsTr("Commencer") },
                              { glyph: "B", label: qsTr("Retour") } ]
                     pressing: libraryPage.list.pressing
                     onTriggered: function(glyph) {
                         if (glyph === "A") libraryPage.list.activate()
                         else if (glyph === "≡") root.finish()
                         else if (glyph === "B") root.back()
                     } }
        }
    }

    // --- Fin ---
    SetupFinish {
        id: finishPage
        anchors.fill: parent
        onHomeReturn: root.homeReturn()         // (à l'appelant de passer `shown` à faux)
        onFinished: root.finished()
    }
}
