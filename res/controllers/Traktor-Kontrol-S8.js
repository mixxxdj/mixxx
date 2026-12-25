/// Traktor Kontrol S8 HID mapping
/// Based on the Traktor Kontrol S4 MK3 mapping by Be and A. Colombier.
/// Byte/bit offsets come from reverse-engineering notes; offsets exclude the report ID byte.

/*
 * Settings, from the mapping's XML file
 */

// LOOP mode, like Traktor: the top pads set loops, the bottom pads beatjump.
// A beatjump size of "loop"/"-loop" jumps by the deck's loop size.
const LoopPadSizes = [1/8, 1/4, 1/2, 1].map(
    (size, i) => engine.getSetting(`loopPadSize${i + 1}`) || size);
const BeatjumpPadSizes = ["-loop", -1, 1, "loop"].map(
    (size, i) => engine.getSetting(`beatjumpPadSize${i + 1}`) || size);
// FREEZE mode: Mixxx has no slicer, so these pads do beatloop rolls.
const RollPadSizes = [1/32, 1/16, 1/8, 1/4, 1/2, 1, 2, 4].map(
    (size, i) => engine.getSetting(`rollPadSize${i + 1}`) || size);

// Touchstrip: jog amount per touch strip step when nudging.
const TouchstripJogFactor = engine.getSetting("touchstripJogFactor") || 0.1;

/*
 * S8 hardware constants
 */
const LedOn = 127; // LEDs take 0-127, the 8th bit is ignored
const LedDim = 20;
const LedOff = 0;
const PotMax = 4095; // all faders and knobs are 12 bit
const TouchstripMax = 1023; // from the HID report descriptor
// The stem knobs are endless. Report descriptor says logical max 999 (usage 0x06), not 4095.
const StemKnobRange = 1000;
const NibbleEncoderRange = 16;
const TouchstripLeds = 25;

// Input report 1 (buttons) and 2 (knobs/faders) have a constant offset between left and right deck
const DeckButtonOffset = 8;
const DeckPotOffset = 8;

const PadModes = {
    hotcue: "hotcue",
    loop: "loop",
    freeze: "freeze",
    remix: "remix",
};

/* global HIDComponents */
/* eslint no-redeclare: "off" */
const {
    HIDInputReport,
    HIDOutputReport,
    Component,
    ComponentContainer,
    Button,
    PushButton,
    ToggleButton,
    PowerWindowButton,
    PlayButton,
    Encoder,
    Pot,
} = HIDComponents;

// S8 LEDs are single-color brightness values, so the "color" part of Button's output is 0.
Button.prototype.brightnessOn = LedOn;
// Like Traktor, inactive buttons are dimly lit instead of off.
Button.prototype.brightnessOff = LedDim;
Button.prototype.defaultColor = 0;

Pot.prototype.max = PotMax;
Pot.prototype.inBit = 0;
Pot.prototype.inBitLength = 16;

class CueButton extends PushButton {
    constructor(options) {
        options.outKey = "cue_indicator";
        super(options);
    }
    unshift() {
        this.inKey = "cue_default";
    }
    shift() {
        this.inKey = "start_play";
    }
}

/// Encoder for absolute, wrapping hardware values. Unlike the library Encoder, which only
/// reports a direction, this calls onChange(delta) with a signed tick count, since the stem
/// knobs move many ticks per report.
class S8Encoder extends Encoder {
    input(value) {
        const oldValue = this.lastValue;
        this.lastValue = value;
        if (oldValue === null) {
            return; // first report after init, nothing to compare with
        }
        let delta = (value - oldValue + this.range) % this.range;
        if (delta > this.range / 2) {
            delta -= this.range;
        }
        if (delta !== 0) {
            this.onChange(delta);
        }
    }
}
S8Encoder.prototype.inBitLength = 4;
S8Encoder.prototype.range = NibbleEncoderRange;

/// Assigns default reports to all children of a container and connects them.
const connectAll = function(container, inReport, outReport) {
    for (const component of container) {
        if (component.inReport === undefined) {
            component.inReport = inReport;
        }
        if (component.outReport === undefined) {
            component.outReport = outReport;
        }
        component.inConnect();
        component.outConnect();
        component.outTrigger();
    }
};

/// RGB pad LED: 3 consecutive bytes (R, G, B) starting at outByte, each 0-127.
/// The colour is gamma-corrected (2.2) because that matched the colours better on hardware.
/// Dim pads use the dimmed button brightness.
const sendPadColor = function(component, rgb, dim = false) {
    if (component.outReport === undefined || component.outByte === undefined) {
        return;
    }
    const scale = dim ? LedDim : LedOn;
    [16, 8, 0].forEach((shift, i) => {
        component.outReport.data[component.outByte + i] = Math.round(scale * (((rgb >> shift) & 0xFF) / 255) ** 2.2);
    });
    component.outReport.send();
};

const PadColors = {
    off: 0x000000,
    loop: 0x00FF00,
    beatjump: 0xFF6600,
    roll: 0x0000FF,
    sampler: 0xFF8800,
};

class HotcueButton extends PushButton {
    constructor(options) {
        super(options);
        this.outKey = `hotcue_${this.number}_status`;
        this.colorKey = `hotcue_${this.number}_color`;
    }
    unshift() {
        this.inKey = `hotcue_${this.number}_activate`;
    }
    shift() {
        this.inKey = `hotcue_${this.number}_clear`;
    }
    output() {
        const status = engine.getValue(this.group, this.outKey);
        sendPadColor(this, status ? engine.getValue(this.group, this.colorKey) : PadColors.off);
    }
    outConnect() {
        if (this.group !== undefined && this.outConnections.length === 0) {
            for (const key of [this.outKey, this.colorKey]) {
                const connection = engine.makeConnection(this.group, key, this.output.bind(this));
                if (connection) {
                    this.outConnections.push(connection);
                }
            }
        }
    }
}

/// Pad that drives a beatloop (toggle) or beatlooproll (momentary) of a fixed size.
class LoopPadButton extends Button {
    constructor(options) {
        super(options);
        this.outKey = `beatloop_${this.size}_enabled`;
    }
    onPress() {
        // Like Traktor, loops only last while the pad is held when FLUX is on.
        this.rolling = this.roll || engine.getValue(this.group, "slip_enabled");
        if (this.rolling) {
            engine.setValue(this.group, `beatlooproll_${this.size}_activate`, 1);
        } else {
            script.triggerControl(this.group, `beatloop_${this.size}_toggle`);
        }
    }
    onRelease() {
        if (this.rolling) {
            engine.setValue(this.group, `beatlooproll_${this.size}_activate`, 0);
        }
    }
    output(value) {
        sendPadColor(this, this.color, !value);
    }
}

/// Pad that jumps by a fixed number of beats, or by the loop size for "loop"/"-loop".
class BeatjumpPadButton extends Button {
    onPress() {
        let beats = Number(this.size);
        if (this.size === "loop" || this.size === "-loop") {
            beats = engine.getValue(this.group, "beatloop_size") * (this.size === "loop" ? 1 : -1);
        }
        engine.setValue(this.group, "beatjump", beats);
        sendPadColor(this, PadColors.beatjump);
    }
    onRelease() {
        sendPadColor(this, PadColors.beatjump, true);
    }
    outTrigger() {
        sendPadColor(this, PadColors.beatjump, true);
    }
}

class SamplerButton extends Button {
    constructor(options) {
        options.group = `[Sampler${options.number}]`;
        super(options);
    }
    onShortPress() {
        if (this.shifted) {
            if (engine.getValue(this.group, "play")) {
                engine.setValue(this.group, "play", 0);
            } else {
                script.triggerControl(this.group, "eject");
            }
        } else if (!engine.getValue(this.group, "track_loaded")) {
            script.triggerControl(this.group, "LoadSelectedTrack");
        } else {
            script.triggerControl(this.group, "cue_gotoandplay");
        }
    }
    output() {
        if (!engine.getValue(this.group, "track_loaded")) {
            sendPadColor(this, PadColors.off);
        } else {
            sendPadColor(this, PadColors.sampler, !engine.getValue(this.group, "play"));
        }
    }
    outConnect() {
        if (this.outConnections.length === 0) {
            for (const key of ["play", "track_loaded"]) {
                this.outConnections.push(engine.makeConnection(this.group, key, this.output.bind(this)));
            }
        }
    }
}

/*
 * S8 specific mapping logic
 */

const stemGroup = function(group, stemIdx) {
    return `${group.slice(0, -1)}_Stem${stemIdx}]`;
};

class S8Deck extends ComponentContainer {
    /// `side` is 0 for the left deck, 1 for the right deck.
    constructor(side, decks, effectUnitNumber, inReports, outReport) {
        super();
        this.side = side;
        this.decks = decks;
        this.currentDeckNumber = decks[0];
        this.group = `[Channel${decks[0]}]`;
        this.inReports = inReports;
        this.outReport = outReport;
        const deck = this;
        const btn = side * DeckButtonOffset;
        const pot = side * DeckPotOffset;

        this.playButton = new PlayButton({inByte: btn + 0x08, inBit: 4, outByte: 0x3B});
        this.cueButton = new CueButton({inByte: btn + 0x08, inBit: 5, outByte: 0x3A});
        // Green LED; the red one at 0x39 means "out of phase" in Traktor, which Mixxx has no control for.
        this.syncButton = new Button({
            inByte: btn + 0x08, inBit: 6, outByte: 0x38,
            outKey: "sync_enabled",
            onShortPress: function() {
                if (this.shifted) {
                    engine.setValue(this.group, "sync_leader", 1);
                } else {
                    script.toggleControl(this.group, "sync_enabled");
                }
            },
        });
        this.shiftButton = new Button({
            inByte: btn + 0x08, inBit: 7, outByte: 0x37,
            onPress: function() {
                deck.shift();
                this.send(LedOn);
            },
            onRelease: function() {
                deck.unshift();
                this.send(LedDim);
            },
        });
        this.fluxButton = new PowerWindowButton({inByte: btn + 0x07, inBit: 4, outByte: 0x34, key: "slip_enabled"});
        this.deckSwitchButton = new Button({
            inByte: btn + 0x07, inBit: 2,
            onShortPress: function() {
                deck.toggleDeck();
            },
        });

        // Library
        this.browseEncoder = new S8Encoder({
            inByte: side, inBit: 4,
            onChange: function(delta) {
                engine.setValue("[Library]", deck.shifted ? "MoveFocus" : "MoveVertical", delta);
            },
        });
        this.browseEncoderPress = new Button({
            inByte: btn + 0x03, inBit: 3,
            onShortPress: function() {
                // 3 = track table, 0 = nothing focused
                const focusedWidget = engine.getValue("[Library]", "focused_widget");
                if (focusedWidget === 3 || focusedWidget === 0) {
                    script.triggerControl(deck.group, "LoadSelectedTrack");
                } else {
                    script.triggerControl("[Library]", "GoToItem");
                }
            },
        });
        this.backButton = new Button({
            inByte: btn + 0x05, inBit: 7, outByte: 0x25,
            onShortPress: function() {
                engine.setValue("[Library]", "MoveFocusBackward", 1);
            },
        });

        // Loop encoder, like Traktor: turn = loop size, shift+turn = jump by the loop size,
        // push = loop on/off (only while held when FLUX is on). Shift+push = reloop.
        this.stemEncoder = new S8Encoder({
            inByte: side, inBit: 0,
            onChange: function(delta) {
                if (deck.shifted) {
                    const beats = engine.getValue(deck.group, "beatloop_size");
                    engine.setValue(deck.group, "beatjump", delta > 0 ? beats : -beats);
                } else {
                    script.triggerControl(deck.group, delta > 0 ? "loop_double" : "loop_halve");
                }
            },
        });
        this.stemEncoderPress = new Button({
            inByte: btn + 0x06, inBit: 4,
            onPress: function() {
                if (deck.shifted) {
                    script.triggerControl(deck.group, "reloop_toggle");
                } else if (engine.getValue(deck.group, "slip_enabled")) {
                    this.rolling = true;
                    engine.setValue(deck.group, "beatlooproll_activate", 1);
                } else if (engine.getValue(deck.group, "loop_enabled")) {
                    script.triggerControl(deck.group, "reloop_toggle");
                } else {
                    script.triggerControl(deck.group, "beatloop_activate");
                }
            },
            onRelease: function() {
                if (this.rolling) {
                    this.rolling = false;
                    engine.setValue(deck.group, "beatlooproll_activate", 0);
                }
            },
        });

        // Display buttons 3 and 4 zoom the waveform in and out, like in Traktor's track deck view.
        this.zoomInButton = new Button({
            inByte: btn + 0x04, inBit: 4,
            onShortPress: function() {
                script.triggerControl(this.group, "waveform_zoom_down");
            },
        });
        this.zoomOutButton = new Button({
            inByte: btn + 0x04, inBit: 5,
            onShortPress: function() {
                script.triggerControl(this.group, "waveform_zoom_up");
            },
        });
        // Encoder ring: 4 segments per color, clockwise from 12 o'clock. Like Traktor, blue shows
        // the primary deck is focused and white the secondary one; bright while a loop is active.
        this.loopRing = new Component({
            outKey: "loop_enabled",
            output: function(loopEnabled) {
                const isPrimary = deck.currentDeckNumber === deck.decks[0];
                this.outReport.data.fill(LedOff, 0x3C, 0x44);
                const base = isPrimary ? 0x40 : 0x3C;
                this.outReport.data.fill(loopEnabled ? LedOn : LedDim, base, base + 4);
                this.outReport.send();
            },
        });

        // Stem section: 4 faders (volume), 4 buttons and 4 endless knobs (stem quick effect on/off
        // and amount). This is Traktor's default FILTER performance mode.
        const stemButtonBits = [4, 3, 2, 1];
        this.stemFaders = [];
        this.stemButtons = [];
        this.stemKnobs = [];
        for (let i = 0; i < 4; i++) {
            const stemIdx = i + 1;
            this.stemFaders[i] = new Pot({
                inKey: "volume",
                inByte: pot + 0x10 + 2 * i,
                inReport: inReports[2],
                groupFor: function(group) {
                    return stemGroup(group, stemIdx);
                },
            });
            this.stemButtons[i] = new ToggleButton({
                key: "enabled",
                inByte: btn + 0x05, inBit: stemButtonBits[i], outByte: 0x28 + i,
                groupFor: function(group) {
                    return `[QuickEffectRack1_${stemGroup(group, stemIdx)}]`;
                },
            });
            this.stemKnobs[i] = new S8Encoder({
                inByte: pot + 2 * i, inBit: 0, inBitLength: 16, range: StemKnobRange,
                inReport: inReports[2],
                groupFor: function(group) {
                    return `[QuickEffectRack1_${stemGroup(group, stemIdx)}]`;
                },
                onChange: function(delta) {
                    const value = engine.getParameter(this.group, "super1");
                    engine.setParameter(this.group, "super1", Math.min(1, Math.max(0, value + delta / StemKnobRange)));
                },
            });
        }

        // Effect section: knob 1 = dry/wet of the unit, knobs 2-4 = effect meta knobs.
        // Button 1 = unit on/off, buttons 2-4 = effect on/off (shift: next effect),
        // FX select = show effect parameters.
        const unitGroup = `[EffectRack1_EffectUnit${effectUnitNumber}]`;
        const fxButtonBits = [[0x03, 7], [0x04, 2], [0x04, 1], [0x04, 0]];
        this.fxKnobs = [];
        this.fxButtons = [];
        for (let i = 0; i < 4; i++) {
            const effectGroup = i === 0 ? unitGroup : `[EffectRack1_EffectUnit${effectUnitNumber}_Effect${i}]`;
            this.fxKnobs[i] = new Pot({
                group: effectGroup,
                inKey: i === 0 ? "mix" : "meta",
                inByte: pot + 0x2A + 2 * i,
                inReport: inReports[2],
            });
            this.fxButtons[i] = new Button({
                group: effectGroup,
                key: "enabled",
                inByte: btn + fxButtonBits[i][0], inBit: fxButtonBits[i][1], outByte: 0x19 + i,
                onShortPress: function() {
                    if (deck.shifted && i > 0) {
                        script.triggerControl(this.group, "next_effect");
                    } else {
                        script.toggleControl(this.group, this.inKey);
                    }
                },
            });
        }
        this.fxSelectButton = new ToggleButton({
            group: unitGroup,
            key: "show_parameters",
            inByte: btn + 0x03, inBit: 6, outByte: 0x18,
        });

        // Touchstrip: pitch bend / nudge, shift: needle search.
        this.touchstrip = new Component({
            inByte: side === 0 ? 0x1B : 0x21, inBit: 0, inBitLength: 16,
            lastPosition: 0,
            input: function(position) {
                if (position === 0) { // released
                    this.lastPosition = 0;
                    return;
                }
                if (deck.shifted) {
                    engine.setValue(deck.group, "playposition", position / TouchstripMax);
                } else if (this.lastPosition !== 0) {
                    engine.setValue(deck.group, "jog", (position - this.lastPosition) * TouchstripJogFactor);
                }
                this.lastPosition = position;
            },
        });
        this.touchstripLeds = new Component({
            outKey: "playposition",
            lastLed: -1,
            output: function(position) {
                const led = Math.max(0, Math.min(TouchstripLeds - 1, Math.round(position * (TouchstripLeds - 1))));
                if (led === this.lastLed) {
                    return;
                }
                this.lastLed = led;
                // Orange row, like Traktor's track position display; the blue row (0x44) is free for a phase meter
                this.outReport.data.fill(LedOff, 0x5D, 0x5D + TouchstripLeds);
                this.outReport.data[0x5D + led] = LedOn;
                this.outReport.send();
            },
        });

        // Pad modes. Each mode has a mode button (white LED at outByte, blue at outByte + 1) and a page of 8 pads.
        const modeButtonIo = {
            [PadModes.hotcue]: {inByte: btn + 0x08, inBit: 3, outByte: 0x2C},
            [PadModes.loop]: {inByte: btn + 0x08, inBit: 2, outByte: 0x2E},
            [PadModes.freeze]: {inByte: btn + 0x08, inBit: 1, outByte: 0x30},
            [PadModes.remix]: {inByte: btn + 0x08, inBit: 0, outByte: 0x32},
        };
        this.modeButtons = [];
        for (const mode of Object.values(PadModes)) {
            this.modeButtons.push(new Button(Object.assign({
                mode: mode,
                onShortPress: function() {
                    deck.setPadMode(this.mode);
                },
            }, modeButtonIo[mode])));
        }

        // Pad order 1-8, top-left to bottom-right
        this.padIo = [
            {inByte: btn + 0x07, inBit: 3},
            {inByte: btn + 0x07, inBit: 0},
            {inByte: btn + 0x06, inBit: 0},
            {inByte: btn + 0x06, inBit: 1},
            {inByte: btn + 0x07, inBit: 5},
            {inByte: btn + 0x07, inBit: 6},
            {inByte: btn + 0x07, inBit: 7},
            {inByte: btn + 0x07, inBit: 1},
        ].map((io, i) => Object.assign(io, {outByte: 3 * i}));

        this.padPages = {
            [PadModes.hotcue]: [1, 2, 3, 4, 5, 6, 7, 8].map(number => new HotcueButton({number})),
            [PadModes.loop]: LoopPadSizes.map(size => new LoopPadButton({size, color: PadColors.loop}))
                .concat(BeatjumpPadSizes.map(size => new BeatjumpPadButton({size}))),
            [PadModes.freeze]: RollPadSizes.map(size => new LoopPadButton({size, roll: true, color: PadColors.roll})),
            [PadModes.remix]: [1, 2, 3, 4, 5, 6, 7, 8].map(n => new SamplerButton({number: n + 8 * side})),
        };
        this.pads = [];

        connectAll(this, inReports[1], outReport);
        this.setGroup(this.group);
        this.setPadMode(PadModes.hotcue);
    }

    setPadMode(mode) {
        for (const pad of this.pads) {
            pad.inDisconnect();
            pad.outDisconnect();
        }
        this.padMode = mode;
        this.pads = this.padPages[mode];
        this.pads.forEach((pad, i) => {
            Object.assign(pad, this.padIo[i]);
            if (!(pad instanceof SamplerButton)) {
                pad.group = this.group;
            }
            pad.inReport = this.inReports[1];
            pad.outReport = this.outReport;
            if (this.shifted && typeof pad.shift === "function") {
                pad.shift();
            } else if (typeof pad.unshift === "function") {
                pad.unshift();
            }
            pad.shifted = !!this.shifted;
            pad.inConnect();
            pad.outConnect();
            pad.outTrigger();
        });
        this.lightModeButtons();
    }

    /// Mode buttons light blue (outByte + 1) for the primary deck and white (outByte) for the secondary one.
    lightModeButtons() {
        const isPrimary = this.currentDeckNumber === this.decks[0];
        for (const button of this.modeButtons) {
            const brightness = button.mode === this.padMode ? LedOn : LedDim;
            this.outReport.data[button.outByte] = isPrimary ? LedOff : brightness;
            this.outReport.data[button.outByte + 1] = isPrimary ? brightness : LedOff;
        }
        this.outReport.send();
    }

    toggleDeck() {
        const index = this.decks.indexOf(this.currentDeckNumber);
        this.currentDeckNumber = this.decks[(index + 1) % this.decks.length];
        this.setGroup(`[Channel${this.currentDeckNumber}]`);
    }

    /// Point all deck-scoped components at a new [ChannelN] group.
    setGroup(newGroup) {
        this.group = newGroup;
        for (const component of this) {
            const isDeckScoped = component.groupFor !== undefined
                || component.group === undefined
                || script.channelRegEx.test(component.group);
            if (!isDeckScoped || component instanceof SamplerButton) {
                continue;
            }
            if (component.group !== undefined) {
                component.outDisconnect();
            }
            component.group = component.groupFor ? component.groupFor(newGroup) : newGroup;
            if (component instanceof Pot) {
                engine.softTakeover(component.group, component.inKey, true);
            }
            component.outConnect();
            component.outTrigger();
        }
        // Deck switch LED: blue for the primary deck, white for the secondary deck (per the S8 manual)
        const isPrimary = this.currentDeckNumber === this.decks[0];
        this.outReport.data[0x35] = isPrimary ? LedOff : LedOn;
        this.outReport.data[0x36] = isPrimary ? LedOn : LedOff;
        this.lightModeButtons();
    }
}

/// Channel FX assign button. Like in Traktor, SHIFT (on either deck) assigns FX unit 3/4 instead of 1/2.
class FxAssignButton extends PowerWindowButton {
    onShortPress() {
        this.target = this.isShifted() ? this.shiftGroup : this.group;
        script.toggleControl(this.target, this.inKey);
    }
    onLongRelease() {
        script.toggleControl(this.target, this.inKey);
    }
}

/// Mixer knob or fader without soft takeover: the control always jumps to the hardware position.
class MixerPot extends Pot {
    input(value) {
        engine.setParameter(this.group, this.inKey, value / this.max);
    }
}

class S8MixerColumn extends ComponentContainer {
    constructor(idx, inReports, outReport, io, isShifted) {
        super();
        this.group = `[Channel${idx}]`;

        this.gain = new MixerPot({inKey: "pregain", inByte: io.knobBase});
        this.eqHigh = new MixerPot({group: `[EqualizerRack1_${this.group}_Effect1]`, inKey: "parameter3", inByte: io.knobBase + 2});
        this.eqMid = new MixerPot({group: `[EqualizerRack1_${this.group}_Effect1]`, inKey: "parameter2", inByte: io.knobBase + 4});
        this.eqLow = new MixerPot({group: `[EqualizerRack1_${this.group}_Effect1]`, inKey: "parameter1", inByte: io.knobBase + 6});
        this.filter = new MixerPot({group: `[QuickEffectRack1_${this.group}]`, inKey: "super1", inByte: io.knobBase + 8});
        this.volume = new MixerPot({inKey: "volume", inByte: io.volume});
        // The S8 latches the CUE (headphone) state itself and reports it in 0x26, so follow that
        // instead of toggling on the button press bits (0x13/0x16), which would drift out of sync.
        this.pfl = new Component({
            inByte: 0x26, inBit: io.pflStateBit, inBitLength: 1,
            input: function(value) {
                engine.setValue(this.group, "pfl", value);
            },
        });
        this.effectUnit1Assign = new FxAssignButton({
            group: "[EffectRack1_EffectUnit1]",
            shiftGroup: "[EffectRack1_EffectUnit3]",
            isShifted: isShifted,
            key: `group_${this.group}_enable`,
            inByte: io.fxLeft[0], inBit: io.fxLeft[1], outByte: io.fxLeft[2],
        });
        this.effectUnit2Assign = new FxAssignButton({
            group: "[EffectRack1_EffectUnit2]",
            shiftGroup: "[EffectRack1_EffectUnit4]",
            isShifted: isShifted,
            key: `group_${this.group}_enable`,
            inByte: io.fxRight[0], inBit: io.fxRight[1], outByte: io.fxRight[2],
        });
        // Latched hardware state of the channel's filter button (not a momentary button)
        this.filterSwitch = new Component({
            group: `[QuickEffectRack1_${this.group}]`,
            inByte: 0x25, inBit: io.filterBit, inBitLength: 1,
            input: function(value) {
                engine.setValue(this.group, "enabled", value);
            },
        });
        this.crossfaderSwitch = new Component({
            inByte: 0x17, inBit: io.xfAssignBit, inBitLength: 2,
            input: function(value) {
                // hardware: 0b00 = right, 0b01 = left, 0b10 = thru
                const orientation = [2, 0, 1][value];
                if (orientation !== undefined) {
                    engine.setValue(this.group, "orientation", orientation);
                }
            },
        });

        for (const component of this) {
            if (component.group === undefined) {
                component.group = this.group;
            }
            if (component instanceof Pot) {
                component.inReport = inReports[2];
            }
        }
        connectAll(this, inReports[1], outReport);
    }
}

class S8 {
    constructor() {
        if (engine.getValue("[App]", "num_decks") < 4) {
            engine.setValue("[App]", "num_decks", 4);
        }
        if (engine.getValue("[App]", "num_samplers") < 16) {
            engine.setValue("[App]", "num_samplers", 16);
        }

        this.inReports = [];
        this.inReports[1] = new HIDInputReport(1);
        this.inReports[2] = new HIDInputReport(2);

        this.outReports = [];
        this.outReports[0x80] = new HIDOutputReport(0x80, 118); // left deck
        this.outReports[0x81] = new HIDOutputReport(0x81, 118); // right deck
        this.outReports[0x82] = new HIDOutputReport(0x82, 73); // mixer

        this.leftDeck = new S8Deck(0, [1, 3], 1, this.inReports, this.outReports[0x80]);
        this.rightDeck = new S8Deck(1, [2, 4], 2, this.inReports, this.outReports[0x81]);

        // Mixer. Input order of volume faders is A B C D, meter/LED order is C A B D.
        // Channel strip knobs (gain, hi, mid, low, filter) start at 0x44: the RE notes say 0x54,
        // but input report 2 is only 108 bytes long, and idle values put the filters at 0x4C/0x56/0x60/0x6A.
        const mixerOut = this.outReports[0x82];
        // Mixer controls can use the SHIFT button of either deck.
        const isShifted = () => this.leftDeck.shifted || this.rightDeck.shifted;
        this.mixerColumns = [
            new S8MixerColumn(1, this.inReports, mixerOut, {
                knobBase: 0x44, volume: 0x20, pflStateBit: 0, xfAssignBit: 4, filterBit: 4,
                fxLeft: [0x15, 5, 0x2E], fxRight: [0x15, 6, 0x2F]
            }, isShifted),
            new S8MixerColumn(2, this.inReports, mixerOut, {
                knobBase: 0x4E, volume: 0x22, pflStateBit: 1, xfAssignBit: 0, filterBit: 5,
                fxLeft: [0x18, 4, 0x32], fxRight: [0x18, 5, 0x33]
            }, isShifted),
            new S8MixerColumn(3, this.inReports, mixerOut, {
                knobBase: 0x58, volume: 0x24, pflStateBit: 2, xfAssignBit: 6, filterBit: 6,
                fxLeft: [0x15, 3, 0x2C], fxRight: [0x15, 4, 0x2D]
            }, isShifted),
            new S8MixerColumn(4, this.inReports, mixerOut, {
                knobBase: 0x62, volume: 0x26, pflStateBit: 3, xfAssignBit: 2, filterBit: 7,
                fxLeft: [0x18, 6, 0x34], fxRight: [0x18, 7, 0x35]
            }, isShifted),
        ];
        this.meterOffsets = {1: 0x0B, 2: 0x16, 3: 0x00, 4: 0x21};

        this.global = new ComponentContainer();
        this.global.crossfader = new MixerPot({group: "[Master]", inKey: "crossfader", inByte: 0x28, inReport: this.inReports[2]});
        this.global.quantizeButton = new Button({
            inByte: 0x18, inBit: 3, outByte: 0x31,
            onShortPress: function() {
                const on = !engine.getValue("[Channel1]", "quantize");
                for (let deck = 1; deck <= 4; deck++) {
                    engine.setValue(`[Channel${deck}]`, "quantize", on);
                }
                this.output(on);
            },
        });
        // TRAKTOR buttons switch a channel between TRAKTOR mode (plays Mixxx's deck) and Direct Thru
        // (the rear input bypasses the computer). The mode is set with feature report 0xF4,
        // register 0x24, one bit per channel (b0 = A ... b3 = D, 1 = TRAKTOR mode). The S8 reports
        // the requested mode in input report 1, 0x25 b0-b3. Observed on hardware:
        // - Pressing TRAKTOR on a channel in TRAKTOR mode: the S8 clears the bit in 0x25 itself.
        // - Pressing TRAKTOR on a channel in Thru: nothing changes, the host must set the bit.
        // - Holding MIC + pressing TRAKTOR assigns the mic; the S8 changes 0x25 itself.
        // A reported mode only takes effect once the host sends it back, so changes are mirrored.
        this.traktorModeMask = 0;
        this.global.mic1Button = new Button({inByte: 0x15, inBit: 2});
        this.global.mic2Button = new Button({inByte: 0x18, inBit: 0});
        // The buttons must be registered before traktorModeState, so that they see the mode from
        // before the report that contains the press.
        const traktorButtonBits = [[0x15, 1], [0x18, 1], [0x15, 0], [0x18, 2]]; // channels A B C D
        this.global.traktorButtons = traktorButtonBits.map(([inByte, inBit], channel) => new Button({
            inByte, inBit,
            onShortPress: () => {
                const micHeld = this.global.mic1Button.pressed || this.global.mic2Button.pressed;
                if (!micHeld && !(this.traktorModeMask & (1 << channel))) {
                    this.traktorModeMask |= 1 << channel;
                    this.sendTraktorMode();
                }
            },
        }));
        this.global.traktorModeState = new Component({
            inByte: 0x25, inBit: 0, inBitLength: 4,
            input: (mask) => {
                // Skip the S8 echoing back what was just sent.
                if (!this.ignoreTraktorModeState && mask !== this.traktorModeMask) {
                    this.traktorModeMask = mask;
                    this.sendTraktorMode();
                }
            },
        });
        // TEMPO encoder: changes the sync tempo in 0.01 BPM steps, 1 BPM with SHIFT, like in Traktor.
        this.global.tempoEncoder = new S8Encoder({
            inByte: 0x02, inBit: 0,
            onChange: function(delta) {
                const bpm = engine.getValue("[InternalClock]", "bpm");
                engine.setValue("[InternalClock]", "bpm", bpm + delta * (isShifted() ? 1 : 0.01));
            },
        });
        this.global.crossfaderCurve = new Component({
            inByte: 0x42, inBit: 0, inBitLength: 16, inReport: this.inReports[2],
            input: function(value) {
                script.crossfaderCurve(value, 0, PotMax);
            },
        });
        // MIC on/off is latched in hardware (0x26 b4/b5): a short press toggles it, holding it
        // and pressing a TRAKTOR button assigns the mic (see above). The assigned channel (0x27) has no Mixxx equivalent.
        const micInput = function(value) {
            engine.setValue(this.group, "talkover", value);
        };
        this.global.mic1 = new Component({group: "[Microphone]", inByte: 0x26, inBit: 4, inBitLength: 1, input: micInput});
        this.global.mic2 = new Component({group: "[Microphone2]", inByte: 0x26, inBit: 5, inBitLength: 1, input: micInput});
        connectAll(this.global, this.inReports[1], mixerOut);
        this.global.quantizeButton.output(engine.getValue("[Channel1]", "quantize"));

        // Main/booth/cue mix/cue volume knobs control the S8's audio interface in hardware, so they are not mapped.

        const s8 = this;
        engine.makeConnection("[App]", "gui_tick_50ms_period_s", function() {
            s8.updateMeters();
        });
    }
    updateMeters() {
        const segments = 11; // top 4 orange, bottom 7 blue
        const data = this.outReports[0x82].data;
        for (let deck = 1; deck <= 4; deck++) {
            const group = `[Channel${deck}]`;
            const base = this.meterOffsets[deck];
            const lit = Math.round(engine.getValue(group, "vu_meter") * (segments - 1));
            for (let i = 0; i < segments; i++) {
                data[base + i] = i < lit ? LedOn : LedOff;
            }
            if (engine.getValue(group, "peak_indicator")) {
                data[base + segments - 1] = LedOn;
            }
        }
        this.outReports[0x82].send();
    }
    incomingData(data) {
        const reportId = data[0];
        if (reportId in this.inReports) {
            this.inReports[reportId].handleInput(data.buffer.slice(1));
        } else {
            console.debug(`Unhandled HID report with ID ${reportId}`);
        }
    }
    sendTraktorMode() {
        const data = new Uint8Array(32);
        data[0] = 0x24;
        data[1] = this.traktorModeMask;
        controller.sendFeatureReport(0xF4, data.buffer);
    }
    init() {
        // Like Traktor, start with all channels in TRAKTOR mode so Mixxx's decks reach the mixer.
        // The S8 reports a sent mode back about 12 ms later, so a state from before (e.g. the
        // previous shutdown's, when the mapping is reloaded) can still arrive after this.
        // shortcut: ignores the reported mode for 200 ms, enough on the tested S8; switch to
        // waiting for the echo if presses right after startup get lost.
        this.traktorModeMask = 0x0F;
        this.ignoreTraktorModeState = true;
        this.sendTraktorMode();
        engine.beginTimer(200, () => {
            this.ignoreTraktorModeState = false;
        }, true);
        // get state of knobs, faders and switches
        for (const reportId of [1, 2]) {
            this.inReports[reportId].handleInput(controller.getInputReport(reportId));
        }
    }
    shutdown() {
        // Back to Direct Thru on all channels, the S8's state when no software controls it.
        this.traktorModeMask = 0;
        this.sendTraktorMode();
        controller.sendOutputReport(0x80, new Uint8Array(118).buffer);
        controller.sendOutputReport(0x81, new Uint8Array(118).buffer);
        controller.sendOutputReport(0x82, new Uint8Array(73).buffer);
    }
}

/* eslint no-unused-vars: "off", @typescript-eslint/no-unused-vars: "off", no-var: "off" */
var TraktorS8 = new S8();
