// 画质横幅, Bilibili 大会员 style: when a file opens with something worth announcing (杜比视界, HDR, 4K, high frame
// rate, 补帧, 画质增强, 环绕声) a banner slides in from the left edge below the title row, a sheen sweeps across
// it once, and it slides back out after a few seconds (hovering holds it). Top left keeps it off the subtitles.
// `banner` is MpvItem.qualityBanner ({tier, headline, tags, note}); it is shown once per `fileKey`, after the
// parameters stop changing for a moment (mpv reports size, colour and frame rate one by one).
//   QualityBanner { banner: mpv.qualityBanner; fileKey: pane.path; allowed: App.qualityBanner; topInset: 56 }
import QtQuick
import HxUi

Item {
    id: root
    property var banner: ({})
    property string fileKey
    property bool allowed: true
    property real topInset: 0     // the title row's height while it shows
    property int holdMs: 4500
    property bool pinned: false   // screenshots: stay in, no timers
    readonly property bool shown: priv.shown || pinned
    readonly property string tier: banner && banner.tier ? banner.tier : ""

    // gold for 杜比视界 and HDR, the brand colour for the rest
    readonly property color accent: tier === "dolby" || tier === "hdr" ? Theme.warning : Theme.brand
    readonly property string icon: ({ dolby: "sparkles", hdr: "sparkles", uhd: "monitor", motion: "gauge",
                                      feature: tier === "feature" && banner.headline.indexOf("声") >= 0 ? "audio-lines" : "zap" })[tier] || "sparkles"

    x: Theme.space4
    y: topInset + Theme.space3
    Behavior on y { enabled: !Theme.reducedMotion; NumberAnimation { duration: Theme.durBase; easing.type: Easing.OutCubic } }
    width: card.width
    height: card.height
    visible: card.opacity > 0

    QtObject {
        id: priv
        property bool shown: false
        property string shownFor
    }
    onBannerChanged: settle.restart()
    onFileKeyChanged: { priv.shown = false; settle.restart(); }
    onAllowedChanged: if (!allowed) priv.shown = false
    Timer {
        id: settle
        interval: 700
        onTriggered: {
            if (!root.allowed || !root.tier || priv.shownFor === root.fileKey)
                return;
            priv.shownFor = root.fileKey;
            priv.shown = true;
            sheen.restart();
            hold.restart();
        }
    }
    Timer { id: hold; interval: root.holdMs; running: false; onTriggered: if (hover.hovered) restart(); else priv.shown = false }

    Rectangle {
        id: card
        width: content.implicitWidth + Theme.space4 * 2
        height: content.implicitHeight + Theme.space3 * 2
        radius: Theme.radiusLg
        color: Theme.mediaSurface
        border.color: Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.45)
        border.width: 1
        clip: true
        opacity: root.shown ? 1 : 0
        Behavior on opacity { enabled: !Theme.reducedMotion; NumberAnimation { duration: Theme.durBase; easing.type: Easing.OutCubic } }
        transform: Translate {
            x: root.shown ? 0 : -(card.width + Theme.space4)
            Behavior on x { enabled: !Theme.reducedMotion; NumberAnimation { duration: Theme.durSlow; easing.type: Easing.OutBack; easing.overshoot: 1.1 } }
        }

        // the accent glow along the leading edge, fading into the card
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.30) }
                GradientStop { position: 0.55; color: Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.06) }
                GradientStop { position: 1; color: "transparent" }
            }
        }
        Row {
            id: content
            x: Theme.space4
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.space3

            Rectangle {
                id: badge
                width: 36
                height: 36
                radius: width / 2
                anchors.verticalCenter: parent.verticalCenter
                color: Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.18)
                border.color: Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.6)
                Icon { anchors.centerIn: parent; name: root.icon; size: 20; color: root.accent }
                scale: root.shown ? 1 : 0.6
                Behavior on scale { enabled: !Theme.reducedMotion; NumberAnimation { duration: Theme.durSlow; easing.type: Easing.OutBack; easing.overshoot: 2 } }
            }

            Column {
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.space1
                Text {
                    text: root.banner && root.banner.headline ? root.banner.headline : ""
                    color: root.tier === "dolby" || root.tier === "hdr" ? Qt.lighter(root.accent, 1.15) : Theme.mediaInk
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.5
                }
                Row {
                    spacing: Theme.space1
                    visible: tags.count > 0
                    Repeater {
                        id: tags
                        model: root.banner && root.banner.tags ? root.banner.tags : []
                        Rectangle {
                            required property string modelData
                            width: tagText.implicitWidth + Theme.space2 * 2
                            height: tagText.implicitHeight + 4
                            radius: Theme.radiusSm
                            color: "transparent"
                            border.color: Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.5)
                            Text {
                                id: tagText
                                anchors.centerIn: parent
                                text: parent.modelData
                                color: Theme.mediaInk
                                font.pixelSize: Theme.fontCaption
                                font.weight: Font.Medium
                            }
                        }
                    }
                }
                Text {
                    visible: text !== ""
                    text: root.banner && root.banner.note ? root.banner.note : ""
                    color: Theme.mediaInkMuted
                    font.pixelSize: Theme.fontCaption
                }
            }
        }

        // the sheen: a soft light band sweeping across once the card lands
        Rectangle {
            id: band
            width: 56
            height: card.height * 2
            y: -card.height / 2
            x: -width * 2
            rotation: 20
            visible: !Theme.reducedMotion
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0.22) }
                GradientStop { position: 1; color: "transparent" }
            }
        }
        SequentialAnimation {
            id: sheen
            PauseAnimation { duration: Theme.durSlow }
            NumberAnimation { target: band; property: "x"; from: -band.width * 2; to: card.width + band.width; duration: 900; easing.type: Easing.InOutQuad }
        }
    }

    HoverHandler { id: hover }
}
