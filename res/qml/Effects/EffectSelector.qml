import Muxxx 1.0 as Muxxx
import QtQuick
import QtQuick.Controls

ComboBox {
    id: root

    required property Muxxx.EffectSlotProxy slot

    function syncCurrentEffect() {
        for (let index = 0; index < count; ++index) {
            if (model.get(index).effectId === slot.effectId) {
                currentIndex = index;
                return;
            }
        }
        currentIndex = 0;
    }

    readonly property string observedEffectId: root.slot?.effectId ?? ""

    model: Muxxx.EffectsManager.visibleEffectsModel
    textRole: "display"

    Component.onCompleted: syncCurrentEffect()
    onObservedEffectIdChanged: syncCurrentEffect()
    onActivated: index => {
        const effectId = model.get(index).effectId || "";
        if (slot.effectId !== effectId) {
            slot.effectId = effectId;
        }
    }
    onCountChanged: syncCurrentEffect()

}
