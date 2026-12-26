/**
 * [AI-generated text: the comments in this file were drafted by an AI assistant
 * (Claude) at the author's direction.]
 *
 * Allen & Heath Xone:3D - Mixxx controller mapping script
 *
 * The Xone:3D is an analogue mixer with a built-in soundcard and a MIDI
 * control section. This mapping assumes the usual setup: Mixxx in
 * EXTERNAL MIXER mode (Preferences > Sound Hardware), each deck routed to its
 * own Xone:3D soundcard output, and the Xone's own channel faders, EQs,
 * crossfader and VCF filters doing the mixing. The MIDI banks either side
 * control the decks:
 *
 *   LEFT BANK  -> Deck 1 (Deck 3 when DECK button is lit), Effect Unit 1
 *   RIGHT BANK -> Deck 2 (Deck 4 when DECK button is lit), Effect Unit 2
 *
 * MIDI note/CC numbers are taken from the Xone:3D User Guide (AP6388), p.27.
 * Works with either MIDI map (Map 2 is the factory default; Map 1 is also
 * handled for the top encoder row).
 *
 * [End of AI-generated text notice.]
 */

const Xone3D = {};

/* ======================= USER OPTIONS ======================= */

// Must match the channel set in the Xone:3D Configuration Utility (default 16).
// If you change it, also change the status bytes in the .midi.xml file
// (0x9F / 0x8F / 0xBF are channel 16; channel 1 would be 0x90 / 0x80 / 0xB0).
Xone3D.midiChannel = 16;

// Set to true if you mix INSIDE Mixxx (single stereo output) instead of on the
// Xone's analogue mixer. Then the mixer CUE buttons drive Mixxx's headphone
// cue, the crossfader drives Mixxx's crossfader and the two FILTER FREQ knobs
// drive the Quick Effect (filter) of decks 1 and 2.
Xone3D.internalMixer = false;

// Debug: set to true to log every incoming MIDI message (and what it was
// matched to). Start Mixxx with --controller-debug to see the output.
Xone3D.debug = false;

// Jog wheel CC numbers (manual: left = 37, right = 45). If a jog does nothing,
// turn it with debug on, read the CC number from the log and put it here.
Xone3D.leftJogCC = 37;
Xone3D.rightJogCC = 45;

// Jog wheel
Xone3D.jogScratchTicksPerRev = 128;  // raise if scratching feels too fast
Xone3D.jogNudgeSensitivity = 0.5;   // pitch-bend amount per jog tick
Xone3D.scratchAlpha = 1.0 / 8;
Xone3D.scratchBeta = Xone3D.scratchAlpha / 32;

// Top-row encoders (effect parameters): change per encoder tick
Xone3D.encoderStep = 0.02;

// Joystick (library browsing)
Xone3D.joystickDeadzone = 24;      // distance from centre (64) before it acts
Xone3D.joystickRepeatMs = 90;      // scroll repeat rate when held

/* ===================== HARDWARE MAP (p.27) ===================== */

// Note numbers use the manual's convention: C3 = 60, C-2 = 0.
Xone3D.hw = {
    left: {
        decks: [1, 3],
        fxUnit: 1,
        encCC: [32, 33, 34, 35],            // top encoders (Map 2), two's complement
        encPush: [28, 14, 16, 26],          // E0, D-1, E-1, D0
        encMap1: [[89, 90], [91, 92], [93, 94], [95, 96]], // Map 1: [ccw, cw] notes
        potUpper: [9, 11, 13, 15],
        potLower: [8, 10, 12, 14],
        fader: [19, 18, 17, 16],            // left -> right
        grid: [29, 15, 17, 27, 36, 21, 18, 32, 37, 22, 19, 33], // A..L
        smallEncCC: 36,
        smallEncPush: 24,                   // C0
        jogCC: Xone3D.leftJogCC,
        jogTop: 10, jogLeft: 11, jogRight: 9, jogBottom: 13,     // A#-2, B-2, A-2, C#-1
        lit: [38, 23, 20, 34],              // illuminated row: D1, B-1, G#-1, A#0
    },
    right: {
        decks: [2, 4],
        fxUnit: 2,
        encCC: [40, 41, 42, 43],
        encPush: [60, 46, 48, 58],          // C3, A#1, C2, A#2
        encMap1: [[97, 98], [99, 100], [101, 102], [103, 104]],
        potUpper: [21, 23, 25, 27],
        potLower: [20, 22, 24, 26],
        fader: [31, 30, 29, 28],
        grid: [61, 47, 49, 59, 68, 53, 50, 64, 69, 54, 51, 65], // M..X
        smallEncCC: 44,
        smallEncPush: 56,                   // G#2
        jogCC: Xone3D.rightJogCC,
        jogTop: 42, jogLeft: 43, jogRight: 41, jogBottom: 45,    // F#1, G1, F1, A1
        lit: [70, 55, 52, 66],              // A#3, G2, E2, F#3
    },
    mixerCue: [72, 73, 74, 75],             // C4, C#4, D4, D#4 (illuminated)
    joystickFinger: 1,                      // C#-2
    joystickThumb: 2,                       // D-2
    ccJoyY: 1, ccJoyX: 3, ccFootswitch: 4, ccCrossfader: 5, ccFilter1: 6, ccFilter2: 7,
};

/* ========================= STATE ========================= */

Xone3D.bank = {
    left: {name: "left", layer: 0, shift: false, scratchMode: false, scratching: false, scratchTimer: 0, conns: []},
    right: {name: "right", layer: 0, shift: false, scratchMode: false, scratching: false, scratchTimer: 0, conns: []},
};
Xone3D.joy = {x: 64, y: 64, xZone: 0, timer: 0};
Xone3D.noteLookup = {};
Xone3D.ccLookup = {};

/* ========================= HELPERS ========================= */

Xone3D.deckNum = function(b) {
    return Xone3D.hw[b.name].decks[b.layer];
};
Xone3D.group = function(b) {
    return `[Channel${Xone3D.deckNum(b)}]`;
};
Xone3D.fxUnitGroup = function(b) {
    return `[EffectRack1_EffectUnit${Xone3D.hw[b.name].fxUnit}]`;
};
Xone3D.fxGroup = function(b, n) {
    return `[EffectRack1_EffectUnit${Xone3D.hw[b.name].fxUnit}_Effect${n}]`;
};
Xone3D.relative = function(value) {         // two's complement -> signed
    return value < 64 ? value : value - 128;
};
Xone3D.clamp = function(v, lo, hi) {
    return Math.max(lo, Math.min(hi, v));
};
Xone3D.toggle = function(group, key) {
    engine.setValue(group, key, engine.getValue(group, key) ? 0 : 1);
};
Xone3D.led = function(note, on) {
    midi.sendShortMsg(0x90 + Xone3D.midiChannel - 1, note, on ? 0x7F : 0x00);
};

/* ===================== INIT / SHUTDOWN ===================== */

/**
 * Build the MIDI lookup tables, enable soft takeover and connect LED feedback.
 */
Xone3D.init = function() {
    const reg = function(table, num, bank, type, idx) {
        table[num] = {bank: bank, type: type, idx: idx};
    };
    ["left", "right"].forEach(function(side) {
        const h = Xone3D.hw[side];
        let i;
        for (i = 0; i < 4; i++) {
            reg(Xone3D.ccLookup, h.encCC[i], side, "enc", i);
            reg(Xone3D.ccLookup, h.potUpper[i], side, "potUpper", i);
            reg(Xone3D.ccLookup, h.potLower[i], side, "potLower", i);
            reg(Xone3D.ccLookup, h.fader[i], side, "fader", i);
            reg(Xone3D.noteLookup, h.encPush[i], side, "encPush", i);
            reg(Xone3D.noteLookup, h.encMap1[i][0], side, "encMap1Ccw", i);
            reg(Xone3D.noteLookup, h.encMap1[i][1], side, "encMap1Cw", i);
            reg(Xone3D.noteLookup, h.lit[i], side, "lit", i);
        }
        for (i = 0; i < 12; i++) {
            reg(Xone3D.noteLookup, h.grid[i], side, "grid", i);
        }
        reg(Xone3D.ccLookup, h.smallEncCC, side, "smallEnc", 0);
        reg(Xone3D.ccLookup, h.jogCC, side, "jog", 0);
        reg(Xone3D.noteLookup, h.smallEncPush, side, "smallEncPush", 0);
        reg(Xone3D.noteLookup, h.jogTop, side, "jogTop", 0);
        reg(Xone3D.noteLookup, h.jogBottom, side, "jogBottom", 0);
        reg(Xone3D.noteLookup, h.jogLeft, side, "jogLeft", 0);
        reg(Xone3D.noteLookup, h.jogRight, side, "jogRight", 0);
    });
    Xone3D.hw.mixerCue.forEach(function(note, i) {
        reg(Xone3D.noteLookup, note, null, "mixerCue", i);
    });

    // Soft takeover so pots/faders don't jump values when switching decks.
    for (let d = 1; d <= 4; d++) {
        const g = `[Channel${d}]`;
        engine.softTakeover(g, "rate", true);
        engine.softTakeover(g, "pregain", true);
        engine.softTakeover(g, "volume", true);
        engine.softTakeover(`[QuickEffectRack1_${g}]`, "super1", true);
        for (let p = 1; p <= 3; p++) {
            engine.softTakeover(`[EqualizerRack1_${g}_Effect1]`, `parameter${p}`, true);
        }
    }
    engine.softTakeover("[EffectRack1_EffectUnit1]", "mix", true);
    engine.softTakeover("[EffectRack1_EffectUnit2]", "mix", true);

    Xone3D.connectLeds(Xone3D.bank.left);
    Xone3D.connectLeds(Xone3D.bank.right);
    if (Xone3D.internalMixer) {
        Xone3D.hw.mixerCue.forEach(function(note, i) {
            engine.makeConnection(`[Channel${i + 1}]`, "pfl", function(v) {
                Xone3D.led(note, v);
            }).trigger();
        });
    }
};

/**
 * Turn off every LED the mapping controls and stop any running timers.
 */
Xone3D.shutdown = function() {
    Xone3D.joystickStop();
    ["left", "right"].forEach(function(side) {
        Xone3D.hw[side].lit.forEach(function(n) { Xone3D.led(n, false); });
    });
    Xone3D.hw.mixerCue.forEach(function(n) { Xone3D.led(n, false); });
};

/* ========================= LEDs ========================= */

// Illuminated row: 1 = PLAY, 2 = SYNC, 3 = KEYLOCK, 4 = DECK (lit = deck 3/4)
Xone3D.connectLeds = function(b) {
    b.conns.forEach(function(c) { c.disconnect(); });
    const lit = Xone3D.hw[b.name].lit;
    const g = Xone3D.group(b);
    b.conns = [
        engine.makeConnection(g, "play_indicator", function(v) { Xone3D.led(lit[0], v); }),
        engine.makeConnection(g, "sync_enabled", function(v) { Xone3D.led(lit[1], v); }),
        engine.makeConnection(g, "keylock", function(v) { Xone3D.led(lit[2], v); }),
    ];
    Xone3D.refreshLeds(b);
};

// The illuminated buttons toggle their own light ring on every press, so
// after any press we re-send the true state from Mixxx.
Xone3D.refreshLeds = function(b) {
    b.conns.forEach(function(c) { c.trigger(); });
    Xone3D.led(Xone3D.hw[b.name].lit[3], b.layer === 1);
};

/* ===================== MIDI ENTRY POINTS ===================== */

Xone3D.log = function(kind, control, value, status, match) {
    if (!Xone3D.debug) { return; }
    const hex = status.toString(16).toUpperCase();
    const target = match ?
        `${match.bank} ${match.type} #${match.idx + 1}` :
        "not a deck control (joystick, mixer section or unused)";
    print(`Xone3D ${kind} status=0x${hex} number=${control} value=${value} -> ${target}`);
};

/**
 * Handle every Note On / Note Off message from the Xone:3D.
 * @param {number} _channel MIDI channel (0-15)
 * @param {number} control note number
 * @param {number} value velocity
 * @param {number} status MIDI status byte
 * @param {string} _group unused (always [Master])
 */
Xone3D.note = function(_channel, control, value, status, _group) {
    Xone3D.log("NOTE", control, value, status, Xone3D.noteLookup[control]);
    const isNoteOn = (status & 0xF0) === 0x90;
    const pressed = isNoteOn && value > 0;

    if (control === Xone3D.hw.joystickFinger) {
        if (pressed) { engine.setValue("[Library]", "GoToItem", 1); }
        return;
    }
    if (control === Xone3D.hw.joystickThumb) {
        if (pressed) { Xone3D.toggle("[Skin]", "show_maximized_library"); }
        return;
    }

    const m = Xone3D.noteLookup[control];
    if (!m) { return; }

    // Illuminated buttons send Note On for every press (no Note Off),
    // so any Note On counts as a press regardless of velocity.
    if (m.type === "lit") {
        if (isNoteOn) { Xone3D.litButton(Xone3D.bank[m.bank], m.idx); }
        return;
    }
    if (m.type === "mixerCue") {
        if (isNoteOn) {
            if (Xone3D.internalMixer) {
                Xone3D.toggle(`[Channel${m.idx + 1}]`, "pfl");
            } else {
                Xone3D.led(Xone3D.hw.mixerCue[m.idx], false);
            }
        }
        return;
    }

    const b = Xone3D.bank[m.bank];
    const g = Xone3D.group(b);

    switch (m.type) {
    case "grid":
        Xone3D.gridButton(b, g, m.idx, pressed);
        break;
    case "encPush":
        if (pressed) { Xone3D.encoderPush(b, g, m.idx); }
        break;
    case "encMap1Ccw":
        if (pressed) { Xone3D.encoderTurn(b, g, m.idx, -1); }
        break;
    case "encMap1Cw":
        if (pressed) { Xone3D.encoderTurn(b, g, m.idx, 1); }
        break;
    case "smallEncPush":
        if (pressed) {
            engine.setValue(g, b.shift ? "beatloop_activate" : "reloop_toggle", 1);
        }
        break;
    case "jogTop":
        if (pressed) { engine.setValue(g, "LoadSelectedTrack", 1); }
        break;
    case "jogBottom":
        if (pressed) { b.scratchMode = !b.scratchMode; }
        break;
    case "jogLeft":
        engine.setValue(g, "rate_temp_down", pressed ? 1 : 0);
        break;
    case "jogRight":
        engine.setValue(g, "rate_temp_up", pressed ? 1 : 0);
        break;
    }
};

/**
 * Handle every Control Change message from the Xone:3D.
 * @param {number} _channel MIDI channel (0-15)
 * @param {number} control CC number
 * @param {number} value CC value
 * @param {number} status MIDI status byte
 * @param {string} _group unused (always [Master])
 */
Xone3D.cc = function(_channel, control, value, status, _group) {
    Xone3D.log("CC", control, value, status, Xone3D.ccLookup[control]);
    const hw = Xone3D.hw;
    if (control === hw.ccJoyY) { Xone3D.joystickY(value); return; }
    if (control === hw.ccJoyX) { Xone3D.joystickX(value); return; }
    if (control === hw.ccFootswitch) { return; } // free - see README
    if (control === hw.ccCrossfader || control === hw.ccFilter1 || control === hw.ccFilter2) {
        if (!Xone3D.internalMixer) { return; }
        if (control === hw.ccCrossfader) {
            engine.setParameter("[Master]", "crossfader", value / 127);
        } else {
            const ch = control === hw.ccFilter1 ? 1 : 2;
            engine.setParameter(`[QuickEffectRack1_[Channel${ch}]]`, "super1", value / 127);
        }
        return;
    }

    const m = Xone3D.ccLookup[control];
    if (!m) { return; }
    const b = Xone3D.bank[m.bank];
    const g = Xone3D.group(b);
    let norm = value / 127;
    const dn = Xone3D.deckNum(b);

    switch (m.type) {
    case "enc":
        Xone3D.encoderTurn(b, g, m.idx, Xone3D.relative(value));
        break;
    case "potUpper": {
        // EQ High / Mid / Low, Filter (Quick Effect)
        if (m.idx < 3) {
            engine.setParameter(`[EqualizerRack1_${g}_Effect1]`, `parameter${3 - m.idx}`, norm);
        } else {
            engine.setParameter(`[QuickEffectRack1_${g}]`, "super1", norm);
        }
        break;
    }
    case "potLower":
        if (m.idx === 0) {
            engine.setParameter(g, "pregain", norm);
        } else if (m.idx === 1) {
            engine.setParameter(Xone3D.fxUnitGroup(b), "mix", norm);
        }
        // pots 3 and 4 are left free for MIDI Learn
        break;
    case "fader":
        if (m.idx === 0) {
            // Tempo. Small dead zone so the middle of the fader is exactly 0.
            if (value >= 62 && value <= 65) { norm = 0.5; }
            engine.setParameter(g, "rate", norm);
        } else if (m.idx === 1) {
            engine.setParameter(g, "volume", norm);
        }
        // faders 3 and 4 are left free for MIDI Learn
        break;
    case "smallEnc": {
        const d = Xone3D.relative(value);
        if (b.shift) {
            let size = engine.getValue(g, "beatjump_size");
            size = Xone3D.clamp(d > 0 ? size * 2 : size / 2, 0.03125, 512);
            engine.setValue(g, "beatjump_size", size);
        } else {
            engine.setValue(g, d > 0 ? "beatjump_forward" : "beatjump_backward", 1);
        }
        break;
    }
    case "jog":
        Xone3D.jog(b, dn, g, Xone3D.relative(value));
        break;
    }
};

/* ======================= BUTTON LOGIC ======================= */

// Grid A-L / M-X:
//   Rows 1-2 : Hotcues 1-8        (SHIFT: delete hotcue)
//   Row 3    : CUE | LOOP IN | LOOP OUT | SHIFT
//              SHIFT+LOOP IN = loop halve, SHIFT+LOOP OUT = loop double
Xone3D.gridButton = function(b, g, idx, pressed) {
    if (idx < 8) {
        const n = idx + 1;
        if (b.shift) {
            if (pressed) { engine.setValue(g, `hotcue_${n}_clear`, 1); }
        } else {
            engine.setValue(g, `hotcue_${n}_activate`, pressed ? 1 : 0);
        }
        return;
    }
    switch (idx) {
    case 8:
        engine.setValue(g, "cue_default", pressed ? 1 : 0);
        break;
    case 9:
        if (b.shift) {
            if (pressed) { engine.setValue(g, "loop_halve", 1); }
        } else {
            engine.setValue(g, "loop_in", pressed ? 1 : 0);
        }
        break;
    case 10:
        if (b.shift) {
            if (pressed) { engine.setValue(g, "loop_double", 1); }
        } else {
            engine.setValue(g, "loop_out", pressed ? 1 : 0);
        }
        break;
    case 11:
        b.shift = pressed;
        break;
    }
};

// Illuminated row: PLAY | SYNC | KEYLOCK | DECK 1<->3 (2<->4)
Xone3D.litButton = function(b, idx) {
    const g = Xone3D.group(b);
    switch (idx) {
    case 0:
        if (b.shift) {
            engine.setValue(g, "cue_gotoandstop", 1);
        } else {
            Xone3D.toggle(g, "play");
        }
        break;
    case 1:
        Xone3D.toggle(g, "sync_enabled");
        break;
    case 2:
        if (b.shift) {
            Xone3D.toggle(g, "quantize");
        } else {
            Xone3D.toggle(g, "keylock");
        }
        break;
    case 3:
        if (b.scratching) { Xone3D.stopScratch(b); }
        b.layer = 1 - b.layer;
        Xone3D.connectLeds(b);
        return;
    }
    Xone3D.refreshLeds(b);
};

// Top encoders 1-3: effect 1-3 parameter (push = effect on/off,
// SHIFT+push = next effect). Encoder 4: effect unit super knob
// (push = route this deck into the effect unit).
Xone3D.encoderTurn = function(b, g, idx, delta) {
    const grp = idx < 3 ? Xone3D.fxGroup(b, idx + 1) : Xone3D.fxUnitGroup(b);
    const key = idx < 3 ? "meta" : "super1";
    const v = engine.getParameter(grp, key) + delta * Xone3D.encoderStep;
    engine.setParameter(grp, key, Xone3D.clamp(v, 0, 1));
};

Xone3D.encoderPush = function(b, g, idx) {
    if (idx < 3) {
        const fx = Xone3D.fxGroup(b, idx + 1);
        if (b.shift) {
            engine.setValue(fx, "effect_selector", 1);
        } else {
            Xone3D.toggle(fx, "enabled");
        }
    } else {
        Xone3D.toggle(Xone3D.fxUnitGroup(b), `group_${g}_enable`);
    }
};

/* ========================= JOG ========================= */

// Normal mode: jog bends pitch (nudge) while playing / seeks when stopped.
// Scratch mode (toggle with the jog's BOTTOM switch): vinyl-style scratching.
Xone3D.jog = function(b, deck, g, delta) {
    if (b.scratchMode) {
        if (!b.scratching) {
            engine.scratchEnable(deck, Xone3D.jogScratchTicksPerRev, 33 + 1 / 3,
                Xone3D.scratchAlpha, Xone3D.scratchBeta);
            b.scratching = true;
        }
        engine.scratchTick(deck, delta);
        if (b.scratchTimer) { engine.stopTimer(b.scratchTimer); }
        b.scratchTimer = engine.beginTimer(60, function() {
            b.scratchTimer = 0;
            Xone3D.stopScratch(b);
        }, true);
    } else {
        engine.setValue(g, "jog", delta * Xone3D.jogNudgeSensitivity);
    }
};

Xone3D.stopScratch = function(b) {
    if (b.scratchTimer) {
        engine.stopTimer(b.scratchTimer);
        b.scratchTimer = 0;
    }
    engine.scratchDisable(Xone3D.deckNum(b));
    b.scratching = false;
};

/* ======================= JOYSTICK ======================= */

// Y (up = 127): scroll the library while held. X (left = 127): switch focus
// between sidebar and track list. Finger button = open/load-to-preview item
// (GoToItem), thumb button = maximise library.
// The scroll timer only runs while the joystick is pushed up or down.
Xone3D.joystickY = function(value) {
    Xone3D.joy.y = value;
    if (Math.abs(value - 64) < Xone3D.joystickDeadzone) {
        Xone3D.joystickStop();
    } else if (!Xone3D.joy.timer) {
        Xone3D.joystickTick();
        Xone3D.joy.timer = engine.beginTimer(Xone3D.joystickRepeatMs, Xone3D.joystickTick);
    }
};

Xone3D.joystickStop = function() {
    if (Xone3D.joy.timer) {
        engine.stopTimer(Xone3D.joy.timer);
        Xone3D.joy.timer = 0;
    }
};

Xone3D.joystickTick = function() {
    const off = Xone3D.joy.y - 64;
    if (Math.abs(off) < Xone3D.joystickDeadzone) { return; }
    const steps = Math.abs(off) > 56 ? 3 : 1;
    engine.setValue("[Library]", "MoveVertical", off > 0 ? -steps : steps);
};

Xone3D.joystickX = function(value) {
    const off = value - 64;
    const zone = off > Xone3D.joystickDeadzone ? -1 : (off < -Xone3D.joystickDeadzone ? 1 : 0);
    if (zone !== 0 && zone !== Xone3D.joy.xZone) {
        engine.setValue("[Library]", zone > 0 ? "MoveFocusForward" : "MoveFocusBackward", 1);
    }
    Xone3D.joy.xZone = zone;
};
