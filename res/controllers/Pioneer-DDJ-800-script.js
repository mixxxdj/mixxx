// Pioneer-DDJ-800-script.js
// ****************************************************************************
// * Mixxx 2.6 mapping script for the Pioneer DJ DDJ-800.
// *
// * Sources:
// *  - Pioneer "DDJ-800 MIDI Message List" (E3): every MIDI address used here.
// *  - DDJ-1000.midi.xml / Pioneer-DDJ_1000-scripts.js (Arnold Kalambani):
// *    the DDJ-1000 shares the DDJ-800's MIDI layout. Values tested on that
// *    hardware are reused: the pad color numbers, the jog display start-up
// *    messages (0x5B light, 0x5D display on), the jog scratch resolution and
// *    pitch bend scale, the inverted tempo slider and the VU meter scale.
// *
// * MIDI channel layout (from the MIDI message list):
// *   0x90-0x93 / 0xB0-0xB3 : DECK 1-4 (the INPUT SELECT switch above each
// *                           mixer channel picks which deck a side controls)
// *   0x94 / 0xB4           : BEAT FX
// *   0x96 / 0xB6           : browser, master section, COLOR FX
// *   0x97,0x99,0x9B,0x9D   : performance pads of DECK 1-4
// *   0x98,0x9A,0x9C,0x9E   : performance pads of DECK 1-4 with SHIFT held
// *
// * The controller handles pad modes and pad pages (PAGE < / >) itself: each
// * mode and page sends its own note numbers. The script therefore registers
// * one handler per pad note with midi.makeInputHandler() and keeps the LEDs of
// * every mode and page up to date. The hardware shows the ones in view.
// ****************************************************************************
//
// Pad modes (PAGE 1 / PAGE 2):
//   HOT CUE    : hot cues 1-8 / 9-16. SHIFT+pad clears the hot cue.
//   PAD FX 1   : beatloop rolls 1/16 to 8 beats / Effect Unit 2 (see below).
//   BEAT JUMP  : -1 +1 -2 +2 -4 +4 -8 +8 / -16 +16 -32 +32 -64 +64 -128 +128.
//                SHIFT+pad moves the active loop by that many beats instead.
//   SAMPLER    : samplers 1-8 / 9-16. Pad plays (or loads the selected track
//                into an empty sampler). SHIFT+pad stops, or ejects if stopped.
//   KEYBOARD   : plays the "keyboard hot cue" at a pitch offset
//                (PAGE 1: 0..+7 semitones, PAGE 2: -8..-1).
//                SHIFT+pad picks which hot cue is played (default hot cue 1).
//   PAD FX 2   : Effect Unit 3 / Effect Unit 4 (see below).
//   BEAT LOOP  : loops 1/4 to 32 beats / 1/32, 1/16, 1/8, 64, halve, double,
//                move back 1 beat, move forward 1 beat. SHIFT+pad = loop roll.
//   KEY SHIFT  : pitch +1..+4 (top row), -1..-4 (bottom row) / +5..+8, -5..-8.
//                Press the lit pad again to reset. SHIFT+pad resets the key.
//
//   Effect Unit pads: pads 1-3 = effect slots 1-3 while held, pad 4 = all three
//   while held, pads 5-7 = latch slots 1-3, pad 8 = latch all three. The deck
//   is routed to the unit while any of its slots is on.
//   SHIFT+pad 1-3 loads the next effect into slot 1-3,
//   SHIFT+pad 5-7 loads the previous effect into slot 1-3.

var PioneerDDJ800 = {};

// ----------------------------------------------------------------------------
// Constants
// ----------------------------------------------------------------------------

PioneerDDJ800.DECKS = [1, 2, 3, 4];
PioneerDDJ800.NUM_PAD_HOTCUES = 16;
PioneerDDJ800.NUM_PAD_SAMPLERS = 16;
PioneerDDJ800.MAX_HOTCUES = 36;

PioneerDDJ800.PAD_MODE = {
    HOTCUE: 0x00,
    PADFX1: 0x10,
    BEATJUMP: 0x20,
    SAMPLER: 0x30,
    KEYBOARD: 0x40,
    PADFX2: 0x50,
    BEATLOOP: 0x60,
    KEYSHIFT: 0x70,
};

PioneerDDJ800.ROLL_SIZES = [0.0625, 0.125, 0.25, 0.5, 1, 2, 4, 8];
PioneerDDJ800.BEATJUMP_SIZES = [
    [-1, 1, -2, 2, -4, 4, -8, 8],
    [-16, 16, -32, 32, -64, 64, -128, 128],
];
// Pads 1-4 are the top row, pads 5-8 the bottom row.
PioneerDDJ800.KEYBOARD_OFFSETS = [
    [4, 5, 6, 7, 0, 1, 2, 3],
    [-4, -3, -2, -1, -8, -7, -6, -5],
];
PioneerDDJ800.KEYSHIFT_OFFSETS = [
    [1, 2, 3, 4, -1, -2, -3, -4],
    [5, 6, 7, 8, -5, -6, -7, -8],
];
PioneerDDJ800.BEATLOOP_SIZES_PAGE1 = [0.25, 0.5, 1, 2, 4, 8, 16, 32];
PioneerDDJ800.BEATLOOP_SIZES_PAGE2 = [0.03125, 0.0625, 0.125, 64];

// DDJ-800 TEMPO RANGE: +-6, +-10, +-16 %, WIDE
PioneerDDJ800.TEMPO_RANGES = [0.06, 0.10, 0.16, 1.0];

// Jog display: Pioneer key numbers (MIDI list, note *3), indexed by Mixxx key.
// Mixxx keys: 1-12 = C..B major, 13-24 = Cm..Bm.
PioneerDDJ800.mixxxKeyToPioneer = function(key) {
    key = Math.round(key);
    if (key >= 1 && key <= 12) {
        return 2 * key - 1;
    }
    if (key >= 13 && key <= 24) {
        return ((key - 13) * 2 + 7) % 24 + 1;
    }
    return 0;
};

// Named pad colors (RGB). They are mapped to the controller's color numbers.
PioneerDDJ800.COLOR = {
    RED: 0xFF0000,
    ORANGE: 0xFF8000,
    YELLOW: 0xFFFF00,
    GREEN: 0x00FF00,
    CYAN: 0x00FFFF,
    BLUE: 0x0000FF,
    PURPLE: 0x8000FF,
    MAGENTA: 0xFF00FF,
};

// Pad color numbers from the DDJ-1000 mapping (tested on hardware):
// blue 1, cyan 9, green 21, yellow 29, orange 32, red 39, mauve 44, purple 57,
// grey 64; 0 = dim. Between the anchors the numbers run round the hue wheel
// (blue -> cyan -> green -> yellow -> red -> purple -> back to blue).
// Each anchor is [color number, hue in degrees, unwrapped].
PioneerDDJ800.PALETTE_ANCHORS = [
    [1, 240], [9, 180], [21, 120], [29, 60], [32, 30], [39, 0],
    [44, -45], [57, -90], [63, -120],
];
PioneerDDJ800.PALETTE_GREY = 64;

// ----------------------------------------------------------------------------
// State
// ----------------------------------------------------------------------------

PioneerDDJ800.shiftPressed = {1: false, 2: false, 3: false, 4: false};
PioneerDDJ800.sideDeck = [1, 2];          // deck shown on mixer channel 1 / 2
PioneerDDJ800.sideIsDeck = [true, true];  // false when INPUT SELECT = LINE/PHONO
PioneerDDJ800.touching = {1: false, 2: false, 3: false, 4: false};
PioneerDDJ800.vinyl = {1: true, 2: true, 3: true, 4: true};
PioneerDDJ800.loopAdjust = {1: null, 2: null, 3: null, 4: null};
PioneerDDJ800.loopBlinkTimer = {};
PioneerDDJ800.syncTimer = {};
PioneerDDJ800.syncLongFired = {};
PioneerDDJ800.keyboardCue = {1: 1, 2: 1, 3: 1, 4: 1};
PioneerDDJ800.padPressed = {};            // "deck:note" -> true while held
PioneerDDJ800.hiResMsb = {};
PioneerDDJ800.display = {1: {}, 2: {}, 3: {}, 4: {}};
PioneerDDJ800.colorFxSelected = 0;
PioneerDDJ800.masterCue = false;
PioneerDDJ800.headMixKnob = 0.5;
PioneerDDJ800.fxOn = false;
PioneerDDJ800.fxTargets = ["[Master]"];

// ----------------------------------------------------------------------------
// Helpers
// ----------------------------------------------------------------------------

PioneerDDJ800.setting = function(name, fallback) {
    let value;
    try {
        value = engine.getSetting(name);
    } catch (e) {
        value = undefined;
    }
    return (value === undefined || value === null || value === "") ? fallback : value;
};

PioneerDDJ800.deckGroup = function(deck) {
    return "[Channel" + deck + "]";
};

PioneerDDJ800.groupToDeck = function(group) {
    const match = group.match(/\[Channel(\d+)\]/);
    return match ? parseInt(match[1], 10) : 0;
};

PioneerDDJ800.noteStatus = function(deck) {
    return 0x90 + deck - 1;
};

PioneerDDJ800.ccStatus = function(deck) {
    return 0xB0 + deck - 1;
};

PioneerDDJ800.led = function(status, data1, on) {
    midi.sendShortMsg(status, data1, on ? 0x7F : 0x00);
};

PioneerDDJ800.deckLed = function(deck, notes, on) {
    const status = PioneerDDJ800.noteStatus(deck);
    notes.forEach(function(note) {
        PioneerDDJ800.led(status, note, on);
    });
};

PioneerDDJ800.send14 = function(status, msbControl, value) {
    value = Math.max(0, Math.min(0x3FFF, Math.round(value)));
    midi.sendShortMsg(status, msbControl, (value >> 7) & 0x7F);
    midi.sendShortMsg(status, msbControl + 0x20, value & 0x7F);
};

// Store the MSB of a 14-bit control. The controller sends the MSB before the LSB.
PioneerDDJ800.storeMsb = function(_channel, control, value, status) {
    PioneerDDJ800.hiResMsb[(status << 8) | control] = value;
};

// Returns the 14-bit value as 0..1, using the stored MSB.
PioneerDDJ800.hiResValue = function(control, value, status) {
    const msb = PioneerDDJ800.hiResMsb[(status << 8) | (control - 0x20)] || 0;
    return ((msb << 7) | value) / 0x3FFF;
};

// ----------------------------------------------------------------------------
// Init / shutdown
// ----------------------------------------------------------------------------

PioneerDDJ800.init = function(_id, _debugging) {
    const self = PioneerDDJ800;

    // Settings (Preferences > Controllers > Pioneer DDJ-800)
    self.jogResolution = self.setting("jogTicksPerRevolution", 32767);
    self.scratchScale = self.setting("jogScratchScale", 1.5);
    self.bendScale = self.setting("jogBendScale", 0.06);
    self.alpha = 1.0 / 8;
    self.beta = self.alpha / 32;
    self.fastSeekScale = 150;
    self.loopAdjustMultiply = 50;
    self.timeRemaining = self.setting("timeMode", "remaining") === "remaining";
    self.mapMasterLevel = self.setting("softwareMasterLevel", false);
    self.mapBoothLevel = self.setting("softwareBoothLevel", false);
    self.mapHeadphoneLevel = self.setting("softwareHeadphoneLevel", false);
    self.mapHeadphoneMix = self.setting("softwareHeadphoneMix", true);
    self.fxSelectLoadsPresets = self.setting("fxSelectLoadsChainPresets", true);
    self.colorFxPresets = [
        self.setting("colorFxPreset1", 1),
        self.setting("colorFxPreset2", 2),
        self.setting("colorFxPreset3", 3),
        self.setting("colorFxPreset4", 4),
    ];
    const vinylDefault = self.setting("vinylModeDefault", true);
    self.DECKS.forEach(function(deck) {
        self.vinyl[deck] = vinylDefault;
    });

    self.buildColorMapper();

    // Make sure there are enough samplers for both sampler pad pages.
    if (engine.getValue("[App]", "num_samplers") < self.NUM_PAD_SAMPLERS) {
        engine.setValue("[App]", "num_samplers", self.NUM_PAD_SAMPLERS);
    }

    self.DECKS.forEach(function(deck) {
        const group = self.deckGroup(deck);
        engine.softTakeover(group, "rate", true);
        self.initDeckLeds(deck);
        self.initJogDisplay(deck);
        self.initPads(deck);
    });
    self.startBridge();

    engine.softTakeover("[EffectRack1_EffectUnit1]", "mix", true);
    if (self.mapMasterLevel) { engine.softTakeover("[Master]", "gain", true); }
    if (self.mapBoothLevel) { engine.softTakeover("[Master]", "booth_gain", true); }
    if (self.mapHeadphoneLevel) { engine.softTakeover("[Master]", "headGain", true); }

    // VU meters of mixer channels 1 and 2
    self.DECKS.forEach(function(deck) {
        engine.makeUnbufferedConnection(self.deckGroup(deck), "vu_meter", self.vuMeterUpdate);
    });
    midi.sendShortMsg(0xB0, 0x02, 0x00);
    midi.sendShortMsg(0xB1, 0x02, 0x00);

    // Master section LEDs
    engine.makeConnection("[Master]", "headSplit", self.updateMasterCueLeds);
    self.updateMasterCueLeds();
    self.updateColorFxLeds();

    // Beat FX
    self.applyFxRouting();

    if (self.setting("padColorTest", false)) {
        self.padColorTest();
    }

    // Ask the controller to send the current positions of its knobs, faders and
    // switches. This SysEx comes from the DDJ-400 mapping. The DDJ-800 ignores
    // it if it does not support it.
    midi.sendSysexMsg([0xF0, 0x00, 0x40, 0x05, 0x00, 0x00, 0x02, 0x06, 0x00, 0x03, 0x01, 0xF7], 12);
};

PioneerDDJ800.shutdown = function() {
    const self = PioneerDDJ800;
    if (self.bridgeTimer) {
        engine.stopTimer(self.bridgeTimer);
        self.bridgeTimer = 0;
    }
    self.DECKS.forEach(function(deck) {
        const status = self.noteStatus(deck);
        [0x0B, 0x47, 0x0C, 0x48, 0x1A, 0x1C, 0x58, 0x5C, 0x35, 0x39, 0x40, 0x15,
            0x38, 0x54, 0x68, 0x10, 0x4C, 0x11, 0x77, 0x4D, 0x50].forEach(function(note) {
            midi.sendShortMsg(status, note, 0x00);
        });
        // Jog display off (as in the DDJ-1000 mapping)
        midi.sendShortMsg(status, 0x42, 0x00);
        midi.sendShortMsg(status, 0x43, 0x00);
        midi.sendShortMsg(status, 0x5B, 0x00);
        midi.sendShortMsg(status, 0x5D, 0x7F);
        for (let note = 0; note < 0x80; note++) {
            self.sendPad(deck, note, 0x00);
        }
    });
    midi.sendShortMsg(0xB0, 0x02, 0x00);
    midi.sendShortMsg(0xB1, 0x02, 0x00);
    [0x00, 0x01, 0x02, 0x03, 0x08, 0x09, 0x0A, 0x0B, 0x62, 0x63].forEach(function(note) {
        midi.sendShortMsg(0x96, note, 0x00);
    });
    midi.sendShortMsg(0x94, 0x47, 0x00);
    midi.sendShortMsg(0x94, 0x43, 0x00);
};

// ----------------------------------------------------------------------------
// Deck button LEDs
// ----------------------------------------------------------------------------

PioneerDDJ800.initDeckLeds = function(deck) {
    const self = PioneerDDJ800;
    const group = self.deckGroup(deck);
    const bind = function(control, notes) {
        const callback = function(value) {
            self.deckLed(deck, notes, value > 0);
        };
        engine.makeConnection(group, control, callback);
        callback(engine.getValue(group, control));
    };
    bind("play_indicator", [0x0B, 0x47]);
    bind("cue_indicator", [0x0C, 0x48]);
    bind("keylock", [0x1A, 0x1C]);
    bind("sync_enabled", [0x58]);
    bind("sync_leader", [0x5C]);
    bind("quantize", [0x35, 0x39]);
    bind("slip_enabled", [0x40]);
    bind("reverseroll", [0x15]);
    bind("reverse", [0x38]);
    bind("pfl", [0x54, 0x68]);

    const loopCallback = function() {
        self.updateLoopLeds(deck);
    };
    engine.makeConnection(group, "loop_enabled", loopCallback);
    engine.makeConnection(group, "loop_start_position", loopCallback);
    self.updateLoopLeds(deck);
};

PioneerDDJ800.updateLoopLeds = function(deck) {
    const self = PioneerDDJ800;
    const group = self.deckGroup(deck);
    const enabled = engine.getValue(group, "loop_enabled") > 0;
    const loopExists = engine.getValue(group, "loop_start_position") >= 0;

    if (!enabled) {
        self.setLoopAdjust(deck, null);
    }
    if (!self.loopAdjust[deck]) {
        self.deckLed(deck, [0x10, 0x4C, 0x11, 0x77], enabled);
    }
    self.deckLed(deck, [0x4D, 0x50], enabled || loopExists);
};

PioneerDDJ800.setLoopAdjust = function(deck, mode) {
    const self = PioneerDDJ800;
    if (self.loopBlinkTimer[deck] !== undefined) {
        engine.stopTimer(self.loopBlinkTimer[deck]);
        self.loopBlinkTimer[deck] = undefined;
    }
    self.loopAdjust[deck] = mode;
    if (!mode) {
        return;
    }
    // Blink the LED of the loop point being adjusted, turn the other one off.
    let blink = true;
    const blinkNotes = mode === "in" ? [0x10, 0x4C] : [0x11, 0x77];
    const offNotes = mode === "in" ? [0x11, 0x77] : [0x10, 0x4C];
    self.deckLed(deck, offNotes, false);
    self.loopBlinkTimer[deck] = engine.beginTimer(250, function() {
        blink = !blink;
        self.deckLed(deck, blinkNotes, blink);
    });
};

// ----------------------------------------------------------------------------
// SHIFT
// ----------------------------------------------------------------------------

PioneerDDJ800.shift = function(channel, _control, value) {
    PioneerDDJ800.shiftPressed[channel + 1] = value > 0;
};

// ----------------------------------------------------------------------------
// Transport, sync and tempo
// ----------------------------------------------------------------------------

// Tap: beat sync once (or turn sync off if it is on). Hold: turn sync lock on.
PioneerDDJ800.syncPressed = function(channel, _control, value, _status, group) {
    const self = PioneerDDJ800;
    const deck = channel + 1;
    if (value) {
        self.syncLongFired[deck] = false;
        self.syncTimer[deck] = engine.beginTimer(500, function() {
            self.syncTimer[deck] = undefined;
            self.syncLongFired[deck] = true;
            engine.setValue(group, "sync_enabled", 1);
        }, true);
        return;
    }
    if (self.syncTimer[deck] !== undefined) {
        engine.stopTimer(self.syncTimer[deck]);
        self.syncTimer[deck] = undefined;
    }
    if (!self.syncLongFired[deck]) {
        if (engine.getValue(group, "sync_enabled")) {
            engine.setValue(group, "sync_enabled", 0);
        } else {
            engine.setValue(group, "beatsync", 1);
        }
    }
};

PioneerDDJ800.syncLeader = function(_channel, _control, value, _status, group) {
    if (value) {
        script.toggleControl(group, "sync_leader");
    }
};

PioneerDDJ800.cycleTempoRange = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    const ranges = PioneerDDJ800.TEMPO_RANGES;
    const current = engine.getValue(group, "rateRange");
    let idx = 0;
    for (let i = 0; i < ranges.length; i++) {
        if (Math.abs(current - ranges[i]) < 0.001) {
            idx = (i + 1) % ranges.length;
            break;
        }
    }
    engine.setValue(group, "rateRange", ranges[idx]);
};

// "-" end of the slider sends 0, "+" end sends 0x3FFF. Inverted, as in the
// DDJ-1000 mapping (<invert/>) and the DDJ-400 mapping, so the on-screen
// slider follows the hardware.
PioneerDDJ800.tempoLsb = function(_channel, control, value, status, group) {
    const full = PioneerDDJ800.hiResValue(control, value, status);
    engine.setValue(group, "rate", 1 - 2 * full);
};

// SHIFT + channel fader / crossfader "fader start"
PioneerDDJ800.faderStartPlay = function(_channel, _control, value, _status, group) {
    if (value) {
        engine.setValue(group, "play", 1);
    }
};

PioneerDDJ800.faderStartCue = function(_channel, _control, value, _status, group) {
    if (value) {
        engine.setValue(group, "cue_gotoandstop", 1);
    }
};

PioneerDDJ800.crossfaderStart = function(_channel, control, value) {
    if (!value) {
        return;
    }
    // 0x50/0x52 = A side, 0x51/0x53 = B side. 0x50/0x51 = play, 0x52/0x53 = cue.
    const orientation = (control === 0x50 || control === 0x52) ? 0 : 2;
    const play = control === 0x50 || control === 0x51;
    PioneerDDJ800.DECKS.forEach(function(deck) {
        const group = PioneerDDJ800.deckGroup(deck);
        if (engine.getValue(group, "orientation") === orientation) {
            engine.setValue(group, play ? "play" : "cue_gotoandstop", 1);
        }
    });
};

// ----------------------------------------------------------------------------
// Loops
// ----------------------------------------------------------------------------

// LOOP IN / LOOP OUT: set the loop point. With a loop active, a press switches
// the jog wheel to adjusting that loop point (press again to leave).
PioneerDDJ800.loopIn = function(channel, _control, value, _status, group) {
    PioneerDDJ800.loopPointPressed(channel + 1, group, value, "in", "loop_in");
};

PioneerDDJ800.loopOut = function(channel, _control, value, _status, group) {
    PioneerDDJ800.loopPointPressed(channel + 1, group, value, "out", "loop_out");
};

PioneerDDJ800.loopPointPressed = function(deck, group, value, mode, control) {
    const self = PioneerDDJ800;
    if (!value) {
        engine.setValue(group, control, 0);
        return;
    }
    if (engine.getValue(group, "loop_enabled")) {
        self.setLoopAdjust(deck, self.loopAdjust[deck] === mode ? null : mode);
        self.updateLoopLeds(deck);
        return;
    }
    engine.setValue(group, control, 1);
};

// ----------------------------------------------------------------------------
// Hot cue memory: MEMORY, DELETE, CUE/LOOP CALL
// ----------------------------------------------------------------------------

// MEMORY: store a hot cue in the first free slot (a saved loop if a loop is on).
PioneerDDJ800.memory = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    const control = engine.getValue(group, "loop_enabled") > 0 ? "_setloop" : "_setcue";
    for (let i = 1; i <= PioneerDDJ800.NUM_PAD_HOTCUES; i++) {
        if (engine.getValue(group, "hotcue_" + i + "_status") === 0) {
            engine.setValue(group, "hotcue_" + i + control, 1);
            engine.setValue(group, "hotcue_" + i + control, 0);
            return;
        }
    }
};

// DELETE: delete the hot cue that was last used.
PioneerDDJ800.deleteCue = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    const focus = engine.getValue(group, "hotcue_focus");
    if (focus >= 1) {
        engine.setValue(group, "hotcue_" + focus + "_clear", 1);
    }
};

PioneerDDJ800.memoryShift = function(_channel, _control, value, _status, group) {
    if (value) {
        engine.setValue(group, "hotcue_focus_color_next", 1);
    }
};

PioneerDDJ800.deleteShift = function(_channel, _control, value, _status, group) {
    if (value) {
        engine.setValue(group, "hotcue_focus_color_prev", 1);
    }
};

// CUE/LOOP CALL: with a loop active, halve or double it. Otherwise jump to
// the previous or next hot cue.
PioneerDDJ800.callPrev = function(_channel, _control, value, _status, group) {
    PioneerDDJ800.cueLoopCall(group, value, -1);
};

PioneerDDJ800.callNext = function(_channel, _control, value, _status, group) {
    PioneerDDJ800.cueLoopCall(group, value, 1);
};

PioneerDDJ800.cueLoopCall = function(group, value, direction) {
    if (!value) {
        return;
    }
    if (engine.getValue(group, "loop_enabled")) {
        engine.setValue(group, direction < 0 ? "loop_halve" : "loop_double", 1);
        return;
    }
    const samples = engine.getValue(group, "track_samples");
    if (samples <= 0) {
        return;
    }
    const current = engine.getValue(group, "playposition") * samples;
    const margin = 1024; // samples, so the hot cue we are on is skipped
    let best = -1;
    let bestPos = direction < 0 ? -Infinity : Infinity;
    for (let i = 1; i <= PioneerDDJ800.MAX_HOTCUES; i++) {
        if (engine.getValue(group, "hotcue_" + i + "_status") === 0) {
            continue;
        }
        const pos = engine.getValue(group, "hotcue_" + i + "_position");
        if (direction < 0 && pos < current - margin && pos > bestPos) {
            best = i; bestPos = pos;
        } else if (direction > 0 && pos > current + margin && pos < bestPos) {
            best = i; bestPos = pos;
        }
    }
    if (best > 0) {
        engine.setValue(group, "hotcue_" + best + "_goto", 1);
    }
};

// ----------------------------------------------------------------------------
// Jog wheels
// ----------------------------------------------------------------------------

PioneerDDJ800.scratchOn = function(deck) {
    const self = PioneerDDJ800;
    engine.scratchEnable(deck, self.jogResolution, 33 + 1 / 3, self.alpha, self.beta);
};

PioneerDDJ800.jogTouch = function(channel, _control, value, _status, _group) {
    const self = PioneerDDJ800;
    const deck = channel + 1;
    self.touching[deck] = value > 0;
    if (self.loopAdjust[deck]) {
        return;
    }
    if (value > 0 && self.vinyl[deck]) {
        self.scratchOn(deck);
    } else {
        engine.scratchDisable(deck);
    }
};

// Platter top, VINYL mode on (CC 0x22)
PioneerDDJ800.jogVinyl = function(channel, _control, value, _status, group) {
    const self = PioneerDDJ800;
    const deck = channel + 1;
    self.vinyl[deck] = true;
    if (self.touching[deck] && !engine.isScratching(deck) && !self.loopAdjust[deck]) {
        self.scratchOn(deck);
    }
    self.jogTick(deck, group, value - 64);
};

// Platter top, VINYL mode off (CC 0x23)
PioneerDDJ800.jogNoVinyl = function(channel, _control, value, _status, group) {
    const self = PioneerDDJ800;
    const deck = channel + 1;
    self.vinyl[deck] = false;
    if (engine.isScratching(deck)) {
        engine.scratchDisable(deck, false);
    }
    self.jogTick(deck, group, value - 64);
};

// Platter side (CC 0x21)
PioneerDDJ800.jogSide = function(channel, _control, value, _status, group) {
    PioneerDDJ800.jogTick(channel + 1, group, value - 64);
};

PioneerDDJ800.jogTick = function(deck, group, delta) {
    const self = PioneerDDJ800;
    const adjust = self.loopAdjust[deck];
    if (adjust && engine.getValue(group, "loop_enabled")) {
        const control = adjust === "in" ? "loop_start_position" : "loop_end_position";
        engine.setValue(group, control,
            engine.getValue(group, control) + delta * self.loopAdjustMultiply);
        return;
    }
    if (engine.isScratching(deck)) {
        engine.scratchTick(deck, delta * self.scratchScale);
    } else {
        engine.setValue(group, "jog", delta * self.bendScale);
    }
};

// SHIFT + jog or SEARCH + jog: fast search
PioneerDDJ800.jogSearch = function(_channel, _control, value, _status, group) {
    engine.setValue(group, "jog", (value - 64) * PioneerDDJ800.fastSeekScale * PioneerDDJ800.bendScale);
};

// SHIFT + SLIP toggles VINYL mode on the controller, which then sends platter
// moves on CC 0x22 or 0x23. Follow the switch until the next platter move
// confirms it.
PioneerDDJ800.vinylToggle = function(channel, _control, value) {
    if (value) {
        const deck = channel + 1;
        PioneerDDJ800.vinyl[deck] = !PioneerDDJ800.vinyl[deck];
    }
};

// ----------------------------------------------------------------------------
// Mixer
// ----------------------------------------------------------------------------

// INPUT SELECT switch: 0x55 = DECK1/2, 0x56 = DECK3/4, 0x57 = LINE/PHONO.
PioneerDDJ800.inputSelect = function(channel, control, value) {
    if (!value) {
        return;
    }
    const self = PioneerDDJ800;
    const side = channel % 2; // 0 = mixer channel 1 (left), 1 = mixer channel 2 (right)
    if (control === 0x55) {
        self.sideDeck[side] = side + 1;
        self.sideIsDeck[side] = true;
    } else if (control === 0x56) {
        self.sideDeck[side] = side + 3;
        self.sideIsDeck[side] = true;
    } else {
        self.sideIsDeck[side] = false;
        midi.sendShortMsg(0xB0 + side, 0x02, 0x00);
    }
};

PioneerDDJ800.vuMeterUpdate = function(value, group) {
    const self = PioneerDDJ800;
    const deck = self.groupToDeck(group);
    const side = (deck - 1) % 2;
    if (!self.sideIsDeck[side] || self.sideDeck[side] !== deck) {
        return;
    }
    midi.sendShortMsg(0xB0 + side, 0x02, Math.min(0x7F, Math.round(value * 127)));
};

PioneerDDJ800.masterLevel = function(_channel, control, value, status) {
    if (PioneerDDJ800.mapMasterLevel) {
        engine.setParameter("[Master]", "gain", PioneerDDJ800.hiResValue(control, value, status));
    }
};

PioneerDDJ800.boothLevel = function(_channel, control, value, status) {
    if (PioneerDDJ800.mapBoothLevel) {
        engine.setParameter("[Master]", "booth_gain", PioneerDDJ800.hiResValue(control, value, status));
    }
};

PioneerDDJ800.headphoneLevel = function(_channel, control, value, status) {
    if (PioneerDDJ800.mapHeadphoneLevel) {
        engine.setParameter("[Master]", "headGain", PioneerDDJ800.hiResValue(control, value, status));
    }
};

PioneerDDJ800.headphoneMix = function(_channel, control, value, status) {
    const self = PioneerDDJ800;
    self.headMixKnob = self.hiResValue(control, value, status);
    if (self.mapHeadphoneMix && !self.masterCue) {
        engine.setParameter("[Master]", "headMix", self.headMixKnob);
    }
};

// MASTER CUE: hear the main mix in the headphones (overrides HEADPHONES MIXING).
PioneerDDJ800.masterCuePressed = function(_channel, _control, value) {
    if (!value) {
        return;
    }
    const self = PioneerDDJ800;
    self.masterCue = !self.masterCue;
    engine.setParameter("[Master]", "headMix", self.masterCue ? 1 : self.headMixKnob);
    self.updateMasterCueLeds();
};

// SHIFT + MASTER CUE: split cue (cue in the left ear, main mix in the right ear)
PioneerDDJ800.masterCueShift = function(_channel, _control, value) {
    if (value) {
        script.toggleControl("[Master]", "headSplit");
    }
};

PioneerDDJ800.updateMasterCueLeds = function() {
    PioneerDDJ800.led(0x96, 0x63, PioneerDDJ800.masterCue);
    PioneerDDJ800.led(0x96, 0x62, engine.getValue("[Master]", "headSplit") > 0);
};

PioneerDDJ800.samplerVolume = function(_channel, control, value, status) {
    const level = PioneerDDJ800.hiResValue(control, value, status);
    const count = engine.getValue("[App]", "num_samplers");
    for (let i = 1; i <= count; i++) {
        engine.setParameter("[Sampler" + i + "]", "volume", level);
    }
};

// MIC OFF/ON switch: 0x6A = OFF, 0x6B = ON (only the 0x7F message counts).
PioneerDDJ800.micSwitch = function(_channel, control, value) {
    if (!value) {
        return;
    }
    const on = control === 0x6B ? 1 : 0;
    engine.setValue("[Microphone]", "talkover", on);
    engine.setValue("[Microphone2]", "talkover", on);
};

// ----------------------------------------------------------------------------
// Browser
// ----------------------------------------------------------------------------

PioneerDDJ800.viewPressed = function(_channel, _control, value) {
    if (value) {
        script.toggleControl("[Skin]", "show_maximized_library");
    }
};

PioneerDDJ800.viewLongPressed = function(_channel, _control, value) {
    if (value) {
        script.toggleControl("[Skin]", "show_samplers");
    }
};

PioneerDDJ800.viewShiftPressed = function(_channel, _control, value) {
    if (value) {
        script.toggleControl("[Skin]", "show_effectrack");
    }
};

// ----------------------------------------------------------------------------
// SOUND COLOR FX
// ----------------------------------------------------------------------------
// Each of the 4 buttons loads a Quick Effect chain preset on all decks (the
// preset numbers are set in the controller settings). Pressing the lit button
// again turns the Quick Effect off. The COLOR knobs control the super knob.

PioneerDDJ800.colorFxPressed = function(_channel, control, value) {
    if (!value) {
        return;
    }
    const self = PioneerDDJ800;
    const index = (control & 0x07) + 1; // 0x00-0x03 and 0x08-0x0B (SHIFT)
    if (self.colorFxSelected === index) {
        self.colorFxSelected = 0;
        self.DECKS.forEach(function(deck) {
            engine.setValue("[QuickEffectRack1_[Channel" + deck + "]]", "enabled", 0);
        });
    } else {
        self.colorFxSelected = index;
        self.DECKS.forEach(function(deck) {
            const group = "[QuickEffectRack1_[Channel" + deck + "]]";
            engine.setValue(group, "loaded_chain_preset", self.colorFxPresets[index - 1]);
            engine.setValue(group, "enabled", 1);
        });
    }
    self.updateColorFxLeds();
};

PioneerDDJ800.updateColorFxLeds = function() {
    for (let i = 1; i <= 4; i++) {
        const on = PioneerDDJ800.colorFxSelected === i;
        PioneerDDJ800.led(0x96, i - 1, on);
        PioneerDDJ800.led(0x96, i + 7, on);
    }
};

// ----------------------------------------------------------------------------
// BEAT FX -> Effect Unit 1
// ----------------------------------------------------------------------------
// FX SELECT (14 positions) loads chain presets 1-14 of the Effect Unit.
// CH SELECT picks where the effect goes, BEAT FX ON/OFF routes the unit
// there (or removes it). LEVEL/DEPTH sets the dry/wet mix. BEAT < / > lower or
// raise the super knob (which usually sets the effect's beat time).
// SHIFT + BEAT < / > loads the previous or next chain preset.

PioneerDDJ800.FX_UNIT = "[EffectRack1_EffectUnit1]";

PioneerDDJ800.fxSelect = function(_channel, control, value) {
    const self = PioneerDDJ800;
    if (!value || !self.fxSelectLoadsPresets) {
        return;
    }
    const preset = control - 0x20 + 1;
    const available = engine.getValue(self.FX_UNIT, "num_chain_presets");
    if (available > 0 && preset > available) {
        return;
    }
    engine.setValue(self.FX_UNIT, "loaded_chain_preset", preset);
};

PioneerDDJ800.fxChannel = function(_channel, control, value) {
    if (!value) {
        return;
    }
    const self = PioneerDDJ800;
    let targets;
    if (control >= 0x10 && control <= 0x13) {          // 4-channel mode CH1-4
        targets = [self.deckGroup(control - 0x10 + 1)];
    } else if (control === 0x1C || control === 0x1D) { // 2-channel mode CH1/CH2
        targets = [self.deckGroup(self.sideDeck[control - 0x1C])];
    } else if (control === 0x1E || control === 0x1F) { // 2-channel mode CH3/CH4
        targets = [self.deckGroup(control - 0x1E + 3)];
    } else if (control === 0x14) {
        targets = ["[Master]"];
    } else if (control === 0x16) {
        targets = [];
        const count = engine.getValue("[App]", "num_samplers");
        for (let i = 1; i <= count; i++) {
            targets.push("[Sampler" + i + "]");
        }
    } else {
        return;
    }
    self.fxTargets = targets;
    self.applyFxRouting();
};

PioneerDDJ800.applyFxRouting = function() {
    const self = PioneerDDJ800;
    const all = ["[Master]"];
    self.DECKS.forEach(function(deck) {
        all.push(self.deckGroup(deck));
    });
    const count = engine.getValue("[App]", "num_samplers");
    for (let i = 1; i <= count; i++) {
        all.push("[Sampler" + i + "]");
    }
    all.forEach(function(group) {
        const on = self.fxOn && self.fxTargets.indexOf(group) !== -1;
        engine.setValue(self.FX_UNIT, "group_" + group + "_enable", on ? 1 : 0);
    });
    self.updateBeatFxLed();
};

PioneerDDJ800.fxOnOff = function(_channel, _control, value) {
    if (!value) {
        return;
    }
    const self = PioneerDDJ800;
    self.fxOn = !self.fxOn;
    if (self.fxOn) {
        // Make sure the loaded effects are switched on.
        for (let i = 1; i <= 3; i++) {
            const group = "[EffectRack1_EffectUnit1_Effect" + i + "]";
            if (engine.getValue(group, "loaded") && !engine.getValue(group, "enabled")) {
                engine.setValue(group, "enabled", 1);
            }
        }
    }
    self.applyFxRouting();
};

// SHIFT + ON/OFF: effect on only while held
PioneerDDJ800.fxOnOffShift = function(_channel, _control, value) {
    PioneerDDJ800.fxOn = value > 0;
    PioneerDDJ800.applyFxRouting();
};

PioneerDDJ800.updateBeatFxLed = function() {
    PioneerDDJ800.led(0x94, 0x47, PioneerDDJ800.fxOn);
    PioneerDDJ800.led(0x94, 0x43, PioneerDDJ800.fxOn);
};

PioneerDDJ800.fxLevel = function(_channel, control, value, status) {
    engine.setParameter(PioneerDDJ800.FX_UNIT, "mix", PioneerDDJ800.hiResValue(control, value, status));
};

PioneerDDJ800.beatPressed = function(_channel, control, value) {
    if (!value) {
        return;
    }
    const unit = PioneerDDJ800.FX_UNIT;
    const step = control === 0x4A ? -1 / 16 : 1 / 16;
    const current = engine.getParameter(unit, "super1");
    engine.setParameter(unit, "super1", Math.max(0, Math.min(1, current + step)));
};

PioneerDDJ800.beatShiftPressed = function(_channel, control, value) {
    if (value) {
        engine.setValue(PioneerDDJ800.FX_UNIT,
            control === 0x66 ? "prev_chain_preset" : "next_chain_preset", 1);
    }
};

// ----------------------------------------------------------------------------
// Jog display (center screen of each jog wheel)
// ----------------------------------------------------------------------------

PioneerDDJ800.initJogDisplay = function(deck) {
    const self = PioneerDDJ800;
    const group = self.deckGroup(deck);
    const status = self.noteStatus(deck);

    // Start-up messages from the DDJ-1000 mapping: jog light on, display on,
    // time cleared. (0x5B is not in the DDJ-800 list; it is ignored if unused.)
    midi.sendShortMsg(status, 0x5B, 0x01);
    midi.sendShortMsg(status, 0x5D, 0x00);
    midi.sendShortMsg(status, 0x42, 0x00);
    midi.sendShortMsg(status, 0x43, 0x00);
    midi.sendShortMsg(status, 0x44, self.timeRemaining ? 0x7F : 0x00);

    const update = function() {
        self.updateJogDisplay(deck, false);
    };
    const full = function() {
        self.updateJogDisplay(deck, true);
    };
    engine.makeConnection(group, "playposition", update);
    ["bpm", "file_bpm", "key", "pitch_adjust", "sync_enabled", "sync_leader",
        "cue_point"].forEach(function(control) {
        engine.makeConnection(group, control, update);
    });
    engine.makeConnection(group, "track_loaded", full);
    engine.makeConnection(group, "duration", full);
    self.updateJogDisplay(deck, true);
};

// Send a value only if it changed since the last time (or if force is set).
PioneerDDJ800.displaySend = function(deck, key, value, sendFunction, force) {
    const cache = PioneerDDJ800.display[deck];
    if (!force && cache[key] === value) {
        return;
    }
    cache[key] = value;
    sendFunction(value);
};

// Deck state for ddj800-bridge.py, which draws the jog screens over HID.
// Private SysEx F0 7D 44 38 <deck> <loaded> <remaining> <pos ms x4> <duration ms x4>
// <bpm*100 x3> <key> <cue ms x4> <first beat ms x4> <file bpm*100 x3> F7 (7-bit groups, MSB first).
// Without the bridge, the unit ignores it.
PioneerDDJ800.bridgeTimer = 0;

// Called from init: send both decks' state every 50 ms.
PioneerDDJ800.startBridge = function() {
    PioneerDDJ800.bridgeTimer = engine.beginTimer(50, function() {
        PioneerDDJ800.sendBridgeState(1);
        PioneerDDJ800.sendBridgeState(2);
    });
};

PioneerDDJ800.sendBridgeState = function(deck) {
    const self = PioneerDDJ800;
    if (deck > 2) {
        return;
    }
    const group = self.deckGroup(deck);
    const seven = function(value, count) {
        const out = [];
        let v = Math.max(0, Math.floor(value));
        for (let i = 0; i < count; i++) {
            out.unshift(v & 0x7F);
            v = Math.floor(v / 128);
        }
        return out;
    };
    const loaded = engine.getValue(group, "track_loaded") > 0;
    const duration = loaded ? engine.getValue(group, "duration") : 0;
    const posMs = engine.getValue(group, "playposition") * duration * 1000;
    const bpm = engine.getValue(group, "bpm");
    const sampleRate = engine.getValue(group, "track_samplerate");
    const cuePoint = engine.getValue(group, "cue_point");
    const cueMs = (cuePoint >= 0 && sampleRate > 0) ? cuePoint / (2 * sampleRate) * 1000 : 0x0FFFFFFF;
    let firstBeatMs = 0;
    if (bpm > 0) {
        const beatMs = 60000 / (engine.getValue(group, "file_bpm") || bpm);
        const lastBeat = posMs - engine.getValue(group, "beat_distance") * beatMs;
        firstBeatMs = ((lastBeat % beatMs) + beatMs) % beatMs;
    }
    const msg = [0xF0, 0x7D, 0x44, 0x38, deck, loaded ? 1 : 0, self.timeRemaining ? 1 : 0]
        .concat(seven(posMs, 4), seven(duration * 1000, 4), seven(Math.min(bpm, 999.99) * 100, 3),
            [Math.max(0, Math.min(24, engine.getValue(group, "key")))],
            seven(cueMs, 4), seven(firstBeatMs, 4),
            seven(Math.min(engine.getValue(group, "file_bpm") || bpm, 999.99) * 100, 3), [0xF7]);
    midi.sendSysexMsg(msg, msg.length);
};

PioneerDDJ800.updateJogDisplay = function(deck, force) {
    const self = PioneerDDJ800;
    const group = self.deckGroup(deck);
    const noteSt = self.noteStatus(deck);
    const ccSt = self.ccStatus(deck);
    const loaded = engine.getValue(group, "track_loaded") > 0;

    if (!loaded) {
        // Clear the time, as the DDJ-1000 mapping does, and blank the display.
        self.displaySend(deck, "min", 0, function(v) {
            midi.sendShortMsg(noteSt, 0x42, v);
        }, force);
        self.displaySend(deck, "sec", 0, function(v) {
            midi.sendShortMsg(noteSt, 0x43, v);
        }, force);
        self.displaySend(deck, "hide", 0x7F, function(v) {
            midi.sendShortMsg(noteSt, 0x5D, v);
        }, force);
        return;
    }
    self.displaySend(deck, "hide", 0x00, function(v) {
        midi.sendShortMsg(noteSt, 0x5D, v);
    }, force);

    // Degrees the platter would have turned at 33 1/3 RPM (200 degrees per second)
    const toDegrees = function(seconds) {
        return Math.floor(((seconds * 200) % 360 + 360) % 360);
    };

    const duration = engine.getValue(group, "duration");
    const elapsed = engine.getValue(group, "playposition") * duration;
    self.displaySend(deck, "bar", toDegrees(elapsed), function(v) {
        self.send14(ccSt, 0x14, v);
    }, force);

    const shown = Math.max(0, self.timeRemaining ? duration - elapsed : elapsed);
    self.displaySend(deck, "min", Math.min(99, Math.floor(shown / 60)), function(v) {
        midi.sendShortMsg(noteSt, 0x42, v);
    }, force);
    self.displaySend(deck, "sec", Math.floor(shown % 60), function(v) {
        midi.sendShortMsg(noteSt, 0x43, v);
    }, force);

    // cue_point is in samples (interleaved stereo).
    const cuePoint = engine.getValue(group, "cue_point");
    const sampleRate = engine.getValue(group, "track_samplerate");
    const cueMarker = (cuePoint >= 0 && sampleRate > 0) ? toDegrees(cuePoint / (2 * sampleRate)) : 0x3FFF;
    self.displaySend(deck, "cue", cueMarker, function(v) {
        self.send14(ccSt, 0x17, v);
    }, force);

    const bpm = engine.getValue(group, "bpm");
    self.displaySend(deck, "bpm", Math.round(Math.min(999.9, bpm) * 10), function(v) {
        self.send14(ccSt, 0x15, v);
    }, force);

    // Playing speed: 1000 = 0.0 %, one step = 0.1 % (same as the DDJ-1000 mapping)
    const fileBpm = engine.getValue(group, "file_bpm");
    const speedPercent = fileBpm > 0 ? (bpm / fileBpm - 1) * 100 : 0;
    const speed = Math.max(0, Math.min(2000, Math.round(speedPercent * 10) + 1000));
    self.displaySend(deck, "speed", speed, function(v) {
        self.send14(ccSt, 0x16, v);
    }, force);

    self.displaySend(deck, "key", self.mixxxKeyToPioneer(engine.getValue(group, "key")), function(v) {
        midi.sendShortMsg(noteSt, 0x49, v);
    }, force);
    const variation = Math.max(1, Math.min(25, 13 + Math.round(engine.getValue(group, "pitch_adjust"))));
    self.displaySend(deck, "keyvar", variation, function(v) {
        midi.sendShortMsg(noteSt, 0x4A, v);
    }, force);

    self.displaySend(deck, "leader", engine.getValue(group, "sync_leader") > 0, function(v) {
        self.led(noteSt, 0x59, v);
    }, force);
    self.displaySend(deck, "sync", engine.getValue(group, "sync_enabled") > 0, function(v) {
        self.led(noteSt, 0x5A, v);
    }, force);
};

// ----------------------------------------------------------------------------
// Pad colors
// ----------------------------------------------------------------------------
// The pads take a color number from 1 to 127 (0 = dim). The anchor numbers
// come from the DDJ-1000 mapping. The numbers between them are interpolated
// round the hue wheel. The "padColorTest" setting shows sample colors.

PioneerDDJ800.buildColorMapper = function() {
    const self = PioneerDDJ800;
    const anchors = self.PALETTE_ANCHORS;
    const map = {};
    for (let a = 0; a < anchors.length - 1; a++) {
        const v0 = anchors[a][0], h0 = anchors[a][1];
        const v1 = anchors[a + 1][0], h1 = anchors[a + 1][1];
        for (let v = v0; v < v1; v++) {
            const h = h0 + (h1 - h0) * (v - v0) / (v1 - v0);
            const rgb = self.hsvToRgb(((h % 360) + 360) % 360, 1, 1);
            if (map[rgb] === undefined) {
                map[rgb] = v;
            }
        }
    }
    map[0x808080] = self.PALETTE_GREY;
    try {
        self.colorMapper = new ColorMapper(map);
    } catch (e) {
        self.colorMapper = null;
    }
};

PioneerDDJ800.hsvToRgb = function(h, s, v) {
    const c = v * s;
    const x = c * (1 - Math.abs((h / 60) % 2 - 1));
    const m = v - c;
    let r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; } else if (h < 120) { r = x; g = c; } else if (h < 180) { g = c; b = x; } else if (h < 240) { g = x; b = c; } else if (h < 300) { r = x; b = c; } else { r = c; b = x; }
    const to255 = function(f) {
        return Math.round((f + m) * 255);
    };
    return (to255(r) << 16) | (to255(g) << 8) | to255(b);
};

PioneerDDJ800.padColor = function(rgb) {
    const mapper = PioneerDDJ800.colorMapper;
    if (rgb === undefined || rgb === null || rgb < 0 || !mapper) {
        return 21; // green, the DDJ-1000 mapping's hot cue color
    }
    const value = mapper.getValueForNearestColor(rgb);
    return value > 0 ? value : 21;
};

PioneerDDJ800.padColorTest = function() {
    // Deck 1, HOT CUE mode. PAGE 1: the DDJ-1000 anchors. PAGE 2: higher,
    // untested numbers, to see what the upper half of the range looks like.
    const page1 = [1, 9, 21, 29, 32, 39, 44, 57];
    const page2 = [64, 72, 80, 88, 96, 104, 112, 120];
    for (let i = 0; i < 8; i++) {
        PioneerDDJ800.sendPad(1, 0x00 + i, page1[i]);
        PioneerDDJ800.sendPad(1, 0x08 + i, page2[i]);
        console.log("DDJ-800 color test: pad " + (i + 1) + " page 1 = " + page1[i] + ", page 2 = " + page2[i]);
    }
};

// ----------------------------------------------------------------------------
// Performance pads
// ----------------------------------------------------------------------------

PioneerDDJ800.padStatus = function(deck, shifted) {
    return 0x97 + (deck - 1) * 2 + (shifted ? 1 : 0);
};

PioneerDDJ800.sendPad = function(deck, note, value) {
    midi.sendShortMsg(PioneerDDJ800.padStatus(deck, false), note, value);
    midi.sendShortMsg(PioneerDDJ800.padStatus(deck, true), note, value);
};

PioneerDDJ800.initPads = function(deck) {
    const self = PioneerDDJ800;
    const group = self.deckGroup(deck);

    // Input handlers for every pad note, with and without SHIFT.
    [false, true].forEach(function(shifted) {
        const status = self.padStatus(deck, shifted);
        for (let note = 0; note < 0x80; note++) {
            midi.makeInputHandler(status, note, function(_channel, control, value) {
                self.padInput(deck, shifted, control, value);
            });
        }
    });

    // Hot cues (also used by KEYBOARD mode)
    for (let n = 1; n <= self.NUM_PAD_HOTCUES; n++) {
        const cb = function() {
            self.updateHotcuePad(deck, n);
            if (self.keyboardCue[deck] === n) {
                self.updateKeyboardPads(deck);
            }
        };
        engine.makeConnection(group, "hotcue_" + n + "_status", cb);
        engine.makeConnection(group, "hotcue_" + n + "_color", cb);
        self.updateHotcuePad(deck, n);
    }

    // Pitch: KEYBOARD and KEY SHIFT
    engine.makeConnection(group, "pitch_adjust", function() {
        self.updateKeyboardPads(deck);
        self.updateKeyShiftPads(deck);
    });
    self.updateKeyboardPads(deck);
    self.updateKeyShiftPads(deck);

    // BEAT LOOP
    const bindLoopPad = function(size, note) {
        const cb = function(value) {
            self.sendPad(deck, note, value ? self.padColor(self.COLOR.GREEN) : 0);
        };
        engine.makeConnection(group, "beatloop_" + size + "_enabled", cb);
        cb(engine.getValue(group, "beatloop_" + size + "_enabled"));
    };
    self.BEATLOOP_SIZES_PAGE1.forEach(function(size, i) {
        bindLoopPad(size, self.PAD_MODE.BEATLOOP + i);
    });
    self.BEATLOOP_SIZES_PAGE2.forEach(function(size, i) {
        bindLoopPad(size, self.PAD_MODE.BEATLOOP + 8 + i);
    });
    for (let i = 4; i < 8; i++) {
        self.sendPad(deck, self.PAD_MODE.BEATLOOP + 8 + i, 0);
    }

    // Effect Unit pads (units 2, 3 and 4)
    [2, 3, 4].forEach(function(unit) {
        const cb = function() {
            self.updateFxUnitPads(unit);
        };
        for (let slot = 1; slot <= 3; slot++) {
            engine.makeConnection("[EffectRack1_EffectUnit" + unit + "_Effect" + slot + "]", "enabled", cb);
        }
        engine.makeConnection("[EffectRack1_EffectUnit" + unit + "]", "group_" + group + "_enable", cb);
        self.updateFxUnitPads(unit);
    });

    // Momentary pads (rolls, beat jump) start dim
    for (let i = 0; i < 8; i++) {
        self.sendPad(deck, self.PAD_MODE.PADFX1 + i, 0);
        self.sendPad(deck, self.PAD_MODE.BEATJUMP + i, 0);
        self.sendPad(deck, self.PAD_MODE.BEATJUMP + 8 + i, 0);
    }

    // Samplers are shared by all decks: connect once.
    if (deck === 1) {
        for (let n = 1; n <= self.NUM_PAD_SAMPLERS; n++) {
            const samplerGroup = "[Sampler" + n + "]";
            const cb = function() {
                self.updateSamplerPad(n);
            };
            engine.makeConnection(samplerGroup, "track_loaded", cb);
            engine.makeConnection(samplerGroup, "play", cb);
            self.updateSamplerPad(n);
        }
    }
};

PioneerDDJ800.padInput = function(deck, shifted, note, value) {
    const self = PioneerDDJ800;
    const group = self.deckGroup(deck);
    const mode = note & 0x70;
    const page = (note & 0x08) ? 1 : 0;
    const pad = note & 0x07;
    const pressed = value > 0;
    const key = deck + ":" + note;

    switch (mode) {
    case self.PAD_MODE.HOTCUE: {
        const n = pad + 1 + page * 8;
        if (shifted) {
            if (pressed) {
                engine.setValue(group, "hotcue_" + n + "_clear", 1);
            }
        } else {
            engine.setValue(group, "hotcue_" + n + "_activate", pressed ? 1 : 0);
        }
        break;
    }
    case self.PAD_MODE.PADFX1:
        if (page === 0) {
            const size = self.ROLL_SIZES[pad];
            engine.setValue(group, "beatlooproll_" + size + "_activate", pressed ? 1 : 0);
            self.sendPad(deck, note, pressed ? self.padColor(self.COLOR.CYAN) : 0);
        } else {
            self.fxUnitPad(deck, 2, pad, shifted, pressed);
        }
        break;
    case self.PAD_MODE.PADFX2:
        self.fxUnitPad(deck, page === 0 ? 3 : 4, pad, shifted, pressed);
        break;
    case self.PAD_MODE.BEATJUMP: {
        const beats = self.BEATJUMP_SIZES[page][pad];
        if (pressed) {
            const prefix = shifted ? "loop_move_" : "beatjump_";
            engine.setValue(group, prefix + Math.abs(beats) + (beats < 0 ? "_backward" : "_forward"), 1);
        }
        self.sendPad(deck, note, pressed ? self.padColor(beats < 0 ? self.COLOR.ORANGE : self.COLOR.BLUE) : 0);
        break;
    }
    case self.PAD_MODE.SAMPLER: {
        const samplerGroup = "[Sampler" + (pad + 1 + page * 8) + "]";
        if (!pressed) {
            break;
        }
        if (shifted) {
            if (engine.getValue(samplerGroup, "play")) {
                engine.setValue(samplerGroup, "cue_gotoandstop", 1);
            } else if (engine.getValue(samplerGroup, "track_loaded")) {
                engine.setValue(samplerGroup, "eject", 1);
                engine.setValue(samplerGroup, "eject", 0);
            }
        } else if (engine.getValue(samplerGroup, "track_loaded")) {
            engine.setValue(samplerGroup, "cue_gotoandplay", 1);
        } else {
            engine.setValue(samplerGroup, "LoadSelectedTrack", 1);
        }
        break;
    }
    case self.PAD_MODE.KEYBOARD:
        if (!pressed) {
            break;
        }
        if (shifted) {
            self.keyboardCue[deck] = pad + 1 + page * 8;
            self.updateKeyboardPads(deck);
        } else {
            const cue = self.keyboardCue[deck];
            engine.setValue(group, "pitch_adjust", self.KEYBOARD_OFFSETS[page][pad]);
            if (engine.getValue(group, "hotcue_" + cue + "_status") > 0) {
                engine.setValue(group, "hotcue_" + cue + "_gotoandplay", 1);
            } else {
                engine.setValue(group, "cue_gotoandplay", 1);
            }
        }
        break;
    case self.PAD_MODE.BEATLOOP:
        self.beatLoopPad(deck, group, note, page, pad, shifted, pressed);
        break;
    case self.PAD_MODE.KEYSHIFT:
        if (!pressed) {
            break;
        }
        if (shifted) {
            engine.setValue(group, "reset_key", 1);
        } else {
            const offset = self.KEYSHIFT_OFFSETS[page][pad];
            const current = Math.round(engine.getValue(group, "pitch_adjust"));
            engine.setValue(group, "pitch_adjust", current === offset ? 0 : offset);
        }
        break;
    }

    if (pressed) {
        self.padPressed[key] = true;
    } else {
        delete self.padPressed[key];
    }
};

PioneerDDJ800.beatLoopPad = function(deck, group, note, page, pad, shifted, pressed) {
    const self = PioneerDDJ800;
    if (page === 0 || pad < 4) {
        const size = page === 0 ? self.BEATLOOP_SIZES_PAGE1[pad] : self.BEATLOOP_SIZES_PAGE2[pad];
        if (shifted) {
            engine.setValue(group, "beatlooproll_" + size + "_activate", pressed ? 1 : 0);
        } else if (pressed) {
            engine.setValue(group, "beatloop_" + size + "_toggle", 1);
        }
        return;
    }
    // PAGE 2, bottom row: loop tools
    const controls = ["loop_halve", "loop_double", "loop_move_1_backward", "loop_move_1_forward"];
    if (pressed) {
        engine.setValue(group, controls[pad - 4], 1);
    }
    self.sendPad(deck, note, pressed ? self.padColor(self.COLOR.YELLOW) : 0);
};

PioneerDDJ800.fxUnitPad = function(deck, unit, pad, shifted, pressed) {
    const self = PioneerDDJ800;
    const unitGroup = "[EffectRack1_EffectUnit" + unit + "]";
    const slotGroup = function(slot) {
        return "[EffectRack1_EffectUnit" + unit + "_Effect" + slot + "]";
    };
    const slot = pad % 4; // 0-2 = slot 1-3, 3 = all slots

    if (shifted) {
        if (pressed && slot < 3) {
            engine.setValue(slotGroup(slot + 1), pad < 4 ? "next_effect" : "prev_effect", 1);
        }
        return;
    }

    const slots = slot === 3 ? [1, 2, 3] : [slot + 1];
    if (pad < 4) {
        // momentary
        slots.forEach(function(s) {
            engine.setValue(slotGroup(s), "enabled", pressed ? 1 : 0);
        });
    } else if (pressed) {
        // latch
        const anyOff = slots.some(function(s) {
            return !engine.getValue(slotGroup(s), "enabled");
        });
        slots.forEach(function(s) {
            engine.setValue(slotGroup(s), "enabled", anyOff ? 1 : 0);
        });
    }

    const anyOn = [1, 2, 3].some(function(s) {
        return engine.getValue(slotGroup(s), "enabled") > 0;
    });
    engine.setValue(unitGroup, "group_" + self.deckGroup(deck) + "_enable", anyOn ? 1 : 0);
};

PioneerDDJ800.updateFxUnitPads = function(unit) {
    const self = PioneerDDJ800;
    const unitGroup = "[EffectRack1_EffectUnit" + unit + "]";
    const base = unit === 2 ? self.PAD_MODE.PADFX1 + 8 : self.PAD_MODE.PADFX2 + (unit === 3 ? 0 : 8);
    const color = self.padColor(unit === 2 ? self.COLOR.PURPLE : (unit === 3 ? self.COLOR.MAGENTA : self.COLOR.RED));
    const enabled = [1, 2, 3].map(function(s) {
        return engine.getValue("[EffectRack1_EffectUnit" + unit + "_Effect" + s + "]", "enabled") > 0;
    });
    self.DECKS.forEach(function(deck) {
        const routed = engine.getValue(unitGroup, "group_" + self.deckGroup(deck) + "_enable") > 0;
        for (let pad = 0; pad < 8; pad++) {
            const slot = pad % 4;
            const on = routed && (slot === 3 ? enabled.every(Boolean) : enabled[slot]);
            self.sendPad(deck, base + pad, on ? color : 0);
        }
    });
};

PioneerDDJ800.updateHotcuePad = function(deck, n) {
    const self = PioneerDDJ800;
    const group = self.deckGroup(deck);
    const note = self.PAD_MODE.HOTCUE + (n <= 8 ? n - 1 : 8 + n - 9);
    if (engine.getValue(group, "hotcue_" + n + "_status") > 0) {
        self.sendPad(deck, note, self.padColor(engine.getValue(group, "hotcue_" + n + "_color")));
    } else {
        self.sendPad(deck, note, 0);
    }
};

PioneerDDJ800.updateKeyboardPads = function(deck) {
    const self = PioneerDDJ800;
    const group = self.deckGroup(deck);
    const cue = self.keyboardCue[deck];
    const pitch = Math.round(engine.getValue(group, "pitch_adjust"));
    const cueColor = engine.getValue(group, "hotcue_" + cue + "_status") > 0
        ? self.padColor(engine.getValue(group, "hotcue_" + cue + "_color"))
        : self.padColor(self.COLOR.BLUE);
    for (let page = 0; page < 2; page++) {
        for (let pad = 0; pad < 8; pad++) {
            const on = self.KEYBOARD_OFFSETS[page][pad] === pitch;
            self.sendPad(deck, self.PAD_MODE.KEYBOARD + page * 8 + pad, on ? cueColor : 0);
        }
    }
};

PioneerDDJ800.updateKeyShiftPads = function(deck) {
    const self = PioneerDDJ800;
    const pitch = Math.round(engine.getValue(self.deckGroup(deck), "pitch_adjust"));
    for (let page = 0; page < 2; page++) {
        for (let pad = 0; pad < 8; pad++) {
            const offset = self.KEYSHIFT_OFFSETS[page][pad];
            const color = self.padColor(offset > 0 ? self.COLOR.YELLOW : self.COLOR.CYAN);
            self.sendPad(deck, self.PAD_MODE.KEYSHIFT + page * 8 + pad, offset === pitch ? color : 0);
        }
    }
};

PioneerDDJ800.updateSamplerPad = function(n) {
    const self = PioneerDDJ800;
    const samplerGroup = "[Sampler" + n + "]";
    const note = self.PAD_MODE.SAMPLER + (n <= 8 ? n - 1 : 8 + n - 9);
    let value = 0;
    if (engine.getValue(samplerGroup, "play")) {
        value = self.padColor(self.COLOR.GREEN);
    } else if (engine.getValue(samplerGroup, "track_loaded")) {
        value = self.padColor(self.COLOR.MAGENTA);
    }
    self.DECKS.forEach(function(deck) {
        self.sendPad(deck, note, value);
    });
};
