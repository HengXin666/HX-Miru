// Two Images in turn: a new source loads behind the one on screen and replaces it only once ready, so stepping
// never flashes an empty frame. frontPath names the file now on screen (empty: nothing yet)
import QtQuick

Item {
    id: layer
    property size sourceSize: Qt.size(0, 0) // 0 x 0: the provider's default
    property bool smooth: true
    readonly property string frontPath: priv.paths[priv.front]
    readonly property Image frontImage: priv.front === 0 ? a : b
    readonly property string failedPath: priv.failed
    signal landed(string path)

    function load(url, path) {
        if (path === frontPath && path !== "") {
            priv.dropBack();
            return;
        }
        const back = priv.front === 0 ? 1 : 0;
        if (priv.paths[back] === path && (back === 0 ? a : b).source === url)
            return;
        priv.setPath(back, path);
        (back === 0 ? a : b).source = url;
    }
    function clear() {
        a.source = "";
        b.source = "";
        priv.paths = ["", ""];
        priv.failed = "";
    }

    QtObject {
        id: priv
        property int front: 0
        property var paths: ["", ""] // what each Image holds or is loading
        property string failed: ""
        function setPath(i, p) {
            const ps = paths.slice();
            ps[i] = p;
            paths = ps;
        }
        // drops the image loading behind, when the one on screen is what is wanted after all
        function dropBack() {
            const back = front === 0 ? 1 : 0;
            (back === 0 ? a : b).source = "";
            setPath(back, "");
        }
        function done(i, img) {
            if (img.status === Image.Ready) {
                if (i === front)
                    return;
                const old = front;
                front = i;
                (old === 0 ? a : b).source = ""; // frees the texture of the image it replaced
                setPath(old, "");
                layer.landed(paths[i]);
            } else if (img.status === Image.Error) {
                failed = paths[i];
            }
        }
    }

    Image {
        id: a
        anchors.fill: parent
        visible: priv.front === 0 && priv.paths[0] !== ""
        asynchronous: true
        cache: false
        smooth: layer.smooth
        fillMode: Image.PreserveAspectFit
        sourceSize: layer.sourceSize.width > 0 ? layer.sourceSize : undefined
        onStatusChanged: priv.done(0, a)
    }
    Image {
        id: b
        anchors.fill: parent
        visible: priv.front === 1 && priv.paths[1] !== ""
        asynchronous: true
        cache: false
        smooth: layer.smooth
        fillMode: Image.PreserveAspectFit
        sourceSize: layer.sourceSize.width > 0 ? layer.sourceSize : undefined
        onStatusChanged: priv.done(1, b)
    }
}
