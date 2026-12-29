pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia

import GladMediaGen

import "../Common"

// Lazy-loaded media player: zero autoplay, instantiated only on explicit user click,
// and destroyed on collapse or scroll recycle to prevent player/codec leaks.
Rectangle {
    id: root

    property string fileUrl: ""
    property string absPath: ""
    property string mime: ""
    property string kind: "video"
    property string formattedSize: ""
    property bool playerActive: false

    radius: Theme.radius
    color: Theme.surfaceSunken
    implicitHeight: playerActive ? (kind === "video" ? 260 : 96) : 52

    Component.onDestruction: {
        root.playerActive = false
    }

    function formatMs(ms) {
        const totalSec = Math.max(0, Math.floor(ms / 1000))
        const m = Math.floor(totalSec / 60)
        const s = totalSec % 60
        return m + ":" + (s < 10 ? "0" + s : s)
    }

    // Lightweight placeholder when inactive
    RowLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacingSmall
        spacing: Theme.spacingSmall
        visible: !root.playerActive

        Icon {
            name: root.kind === "video" ? "play" : "zap"
            size: Theme.iconSizeLarge
            color: Theme.textSecondary
        }

        LLOLabel {
            Layout.fillWidth: true
            text: (root.kind === "video" ? qsTr("Видео") : qsTr("Аудио"))
                  + (root.formattedSize.length > 0 ? " · " + root.formattedSize : "")
            font: Theme.bodySmall
            color: Theme.textPrimary
            elide: Text.ElideRight
        }

        LLOButton {
            emphasis: true
            text: qsTr("Воспроизвести")
            activeFocusOnTab: true
            Accessible.name: qsTr("Открыть встроенный плеер")
            onClicked: root.playerActive = true
        }

        LLOButton {
            subtle: true
            text: qsTr("Открыть внешне")
            activeFocusOnTab: true
            Accessible.name: qsTr("Открыть файл системным плеером")
            onClicked: History.openOutputExternally(root.absPath)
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
                            subtle: true
                            text: qsTr("Открыть внешне")
                            onClicked: History.openOutputExternally(root.absPath)
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSmall

                        LLOButton {
                            subtle: true
                            text: mediaPlayer.playbackState === MediaPlayer.PlayingState
                                  ? qsTr("Пауза") : qsTr("Старт")
                            activeFocusOnTab: true
                            Accessible.name: text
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
                            Layout.preferredWidth: 72
                            from: 0
                            to: 1
                            value: 0.8
                            Accessible.name: qsTr("Громкость")
                        }

                        LLOButton {
                            subtle: true
                            text: qsTr("Свернуть")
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
