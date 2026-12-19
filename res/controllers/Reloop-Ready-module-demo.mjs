// Placeholder mapping demonstrating ES module controller mappings, based on
// the Reloop Ready mapping. It only maps the play, cue and sync buttons of
// both decks and the crossfader.
import {engine, controller} from "mixxx";
import {Deck} from "./Reloop-Ready-module-demo-deck.mjs";

export default class ReloopReadyModuleDemo {
    constructor({name, debug, settings}) {
        console.log(`Reloop Ready module demo for "${name}", debug: ${debug}`);
        this.decks = [
            new Deck(0, settings.useButtonBacklight),
            new Deck(1, settings.useButtonBacklight),
        ];
    }

    init() {
        this.decks.forEach((deck) => deck.init());
        controller.makeInputHandler(0xBE, 0x08, (_channel, _control, value) =>
            engine.setParameter("[Master]", "crossfader", value / 0x7F));
    }

    shutdown() {
        this.decks.forEach((deck) => deck.shutdown());
    }
}
