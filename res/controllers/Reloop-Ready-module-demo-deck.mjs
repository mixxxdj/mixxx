import {engine, controller} from "mixxx";

export const LED = {
    off: 0x00,
    dim: 0x01,
    lit: 0x7F,
};

/** Transport buttons of one Reloop Ready deck. */
export class Deck {
    /**
     * @param {number} index 0 for the left deck, 1 for the right deck
     * @param {boolean} useBacklight keep LEDs dimly lit when off
     */
    constructor(index, useBacklight) {
        this.group = `[Channel${index + 1}]`;
        this.status = 0x90 + index;
        this.ledOff = useBacklight ? LED.dim : LED.off;
        // MIDI note, control to change on press, control driving the LED
        this.buttons = [
            {note: 0x00, inKey: "play", outKey: "play_indicator", toggle: true},
            {note: 0x01, inKey: "cue_default", outKey: "cue_indicator", toggle: false},
            {note: 0x02, inKey: "sync_enabled", outKey: "sync_enabled", toggle: true},
        ];
        this.connections = [];
    }

    init() {
        for (const button of this.buttons) {
            controller.makeInputHandler(this.status, button.note,
                (_channel, _control, value) => this.onButton(button, value > 0));
            const connection = engine.makeConnection(this.group, button.outKey,
                (lit) => controller.sendShortMsg(this.status, button.note, lit ? LED.lit : this.ledOff));
            connection.trigger();
            this.connections.push(connection);
        }
    }

    onButton(button, pressed) {
        if (!button.toggle) {
            engine.setValue(this.group, button.inKey, pressed ? 1 : 0);
        } else if (pressed) {
            engine.setValue(this.group, button.inKey, engine.getValue(this.group, button.inKey) ? 0 : 1);
        }
    }

    shutdown() {
        for (const connection of this.connections) {
            connection.disconnect();
        }
        for (const button of this.buttons) {
            controller.sendShortMsg(this.status, button.note, LED.off);
        }
    }
}
