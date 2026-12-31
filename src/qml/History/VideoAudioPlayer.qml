pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia

import GladMediaGen

import "../Common"

// Lazy-loaded inline media player: zero autoplay, single active instance across feed,
// automatically stopped and destroyed when scrolled out of view or collapsed.
Rectangle {
    id: root

    property string fileUrl: ""
    property string absPath: ""
    property string mime: ""
    property string kind: "video"
    property string formattedSize: ""
    property string thumbnailUrl: ""
    property string playerKey: ""
    property string activePlayerKey: ""
    property bool inViewport: true
    property bool playerActive: false

    signal activationRequested(string key)

    readonly property int videoFrameHeight: Math.round(Math.max(200, Math.min(width > 0 ? width : 480, 480)) * 9 / 16)

    radius: Theme.dialogRadius
    color: Theme.surfaceSunken
    border.color: Theme.divider
    border.width: 1
    clip: true
    implicitHeight: kind === "video"
                    ? (playerActive ? videoFrameHeight + 34 : videoFrameHeight)
                    : (playerActive ? 88 : 52)

    Component.onDestruction: {
        root.playerActive = false
    }

    onActivePlayerKeyChanged: {
        if (root.playerActive && root.activePlayerKey !== root.playerKey)
            root.playerActive = false
    }

    onInViewportChanged: {
        if (root.playerActive && !root.inViewport)
            root.playerActive = false
    }

    function activatePlayer() {
        if (root.playerKey.length > 0)
            root.activationRequested(root.playerKey)
        root.playerActive = true
    }

    function formatMs(ms) {
        const totalSec = Math.max(0, Math.floor(ms / 1000))
        const m = Math.floor(totalSec / 60)
        const s = totalSec % 60
        return m + ":" + (s < 10 ? "0" + s : s)
    }

    // Video poster frame placeholder (no autoplay, no codec loaded until click)
    Item {
        anchors.fill: parent
        visible: !root.playerActive && root.kind === "video"

        Image {
            anchors.fill: parent
            visible: root.thumbnailUrl.length > 0
            source: root.kind === "video" ? root.thumbnailUrl : ""
            sourceSize.width: 480
            sourceSize.height: 360
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
        }

        Rectangle {
            id: playCircle
            anchors.centerIn: parent
            width: 52
            height: 52
            radius: 26
            color: posterHover.hovered ? Theme.cardAccent : Theme.cardSurface
            opacity: posterHover.hovered ? 0.95 : 0.86

            Icon {
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: 2
                name: "play"
                size: Theme.iconSizeIndicator
                color: posterHover.hovered ? Theme.cardSurface : Theme.textPrimary
            }
        }

        HoverHandler {
            id: posterHover
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Воспроизвести видео")
            onClicked: root.activatePlayer()
        }
    }

    // Lightweight audio placeholder when inactive
    RowLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacingSmall
        spacing: Theme.spacingSmall
        visible: !root.playerActive && root.kind !== "video"

        Icon {
            name: "zap"
            size: Theme.iconSizeLarge
            color: Theme.textSecondary
        }

        LLOLabel {
            Layout.fillWidth: true
            text: qsTr("Аудио") + (root.formattedSize.length > 0 ? " · " + root.formattedSize : "")
            font: Theme.bodySmall
            color: Theme.textPrimary
            elide: Text.ElideRight
        }

        IconToolButton {
            iconName: "play"
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Воспроизвести")
            activeFocusOnTab: true
            Accessible.name: ToolTip.text
            onClicked: root.activatePlayer()
        }
    }

    Loader {
        id: playerLoader
        anchors.fill: parent
        active: root.playerActive

        sourceComponent: Component {
            Item {
                id: loadedRoot
                property bool hasPlaybackError: false
                property string errorText: ""

                Component.onCompleted: {
                    if (root.fileUrl.length > 0)
                        mediaPlayer.play()
                }

                Component.onDestruction: {
                    mediaPlayer.stop()
                    mediaPlayer.source = ""
                }

                AudioOutput {
                    id: audioOutput
                    volume: volSlider.value
                }

                MediaPlayer {
                    id: mediaPlayer
                    source: root.fileUrl
                    audioOutput: audioOutput
                    videoOutput: root.kind === "video" ? videoOut : null
                    onErrorOccurred: (error, errorString) => {
                        loadedRoot.hasPlaybackError = true
                        loadedRoot.errorText = errorString.length > 0
                                               ? errorString
                                               : qsTr("Не удалось воспроизвести (возможен неподдерживаемый кодек).")
                    }
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spacingSmall
                    spacing: Theme.spacingTiny

                    VideoOutput {
                        id: videoOut
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: root.kind === "video" && !loadedRoot.hasPlaybackError
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: loadedRoot.hasPlaybackError
                        spacing: Theme.spacingSmall

                        LLOLabel {
                            Layout.fillWidth: true
                            text: loadedRoot.errorText
                            font: Theme.caption
                            color: Theme.error
                            wrapMode: Text.WordWrap
                        }
                        LLOButton {
                            implicitHeight: Theme.controlHeight
                            leftPadding: Theme.spacing
                            rightPadding: Theme.spacing
                            text: qsTr("Открыть внешне")
                            onClicked: History.openOutputExternally(root.absPath)
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSmall

                        IconToolButton {
                            iconName: mediaPlayer.playbackState === MediaPlayer.PlayingState ? "pause" : "play"
                            iconSize: Theme.iconSizeSmall
                            ToolTip.visible: hovered
                            ToolTip.text: mediaPlayer.playbackState === MediaPlayer.PlayingState
                                          ? qsTr("Пауза") : qsTr("Старт")
                            activeFocusOnTab: true
                            Accessible.name: ToolTip.text
                            onClicked: {
                                if (mediaPlayer.playbackState === MediaPlayer.PlayingState)
                                    mediaPlayer.pause()
                                else
                                    mediaPlayer.play()
                            }
                        }

                        LLOLabel {
                            text: root.formatMs(mediaPlayer.position) + " / " + root.formatMs(mediaPlayer.duration)
                            font: Theme.monoSmall
                            color: Theme.textSecondary
                        }

                        Slider {
                            Layout.fillWidth: true
                            from: 0
                            to: Math.max(1, mediaPlayer.duration)
                            value: mediaPlayer.position
                            Accessible.name: qsTr("Позиция воспроизведения")
                            onMoved: mediaPlayer.position = value
                        }

                        Slider {
                            id: volSlider
                            Layout.preferredWidth: 68
                            from: 0
                            to: 1
                            value: 0.8
                            Accessible.name: qsTr("Громкость")
                        }

                        IconToolButton {
                            iconName: "x"
                            iconSize: Theme.iconSizeSmall
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Свернуть плеер")
                            activeFocusOnTab: true
                            Accessible.name: qsTr("Свернуть и освободить плеер")
                            onClicked: root.playerActive = false
                        }
                    }
                }
            }
        }
    }
}
