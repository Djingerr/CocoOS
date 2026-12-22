import QtQuick
import QtTest
import "../../../../app/gui/console"

// Pack de sons CocoOS : chaque son logique du manifeste a son fichier dans
// app/gui/console/sounds/, déclaré dans console.qrc, et c'est celui que joue SoundBank ;
// chaque ancien nom (alias) se résout vers un son logique.
// Lit des fichiers locaux : lancer avec QML_XHR_ALLOW_FILE_READ=1.
TestCase {
    name: "Sounds"

    readonly property url consoleDir: Qt.resolvedUrl("../../../../app/gui/console/")

    function read(url) {
        var xhr = new XMLHttpRequest()
        xhr.open("GET", url, false)
        xhr.send()
        return xhr.responseText
    }
    function manifest() {
        return JSON.parse(read(Qt.resolvedUrl("../sounds/manifest.json"))).sounds
    }
    function exists(file) {
        var xhr = new XMLHttpRequest()
        xhr.open("GET", consoleDir + file, false)
        xhr.responseType = "arraybuffer"
        xhr.send()
        return xhr.response !== null && xhr.response.byteLength > 44   // plus qu'un en-tête WAV
    }

    function test_manifestFilesExistAndAreInTheQrc() {
        var qrc = read(consoleDir + "console.qrc")
        var sounds = manifest()
        compare(sounds.length, 57)
        sounds.forEach(function(s) {
            verify(exists(s.file), s.id + " : " + s.file)
            verify(qrc.indexOf("<file>" + s.file + "</file>") >= 0, s.file + " absent de console.qrc")
        })
    }

    function test_aliasesResolveToSounds() {
        var ids = manifest().map(function(s) { return s.id })
        Object.keys(Sounds.aliases).forEach(function(old) {
            var name = Sounds.resolve(old)
            if (name === "")
                return                                  // boot-close : plus de son (SPEC §2)
            verify(ids.indexOf(name) >= 0, old + " → " + name)
        })
        compare(Sounds.resolve("select"), "select")     // un nom logique reste tel quel
    }

    // SoundBank joue, pour chaque son du manifeste, le fichier qu'il annonce ; les sons
    // ponctuels et connecting_loop sont préchargés, les ambiances (amb_*) lues à la demande.
    function test_soundBankCoversTheManifest() {
        var bank = Qt.createComponent(consoleDir + "SoundBank.qml").createObject(null)
        verify(bank, "SoundBank (QtMultimedia) ne se charge pas")
        var sounds = manifest()
        compare(Object.keys(bank.files).length, sounds.length)
        sounds.forEach(function(s) {
            var ambiance = s.id.indexOf("amb_") === 0
            compare(bank.file(s.id), s.file, s.id)
            compare(bank.oneShots.indexOf(s.id) >= 0, !s.loop, s.id)
            compare(bank.loops.indexOf(s.id) >= 0, s.loop && !ambiance, s.id)
            verify(!ambiance || s.loop, s.id)
        })
        compare(bank.preloaded.length, sounds.filter(function(s) { return s.id.indexOf("amb_") !== 0 }).length)
        bank.destroy()
    }

    // Le menu en jeu a sa propre table (StreamMenu joue par SDL, Qt suspendu) : mêmes fichiers que
    // SoundBank, et « flux rétabli » y est (il ne sonne que là).
    function test_streamMenuPlaysTheSameFiles() {
        var bank = Qt.createComponent(consoleDir + "SoundBank.qml").createObject(null)
        verify(bank)
        var source = read(consoleDir + "backend/streammenu.cpp")
        var start = source.indexOf("SOUND_FILES[][2] = {")
        var pairs = source.slice(start, source.indexOf("};", start)).match(/\{ "\w+", "\w+" \}/g)
        var names = pairs.map(function(p) {
            var m = p.match(/"(\w+)", "(\w+)"/)
            compare(m[2], bank.files[m[1]], m[1])
            return m[1]
        })
        verify(names.indexOf("stream_restored") >= 0)
        compare(bank.files["stream_restored"], "jeu_reconnexion")
        bank.destroy()
    }

    // Molette ou survol rapides : un même fichier ne repart pas à chaque pas (grésillement,
    // saturation), même sous deux noms (nav_move et focus_tick jouent nav_deplacement).
    function test_rapidStepsDoNotRestartTheSameFile() {
        var bank = Qt.createComponent(consoleDir + "SoundBank.qml").createObject(null)
        verify(bank)
        var started = 0
        for (var i = 0; i < 30; i++)
            if (bank.play(i % 2 ? "focus_tick" : "nav_move")) started++
        compare(started, 1)
        verify(bank.play("nav_edge"), "un autre fichier n'attend pas")
        wait(Theme.navFastInterval + 20)
        verify(bank.play("nav_move"), "le pas suivant, à cadence normale, sonne")
        bank.destroy()
    }

    function test_playedEmitsThePackName() {
        var heard = []
        var record = function(name) { heard.push(name) }
        Sounds.played.connect(record)
        Sounds.play("edge")
        Sounds.play("boot-close")
        Sounds.play("nav_move")
        Sounds.played.disconnect(record)
        compare(heard, ["nav_edge", "nav_move"])
    }

    // Sounds D-007 : l'ambiance demandée avant activation du son (ou avant un couper/rétablir)
    // doit démarrer dès que la banque est chargée.
    function test_ambianceSurvivesEnableToggle() {
        Sounds.enabled = false
        Sounds.ambiance("")
        Sounds.ambiance("amb_appairage")
        Sounds.enabled = true
        verify(Sounds.bank.item !== null)
        compare(Sounds.bank.item.currentAmbiance, "amb_appairage")
        verify(Sounds.bank.item.current !== null)

        Sounds.enabled = false
        compare(Sounds.bank.item, null)
        Sounds.enabled = true
        verify(Sounds.bank.item !== null)
        compare(Sounds.bank.item.currentAmbiance, "amb_appairage")
        verify(Sounds.bank.item.current !== null)

        Sounds.ambiance("")
        Sounds.enabled = false
    }

    // SoundBank D-008 : arrêter puis relancer l'ambiance avant la fin du fondu sortant ne doit
    // ni laisser l'ancien fondu stopper le lecteur actif, ni faire diverger son volume.
    function test_rapidAmbianceRestartIsNotStoppedByFadeOut() {
        var bank = Qt.createComponent(consoleDir + "SoundBank.qml").createObject(null)
        verify(bank)
        var anims = []
        for (var i = 0; i < bank.resources.length; i++) {
            var item = bank.resources[i]
            if (item && item.property === "volume") anims.push(item)
        }
        var fadeOut = anims.find(function(a) { return a.duration === Theme.ambianceFadeOut })
        verify(fadeOut)

        bank.ambiance("amb_appairage")
        var first = bank.current
        verify(first !== null)
        wait(50)
        bank.ambiance("")
        wait(50)
        bank.ambiance("amb_appairage")
        verify(bank.current !== null)
        verify(!(fadeOut.running && fadeOut.target === bank.current),
               "fadeOut ne doit pas cibler le lecteur courant")
        verify(bank.current !== first)
        wait(Theme.ambianceFadeOut + 200)
        compare(bank.currentAmbiance, "amb_appairage")
        verify(bank.current !== null)
        verify(bank.current.volume > 0)

        // Deuxième enchaînement rapide (deux lecteurs déjà sollicités) : jamais de conflit.
        bank.ambiance("")
        wait(50)
        bank.ambiance("amb_appairage")
        verify(bank.current !== null)
        verify(!(fadeOut.running && fadeOut.target === bank.current))
        wait(Theme.ambianceFadeOut + 200)
        compare(bank.currentAmbiance, "amb_appairage")
        verify(bank.current.volume > 0)

        bank.ambiance("")
        bank.destroy()
    }
}
