pragma Singleton
import QtQml

QtObject {
    property string url: ""
    signal imageReceived(string path)
    signal textReceived(string text)
    function start(title, hint, button, done, maxWidth, maxHeight, smallWarning) { url = "http://192.168.1.10:40000/demo"; return true }
    property string offered: ""         // le fichier donné au téléphone
    function offer(title, hint, button, path, fileName) { offered = path; url = "http://192.168.1.10:40000/demo"; return true }
    function keepImage(path, id) { return path }
    function removeImage(id) { }
    function stop() { url = "" }
}
