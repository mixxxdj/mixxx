import Muxxx 1.0 as Muxxx

Muxxx.WaveformDisplay {
    id: root

    player: Muxxx.PlayerManager.getPlayer(root.group)
}
