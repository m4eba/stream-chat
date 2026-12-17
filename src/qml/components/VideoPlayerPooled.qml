import QtQuick
import StreamChat

// Pooled video player - lives outside the split tree to survive restructures
Item {
    id: root

    property string platform: ""
    property string channelId: ""

    // Expose player properties
    property alias playing: player.playing
    property alias source: player.source
    property alias error: player.error
    property alias exoPlayerId: player.exoPlayerId

    // Forward control methods
    function playChannel(platform, channelId) {
        player.playChannel(platform, channelId)
    }

    function play() {
        player.play()
    }

    function pause() {
        player.pause()
    }

    function stop() {
        player.stop()
    }

    function enterPiP() {
        player.enterPiP()
    }

    function isPiPSupported() {
        return player.isPiPSupported()
    }

    function startBackgroundAudio() {
        player.startBackgroundAudio()
    }

    function createFloatingWindow() {
        player.createFloatingWindow()
    }

    function hasOverlayPermission() {
        return player.hasOverlayPermission()
    }

    VideoPlayer {
        id: player
    }

    Component.onCompleted: {
        console.log("VideoPlayerPooled created for " + platform + "/" + channelId)
    }

    Component.onDestruction: {
        console.log("VideoPlayerPooled destroyed for " + platform + "/" + channelId)
    }
}
