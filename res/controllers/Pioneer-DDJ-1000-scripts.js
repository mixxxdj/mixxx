// Pioneer DDJ-1000 mapping for Mixxx.
//
// Addresses come from AlphaTheta's "DDJ-1000 List of MIDI message version
// 1.00". Button behaviour follows the DDJ-1000 Operating Instructions and the
// functions rekordbox assigns in its own DDJ-1000 mapping table.
//
// Hardware notes:
//   * Mixxx opens the MIDI output only after init() returns, so the opening
//     state is sent from the first timer tick instead of from init().
//   * HEADPHONES LEVEL/MIX, MASTER LEVEL, BOOTH LEVEL, MASTER CUE and the MIC
//     section are analogue. The unit blends Main (outputs 1-2) with the cue
//     mix (outputs 3-4) itself.
//   * Deck controls arrive on MIDI channels 1-4 for decks 1-4; the unit
//     switches channel itself when DECK 1/3 or 2/4 is pressed.
//   * The unit sends LOOP 1/2X and 2X instead of LOOP IN/OUT once it is told a
//     loop is running (PioneerDDJ1000.unitNote.loopRunning).
//   * Every pad mode has its own pad notes, and the unit shows a mode's pad
//     colours by itself as soon as it switches to it, so the colours of all
//     modes are kept up to date, not only those of the mode on screen.
//   * Pad LEDs take a colour number on a hue wheel: 1 blue, 21 green,
//     29 yellow, 41 red, 61 purple; 64-126 are the same colours dim, 127 is
//     near-white and 0 dims the pad.
//
// Changes to Mixxx's own state: Mixxx's headphone mix (setting
// hardwareHeadphoneMix), the tempo range (setting tempoRange), effect unit 1's
// routing and mix (BEAT FX, see prepareBeatFx()) and the Quick Effect switches
// (setting colorFxNeedsButton) are put back in shutdown(), unless they were
// changed again meanwhile; see PioneerDDJ1000.override(). Memory cues are
// stored as hot cues 17-36.

/* global DDJ1000Jog */

// eslint-disable-next-line no-var
var PioneerDDJ1000 = {};

// ---------------------------------------------------------------------------
// Tuning
// ---------------------------------------------------------------------------

PioneerDDJ1000.config = {
    // Platter resolution: about 12900 ticks per revolution (measured by
    // ntamas94 on the hardware).
    jogTicksPerRevolution: 12900,
    vinylRpm: 33 + 1 / 3,
    scratchAlpha: 1 / 8,
    scratchBeta: 1 / 8 / 32,
    // PLAY on a playing deck brakes it to a stop in ~0.5 s.
    pauseBrake: true,
    pauseBrakeFactor: 60,
    // With the jog displays on, the lights are sent after the jog-display
    // unlock (the unit drops colours sent before it), or after this long.
    unlockWaitMs: 5000,
    // VINYL is switched on for every deck this long after the lights are up;
    // the unit's own VINYL reports are ignored until then.
    vinylSettleMs: 1500,
    // Outer ring on a playing deck: seconds the track shifts per full turn
    // (rekordbox: ~0.05). A paused deck follows the ring 1:1.
    bendSecondsPerRevolution: 0.05,
    // The ring speed is averaged over this long.
    bendWindowMs: 30,
    // The ring lets go of a paused deck this long after its last movement.
    ringReleaseMs: 100,
    // A released platter keeps driving the record while it turns faster than
    // this fraction of playing speed.
    freeSpinMinSpeed: 0.2,
    // A released platter's scratch that is still running this long after it
    // was handed back to playback is ended outright.
    handBackTimeoutMs: 1000,
    // A deck pinned to its cue point returns there this long after the jog
    // last moved.
    cueSnapMs: 300,
    // Seconds of track per revolution when searching with SHIFT + jog.
    searchSecondsPerRevolution: 20,
    // Seconds per revolution when moving a loop point with the jog.
    loopAdjustSecondsPerRevolution: 1,
    // SEARCH buttons held: speed doubles every second up to the maximum.
    searchStartRate: 2,
    searchMaxRate: 24,
    tempoRanges: [0.06, 0.10, 0.16, 1.00],
    doublePressMs: 400,
    slipReverseBeats: 8,
    // SLIP returns by switching slip_enabled off for this long and back on.
    // The engine reads it once per audio buffer, so keep it above one buffer.
    slipReturnMs: 50,
    // At most this many sampler banks of 8 pads. Only banks of samplers that
    // exist in Mixxx are used; the mapping never adds samplers.
    samplerBanks: 8,
    // The unit's BEAT FX ON/OFF reports are ignored this long after FX SELECT
    // moves or an effect name is sent: it flickers them.
    beatFxStateGlitchMs: 200,
    // Time for Mixxx to load a Beat FX chain preset before its BEAT value is set.
    beatFxPresetLoadMs: 150,
    // BEAT FX OFF on an echo or reverb lets it ring out this many beats
    // (at least beatFxTailMinMs) before effect unit 1 is switched off.
    beatFxTailBeats: 8,
    beatFxTailMinMs: 2000,
    // TAP: a pause this long starts a new count; the BPM is the average of
    // the last tapAverage intervals.
    tapResetMs: 2000,
    tapAverage: 4,
    displayIntervalMs: 20,
    blinkMs: 250,
    // At startup, ask the unit for its fader positions once the MIDI output
    // is up, and arm tempo soft-takeover once they have arrived.
    stateRequestMs: 300,
    rateTakeoverMs: 900,
};

// ---------------------------------------------------------------------------
// MIDI addresses
// ---------------------------------------------------------------------------

// Note status bytes. Control changes on the same MIDI channel are 0x20 higher.
PioneerDDJ1000.midiStatus = {
    deck: 0x90, // MIDI channels 1-4, one per deck
    beatFx: 0x94, // channel 5
    mixer: 0x96, // channel 7: SOUND COLOR FX, sampler, browser
    pads: 0x97, // channels 8-15: two per deck, the second one with SHIFT
    unit: 0x9F, // channel 16: states the mapping reports to the unit
};
PioneerDDJ1000.ccOffset = 0x20;

// Deck buttons. A SHIFT combination has a note (and LED) of its own.
PioneerDDJ1000.deckNote = {
    play: 0x0B, playShift: 0x47,
    cue: 0x0C, cueShift: 0x48,
    loopIn: 0x10, loopInShift: 0x4C,
    loopOut: 0x11, loopOutShift: 0x4D,
    beatLoop4: 0x14, beatLoop4Shift: 0x50,
    slipReverse: 0x15, reverse: 0x38, // REVERSE is SHIFT + SLIP REVERSE
    vinyl: 0x17, // SHIFT + SLIP
    masterTempo: 0x1A, tempoRange: 0x60, // TEMPO RANGE is SHIFT + MASTER TEMPO
    quantize: 0x35, monoSplit: 0x39, // mono split is SHIFT + QUANTIZE
    slip: 0x40,
    headphoneCue: 0x54,
    beatSync: 0x58, syncLeader: 0x5C, // sync leader is SHIFT + BEAT SYNC
    keySync: 0x65,
    crossfaderA: 0x16, crossfaderThru: 0x1D, crossfaderB: 0x18,
};

PioneerDDJ1000.deckCc = {
    levelMeter: 0x02,
};

// Channel 16 notes, one per deck: the first deck's note + deck - 1.
PioneerDDJ1000.unitNote = {
    loadAnimation: 0x00, // plays the jog ring's track load animation
    loopRunning: 0x04, // LOOP IN / OUT send LOOP 1/2X / 2X while it is on
    slipOn: 0x24,
    // After the jog-display unlock: jog screens leave the logo.
    deckView: 0x40,
    // PAD FX 1 right-hand pads (with and without SHIFT): light effect.
    padFxFlash: 0x2A,
    padFxFlashShift: 0x2B,
};

PioneerDDJ1000.beatFxNote = {
    beatDown: 0x4A, beatUp: 0x4B,
    auto: 0x66, tap: 0x6B, // SHIFT + BEAT < / >
    on: 0x47, // the MIDI spec's press note
    // The unit latches BEAT FX ON/OFF itself and reports the state here.
    state: 0x46,
    release: 0x43, // RELEASE FX is SHIFT + BEAT FX ON/OFF
    select: 0x20, // FX SELECT positions are 0x20-0x2D
    channel: 0x10, // CH SELECT CH1-CH4, MASTER, MIC, SAMPLER are 0x10-0x16
};

PioneerDDJ1000.mixerNote = {
    colorFx: 0x00, // DUB ECHO, PITCH, NOISE, FILTER are 0x00-0x03
    colorFxShift: 0x08, // the same with SHIFT
    samplerCue: 0x69,
    browseLoad: 0x46, // rotary press: load deck 1; decks 2-4 follow
};

// Jog dial display. Position bar, BPM, speed and cue marker are 14-bit
// control changes; the others are notes.
PioneerDDJ1000.display = {
    positionBar: 0x14, bpm: 0x15, speed: 0x16, cueMarker: 0x17,
    minutes: 0x42, seconds: 0x43, timeMode: 0x44, key: 0x49, keyShift: 0x4A,
    syncMaster: 0x59, syncOn: 0x5A, ring: 0x5B, info: 0x5D,
};

PioneerDDJ1000.modeButtons = [0x1B, 0x1E, 0x20, 0x22, 0x69, 0x6B, 0x6D, 0x6F];
PioneerDDJ1000.pagePrevNotes = [0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B];
PioneerDDJ1000.pageNextNotes = [0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33];

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

PioneerDDJ1000.color = {
    off: 0, blue: 1, azure: 9, cyan: 17, green: 21, lime: 25, yellow: 29,
    amber: 33, orange: 37, red: 41, rose: 45, pink: 53, magenta: 57,
    purple: 61, white: 127,
};

PioneerDDJ1000.mode = {
    hotCue: 0, padFx1: 1, beatJump: 2, sampler: 3,
    keyboard: 4, padFx2: 5, beatLoop: 6, keyShift: 7,
};

// Hot cues on the pads (two pages of 8).
PioneerDDJ1000.padHotCues = 16;

// BEAT JUMP has three pages, as in rekordbox: FINE 1/8 1/4 1/2, then
// 1 2 4 8, then 16 32 64 128 beats. Each size takes two pads, back then
// forward: pads 0-3 are the top row, 4-7 the bottom row. PAGE < / > steps
// through them.
PioneerDDJ1000.beatJumpFine = 1 / 32;
PioneerDDJ1000.beatJumpPages = [
    [PioneerDDJ1000.beatJumpFine, 1 / 8, 1 / 4, 1 / 2],
    [1, 2, 4, 8],
    [16, 32, 64, 128],
];
PioneerDDJ1000.beatJumpBeats = (deck, pad) =>
    PioneerDDJ1000.beatJumpPages[PioneerDDJ1000.deck[deck].jumpPage - 1][pad >> 1] * (pad & 1 ? 1 : -1);
// SHIFT + BEAT JUMP: BEAT LOOP's two pages, as in rekordbox.
PioneerDDJ1000.beatLoopBeats = [
    [1 / 64, 1 / 32, 1 / 16, 1 / 8, 1 / 4, 1 / 2, 1, 2],
    [4, 8, 16, 32, 64, 128, 256, 512],
];
PioneerDDJ1000.semitones = [
    [4, 5, 6, 7, 0, 1, 2, 3],
    [-4, -3, -2, -1, -8, -7, -6, -5],
];

// KEY SHIFT has rekordbox's five pages, stepped with PAGE < / > and starting
// on the second: +12 / +8..+11, then +4..+7 / 0..+3, -4..-1 / -8..-5,
// -12..-9, and KEY SYNC, SEMITONE UP, +7, +12 / KEY RESET, SEMITONE DOWN, -5,
// -12. A number is a key shift in semitones, null an unlit pad, a string a
// Mixxx control on the deck.
PioneerDDJ1000.keyShiftPages = [
    [12, null, null, null, 8, 9, 10, 11],
    [4, 5, 6, 7, 0, 1, 2, 3],
    [-4, -3, -2, -1, -8, -7, -6, -5],
    [-12, -11, -10, -9, null, null, null, null],
    ["sync_key", "pitch_up", 7, 12, "reset_key", "pitch_down", -5, -12],
];
PioneerDDJ1000.keyShiftPad = (deck, pad) =>
    PioneerDDJ1000.keyShiftPages[PioneerDDJ1000.deck[deck].keyPage][pad];

// The PAD FX chain presets, expected right after the 12 BEAT FX presets.
PioneerDDJ1000.padFxPresets = [
    "Sweep", "Flanger", "Echo 1/4", "Echo 1/2", "Echo 1", "Reverb",
    "Trans", "Crush", "Filter LFO", "MT Delay", "Dub Echo", "Space",
];
PioneerDDJ1000.padFxPresetFirst = 13;
// PAD FX presets play on this effect unit, which the mapping uses for
// nothing else.
PioneerDDJ1000.padFxUnit = 2;
// How long a release FX echo keeps ringing after its pad is let go.
PioneerDDJ1000.releaseEchoBeats = 8;

// What each PAD FX pad does, per mode and page:
//   {preset}      hold that PAD FX chain preset on this deck; params sets
//                 knobs of its first effect (parameterN: value); with
//                 release, the echo rings out after the pad is let go
//   {unit, slot}  hold one effect of an effect unit on this deck
//   {unit}        hold the whole effect unit on this deck
//   {roll}        loop roll of that many beats (slip); with reverse, played
//                 backwards (rekordbox's REV ROLL)
//   {brake}, {spinback}, {reverse}  deck tricks
// All of them act only while the pad is held; see padEffect().
PioneerDDJ1000.padFx = (function() {
    const sizes = [1 / 16, 1 / 8, 1 / 4, 1 / 2];
    // The tremolo's RATE (parameter2) is cycles per beat, at most 8, so
    // TRANS 1/16 plays as 1/8. The echo's TIME (parameter1) is in beats.
    const trans = (beats) => ({preset: "Trans", params: {parameter2: Math.min(8, 1 / beats)}});
    const mtDelay = (beats) => ({preset: "MT Delay", params: {parameter1: beats}});
    const withColor = (colour) => (entry) => Object.assign(entry, {color: colour});
    return {
        // rekordbox's PAD FX 1. Colours are the bright form; idle pads light
        // dim.
        [PioneerDDJ1000.mode.padFx1]: [
            [
                {roll: 1 / 2, color: 9}, {preset: "Sweep", color: 14},
                {preset: "Flanger", color: 14}, {brake: true, color: 1},
                {preset: "Echo 1/4", color: 5}, {preset: "Echo 1/2", color: 5},
                {preset: "Reverb", color: 22}, {preset: "Echo 1/2", release: true, color: 1},
            ],
            [
                withColor(9)(trans(1 / 2)), {preset: "Crush", color: 56},
                {preset: "Filter LFO", color: 14}, {spinback: true, color: 1},
                withColor(5)(mtDelay(1 / 8)), {preset: "Dub Echo", color: 5},
                {preset: "Space", color: 22}, {preset: "Echo 1", release: true, color: 1},
            ],
        ],
        // rekordbox's PAD FX 2: SLIP LOOP over REV ROLL, then TRANS over
        // MT DELAY, each 1/16 1/8 1/4 1/2 beat.
        [PioneerDDJ1000.mode.padFx2]: [
            sizes.map((b) => ({roll: b, color: 9}))
                .concat(sizes.map((b) => ({roll: b, reverse: true, color: 9}))),
            sizes.map((b) => withColor(9)(trans(b)))
                .concat(sizes.map((b) => withColor(5)(mtDelay(b)))),
        ],
    };
})();

// FX SELECT positions 0x20-0x2D. The two roll positions work on the deck's
// loops; every other position loads effect unit 1's chain preset N.
PioneerDDJ1000.beatFxPositions = [
    "LOW CUT ECHO", "ECHO", "MT DELAY", "SPIRAL", "REVERB", "TRANS", "ENIGMA JET",
    "FLANGER", "PHASER", "PITCH", "SLIP ROLL", "ROLL", "MOBIUS SAW", "MOBIUS TRI",
];

// The values BEAT < / > step through for each effect, as the unit shows them
// under the effect name, and the one each effect starts at.
PioneerDDJ1000.beatFxParams = (function() {
    const beats = ["1/16", "1/8", "1/4", "1/2", "3/4", "1", "2", "4", "8"];
    const toEight = {values: beats, start: "1"};
    const toSixteen = {values: beats.concat(["16"]), start: "1"};
    const toSixtyFour = {values: beats.concat(["16", "32", "64"]), start: "1"};
    const signed = {
        values: ["-64", "-32", "-16", "-8", "-4", "-2", "-1", "-1/2",
            "+1/2", "+1", "+2", "+4", "+8", "+16", "+32"],
        start: "+1",
    };
    return {
        "LOW CUT ECHO": toEight, "ECHO": toEight, "MT DELAY": toEight, "SPIRAL": toEight,
        "REVERB": {values: ["1%", "10%", "25%", "50%", "75%", "90%", "100%"], start: "50%"},
        "TRANS": toSixteen,
        "ENIGMA JET": signed,
        "FLANGER": toSixtyFour, "PHASER": toSixtyFour,
        "PITCH": {values: ["-50%", "-37%", "-25%", "0%", "25%", "50%", "100%"], start: "0%"},
        "SLIP ROLL": toEight, "ROLL": toEight,
        "MOBIUS SAW": signed, "MOBIUS TRI": signed,
    };
}());

// Memory cues (MEMORY / CUE/LOOP CALL) use hot cues 17-36; pads use 1-16.
PioneerDDJ1000.memoryFirst = 17;
PioneerDDJ1000.memoryLast = 36;
PioneerDDJ1000.memoryColor = 0xE8201E;

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

PioneerDDJ1000.decks = [1, 2, 3, 4];
PioneerDDJ1000.deck = {};
// Connections that show Mixxx's state; refreshAll() replays them.
PioneerDDJ1000.connections = [];
// Connections that react to a change (a track load, a pad colour); they are
// never replayed.
PioneerDDJ1000.listeners = [];
PioneerDDJ1000.timer = 0;
PioneerDDJ1000.lightTimer = 0;
PioneerDDJ1000.vinylTimer = 0;
// The unit's VINYL reports are ignored while this is set (startup).
PioneerDDJ1000.vinylSettling = true;
PioneerDDJ1000.opened = false;
PioneerDDJ1000.blink = false;
PioneerDDJ1000.blinkAt = 0;
// Pad modes still to draw after a full refresh, one per timer tick, so the
// unit never receives a burst of pad messages.
PioneerDDJ1000.padQueue = [];
// Set while a pad colour is worked out if that colour blinks.
PioneerDDJ1000.padBlinks = false;
PioneerDDJ1000.sent = {};
PioneerDDJ1000.highRes = {};
PioneerDDJ1000.overrides = {};
PioneerDDJ1000.samplersConnected = 0;

// The unit reports FX SELECT, CH SELECT and LEVEL/DEPTH only when they move,
// not at startup; see prepareBeatFx() for what BEAT FX ON does until then.
PioneerDDJ1000.beatFx = {
    // FX SELECT position, or null until it is first moved.
    position: null,
    // BEAT < / > value per FX SELECT position, as an index into its
    // beatFxParams list; unset positions start at the list's default.
    paramIndex: {},
    // CH SELECT position, or null until it is first moved.
    target: null,
    // Whether LEVEL/DEPTH has been moved yet.
    levelMoved: false,
    on: false,
    rolling: [],
    rollSlip: false,
    // What the FX screen was last sent (name, beat text, BPM x 100); null
    // fields are resent.
    screen: {name: null, beat: null, bpm: null},
    // FX screen SysEx waiting to go out, one per tick (see updateFxScreen).
    screenQueue: [],
    // BEAT FX ON/OFF reports (0x46) are ignored until then (Date.now() ms),
    // see beatFxState(); resyncState sends ours back once that is over.
    ignoreStateUntil: 0,
    resyncState: false,
    // SHIFT + BEAT >: tapped BPM (null: follow the deck), the tap times, and
    // the deck BPM the effect was last scaled for.
    tapBpm: null,
    taps: [],
    tapDeckBpm: null,
};

PioneerDDJ1000.colorFx = 0;
PioneerDDJ1000.heldUnits = {};

PioneerDDJ1000.newDeckState = function() {
    return {
        vinyl: true,
        touched: false,
        freeSpin: false,
        handedBack: false,
        handedBackAt: 0,
        // After CUE the paused deck is pinned to the cue point: a jog moved
        // by accident snaps back once it stops (cueJogAt = last jog tick).
        cuePinned: false,
        cueJogAt: 0,
        spinTicks: [],
        bendTicks: [], // ring movement in the last bendWindowMs
        bendAt: 0,
        bending: false,
        ringScrub: false, // the ring is moving the paused deck
        mode: PioneerDDJ1000.mode.hotCue,
        page: [1, 1, 1, 1, 1, 1, 1, 1],
        jumpPage: 2, // BEAT JUMP page, 1-3; starts on 1 2 4 8
        keyPage: 1, // KEY SHIFT page, index into keyShiftPages; starts on 0..+7
        samplerBank: 0,
        keyboardCue: 1,
        pressed: {},
        // Pads whose colour blinks, by pad note: [mode, page, pad].
        blinking: {},
        loopAdjust: null,
        shift: false,
        loopInPending: false,
        search: null,
        searchHeld: false,
        keySync: false,
        reverseTimer: 0,
        // SLIP as set with the button; slip_enabled also changes for loop
        // rolls, PAD FX and slip returns.
        slipMode: false,
        slipReturnTimer: 0,
        gridMode: null,
        gridRemainder: 0,
        // The deck's play state from before a PAD FX brake or backspin, put
        // back when the last of those pads is released.
        trickRestore: null,
        // The brake / backspin pads held, oldest first (true for backspin).
        // The newest one is the trick running.
        heldTricks: [],
        lastLoad: 0,
        loadTimer: 0,
    };
};

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

PioneerDDJ1000.group = (deck) => `[Channel${deck}]`;

PioneerDDJ1000.deckFromGroup = (group) => script.deckFromGroup(group);

PioneerDDJ1000.deckStatus = (deck) => PioneerDDJ1000.midiStatus.deck + deck - 1;

PioneerDDJ1000.deckCcStatus = (deck) => PioneerDDJ1000.deckStatus(deck) + PioneerDDJ1000.ccOffset;

PioneerDDJ1000.padStatus = (deck, shifted) =>
    PioneerDDJ1000.midiStatus.pads + (deck - 1) * 2 + (shifted ? 1 : 0);

PioneerDDJ1000.clamp = (value, low, high) => Math.max(low, Math.min(high, value));

PioneerDDJ1000.setting = function(name, fallback) {
    const value = engine.getSetting(name);
    return value === undefined ? fallback : value;
};

// Change a Mixxx control the user did not touch, remembering how it was.
// restoreOverrides() puts it back unless it was changed again meanwhile.
PioneerDDJ1000.override = function(group, key, value) {
    const id = `${group},${key}`;
    if (!(id in PioneerDDJ1000.overrides)) {
        PioneerDDJ1000.overrides[id] = {group: group, key: key, original: engine.getValue(group, key)};
    }
    PioneerDDJ1000.overrides[id].value = value;
    engine.setValue(group, key, value);
};

PioneerDDJ1000.restoreOverrides = function() {
    Object.keys(PioneerDDJ1000.overrides).forEach((id) => {
        const changed = PioneerDDJ1000.overrides[id];
        if (engine.getValue(changed.group, changed.key) === changed.value) {
            engine.setValue(changed.group, changed.key, changed.original);
        }
    });
    PioneerDDJ1000.overrides = {};
};

// Send a MIDI message unless the same value was the last one sent there.
PioneerDDJ1000.send = function(status, data1, data2, force) {
    const key = `${status}:${data1}`;
    const value = data2 & 0x7F;
    if (!force && PioneerDDJ1000.sent[key] === value) {
        return;
    }
    PioneerDDJ1000.sent[key] = value;
    if (PioneerDDJ1000.opened) {
        midi.sendShortMsg(status, data1, value);
    }
};

PioneerDDJ1000.led = function(status, data1, on) {
    PioneerDDJ1000.send(status, data1, on ? 0x7F : 0x00);
};

PioneerDDJ1000.deckLed = function(deck, note, on) {
    PioneerDDJ1000.led(PioneerDDJ1000.deckStatus(deck), note, on);
};

// Report a deck's state to the unit (see PioneerDDJ1000.unitNote).
PioneerDDJ1000.sendUnit = function(note, deck, on, force) {
    PioneerDDJ1000.send(PioneerDDJ1000.midiStatus.unit, note + deck - 1, on ? 0x7F : 0x00, force);
};

PioneerDDJ1000.send14 = function(status, msb, value) {
    const rounded = Math.round(value) & 0x3FFF;
    const key = `${status}:14:${msb}`;
    if (PioneerDDJ1000.sent[key] === rounded) {
        return;
    }
    PioneerDDJ1000.sent[key] = rounded;
    if (PioneerDDJ1000.opened) {
        midi.sendShortMsg(status, msb, rounded >> 7);
        midi.sendShortMsg(status, msb + 0x20, rounded & 0x7F);
    }
};

// 14-bit knobs arrive as MSB then LSB. Returns 0..1 when the LSB completes the
// pair, and undefined for the MSB: combined with the previous LSB it would
// make the value jump until the new LSB arrives.
PioneerDDJ1000.readHighRes = function(status, control, value) {
    const isLsb = control >= 0x20 && control < 0x40;
    const key = `${status}:${isLsb ? control - 0x20 : control}`;
    const pair = PioneerDDJ1000.highRes[key] || (PioneerDDJ1000.highRes[key] = {msb: 0});
    if (!isLsb) {
        pair.msb = value;
        return undefined;
    }
    return ((pair.msb << 7) | value) / 0x3FFF;
};

// Jog and outer ring count from 0x40; the browse encoder counts from 0.
PioneerDDJ1000.jogDelta = (value) => value - 0x40;
PioneerDDJ1000.encoderDelta = (value) => (value > 0x40 ? value - 0x80 : value);

PioneerDDJ1000.connect = function(group, key, callback) {
    const connection = engine.makeConnection(group, key, callback);
    if (connection) {
        PioneerDDJ1000.connections.push(connection);
    }
    return connection;
};

PioneerDDJ1000.listen = function(group, key, callback) {
    const connection = engine.makeConnection(group, key, callback);
    if (connection) {
        PioneerDDJ1000.listeners.push(connection);
    }
    return connection;
};

PioneerDDJ1000.toggle = function(group, key) {
    engine.setValue(group, key, engine.getValue(group, key) ? 0 : 1);
};

// Engine sample positions are interleaved stereo: two samples per frame.
PioneerDDJ1000.samplesPerSecond = (group) => (engine.getValue(group, "track_samplerate") || 44100) * 2;

PioneerDDJ1000.playSamples = (group) =>
    engine.getValue(group, "playposition") * engine.getValue(group, "track_samples");

PioneerDDJ1000.seekSamples = function(group, samples) {
    const total = engine.getValue(group, "track_samples");
    if (total > 0) {
        engine.setValue(group, "playposition", PioneerDDJ1000.clamp(samples / total, 0, 1));
    }
};

PioneerDDJ1000.numSamplers = () => engine.getValue("[App]", "num_samplers");

PioneerDDJ1000.numberedGroups = function(count, name) {
    const groups = [];
    for (let i = 1; i <= count; i++) {
        groups.push(name(i));
    }
    return groups;
};

PioneerDDJ1000.samplerGroups = () =>
    PioneerDDJ1000.numberedGroups(PioneerDDJ1000.numSamplers(), (i) => `[Sampler${i}]`);

PioneerDDJ1000.microphoneGroups = () =>
    PioneerDDJ1000.numberedGroups(engine.getValue("[App]", "num_microphones"),
        (i) => (i === 1 ? "[Microphone]" : `[Microphone${i}]`));

// Every group an effect unit can be routed to.
PioneerDDJ1000.routingGroups = () =>
    PioneerDDJ1000.decks.map(PioneerDDJ1000.group)
        .concat(["[Master]", "[Headphone]"])
        .concat(PioneerDDJ1000.samplerGroups())
        .concat(PioneerDDJ1000.microphoneGroups())
        .concat(PioneerDDJ1000.numberedGroups(engine.getValue("[App]", "num_auxiliaries"),
            (i) => `[Auxiliary${i}]`))
        .concat(PioneerDDJ1000.numberedGroups(engine.getValue("[App]", "num_preview_decks"),
            (i) => `[PreviewDeck${i}]`));

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

// The unit shows only the ranges in config.tempoRanges, so Mixxx's default
// of 8 % reads as 10. Returns the range the jog screen shows for a Mixxx range.
// Above 16 % it shows WIDE; those are kept, as 100 % would be far more.
PioneerDDJ1000.shownTempoRange = function(range) {
    const shown = PioneerDDJ1000.config.tempoRanges.find((candidate) => range <= candidate + 0.001);
    return shown === undefined || shown >= 1 ? range : shown;
};

PioneerDDJ1000.init = function() {
    const tempoRange = PioneerDDJ1000.setting("tempoRange", "preferences");

    PioneerDDJ1000.decks.forEach((deck) => {
        const group = PioneerDDJ1000.group(deck);
        PioneerDDJ1000.deck[deck] = PioneerDDJ1000.newDeckState();
        const range = tempoRange === "preferences" ?
            PioneerDDJ1000.shownTempoRange(engine.getValue(group, "rateRange")) : Number(tempoRange) / 100;
        if (Math.abs(engine.getValue(group, "rateRange") - range) > 0.001) {
            PioneerDDJ1000.override(group, "rateRange", range);
        }
        PioneerDDJ1000.connectDeck(deck);
    });
    // SHIFT + BEAT SYNC writes the master; show it when it changes.
    PioneerDDJ1000.connect(PioneerDDJ1000.masterGroup, "master_deck", () => PioneerDDJ1000.updateMaster());

    if (PioneerDDJ1000.setting("hardwareHeadphoneMix", true)) {
        // The HEADPHONES MIX knob blends cue and main in hardware, so Mixxx
        // sends the cue mix alone to outputs 3-4.
        PioneerDDJ1000.override("[Master]", "headMix", -1);
    }

    // Mixxx starts effect unit 1 switched on and routed to deck 1, so the
    // last-used chain plays at launch with BEAT FX ON dark. Start it off, as
    // the unit's ON/OFF state does.
    PioneerDDJ1000.override(PioneerDDJ1000.beatFxUnit, "enabled", 0);

    PioneerDDJ1000.connectGlobal();
    PioneerDDJ1000.applyColorFx();
    PioneerDDJ1000.timer = engine.beginTimer(PioneerDDJ1000.config.displayIntervalMs, PioneerDDJ1000.tick);
    // The jog-display handshake runs only with the jogDisplays setting on,
    // which goes together with the HID mapping.
    PioneerDDJ1000.jog.enabled = PioneerDDJ1000.setting("jogDisplays", false);
    PioneerDDJ1000.jogStart();

    // Ask for the fader positions, then arm tempo soft-takeover; armed
    // earlier it would ignore the reported tempo.
    PioneerDDJ1000.syncRequestTimer = engine.beginTimer(
        PioneerDDJ1000.config.stateRequestMs, PioneerDDJ1000.requestControlPositions, true);
    PioneerDDJ1000.rateTakeoverTimer = engine.beginTimer(
        PioneerDDJ1000.config.rateTakeoverMs, PioneerDDJ1000.armRateSoftTakeover, true);
};

PioneerDDJ1000.requestControlPositions = function() {
    PioneerDDJ1000.syncRequestTimer = 0;
    PioneerDDJ1000.jogSend(DDJ1000Jog.buildRequestState());
};

PioneerDDJ1000.armRateSoftTakeover = function() {
    PioneerDDJ1000.rateTakeoverTimer = 0;
    PioneerDDJ1000.decks.forEach((deck) => {
        engine.softTakeover(PioneerDDJ1000.group(deck), "rate", true);
    });
};

PioneerDDJ1000.shutdown = function() {
    PioneerDDJ1000.jogStop();
    [PioneerDDJ1000.timer, PioneerDDJ1000.syncRequestTimer, PioneerDDJ1000.rateTakeoverTimer,
        PioneerDDJ1000.lightTimer, PioneerDDJ1000.vinylTimer].filter((id) => id).forEach((id) => engine.stopTimer(id));
    PioneerDDJ1000.timer = 0;
    PioneerDDJ1000.lightTimer = 0;
    PioneerDDJ1000.vinylTimer = 0;
    PioneerDDJ1000.syncRequestTimer = 0;
    PioneerDDJ1000.rateTakeoverTimer = 0;
    PioneerDDJ1000.decks.forEach((deck) => {
        const state = PioneerDDJ1000.deck[deck];
        // No state if shutdown runs without init.
        if (state) {
            PioneerDDJ1000.stopBend(deck);
            [state.loadTimer, state.reverseTimer, state.slipReturnTimer].filter((id) => id).forEach((id) => engine.stopTimer(id));
        }
        PioneerDDJ1000.setJogHeld(deck, false);
    });
    Object.keys(PioneerDDJ1000.heldUnits).forEach((unit) => PioneerDDJ1000.releaseUnit(unit));
    PioneerDDJ1000.endBeatFxTail();
    PioneerDDJ1000.connections.concat(PioneerDDJ1000.listeners).forEach((connection) => connection.disconnect());
    PioneerDDJ1000.connections = [];
    PioneerDDJ1000.listeners = [];
    PioneerDDJ1000.restoreOverrides();
    if (!PioneerDDJ1000.opened) {
        return;
    }
    Object.keys(PioneerDDJ1000.sent).forEach((key) => {
        const parts = key.split(":").map(Number);
        if (parts.length === 2 && (parts[0] & 0xF0) === 0x90) {
            midi.sendShortMsg(parts[0], parts[1], 0x00);
        }
    });
    PioneerDDJ1000.decks.forEach((deck) => {
        midi.sendShortMsg(PioneerDDJ1000.deckStatus(deck), PioneerDDJ1000.display.info, 0x7F);
        midi.sendShortMsg(PioneerDDJ1000.deckStatus(deck), PioneerDDJ1000.display.ring, 0x00);
    });
};

// ---------------------------------------------------------------------------
// Jog-display unlock
// ---------------------------------------------------------------------------
// The HID mapping can draw the jog screens only once a SysEx handshake has
// put the unit in performance mode: arming (50 01 until 0x11) ->
// challenging (0x12, wait for 0x13) -> responded (0x14, wait for 0x15) ->
// unlocked. The arm poll goes on as a keepalive.

PioneerDDJ1000.jog = {
    enabled: false,
    state: "idle",
    hc: null,
    armTimer: 0,
    unlocked: false,
    armPeriodMs: 200,
    retryMs: 800,       // re-challenge when 0x13 / 0x15 does not come
    stateSince: 0,
    lastReplyMs: 0,
};

PioneerDDJ1000.jogSetState = function(state) {
    PioneerDDJ1000.jog.state = state;
    PioneerDDJ1000.jog.stateSince = Date.now();
};

PioneerDDJ1000.jogSend = function(sysexArray) {
    midi.sendSysexMsg(sysexArray, sysexArray.length);
};

PioneerDDJ1000.jogRandomChallenge = function() {
    const hc = [];
    let allZero = true, allFf = true;
    for (let i = 0; i < 8; i++) {
        const b = Math.floor(Math.random() * 256) & 0xFF;
        hc.push(b);
        allZero = allZero && b === 0;
        allFf = allFf && b === 0xFF;
    }
    if (allZero || allFf) {
        hc[0] ^= 0x5A; // never all-00 / all-FF
    }
    return hc;
};

PioneerDDJ1000.jogStart = function() {
    if (!PioneerDDJ1000.jog.enabled || typeof DDJ1000Jog === "undefined") {
        return;
    }
    PioneerDDJ1000.jog.unlocked = false;
    PioneerDDJ1000.jogSetState("arming");
    PioneerDDJ1000.jog.armTimer = engine.beginTimer(PioneerDDJ1000.jog.armPeriodMs, () => {
        const jog = PioneerDDJ1000.jog;
        PioneerDDJ1000.jogSend(DDJ1000Jog.buildArm());
        const waited = Date.now() - jog.stateSince;
        if (jog.state === "ready") {
            jog.hc = PioneerDDJ1000.jogRandomChallenge();
            PioneerDDJ1000.jogSend(DDJ1000Jog.buildMsg12(jog.hc));
            PioneerDDJ1000.jogSetState("challenging");
        } else if ((jog.state === "challenging" || jog.state === "responded") &&
                   waited > jog.retryMs) {
            PioneerDDJ1000.jogSetState("ready");
        }
    });
};

PioneerDDJ1000.jogStop = function() {
    if (PioneerDDJ1000.jog.armTimer) {
        engine.stopTimer(PioneerDDJ1000.jog.armTimer);
        PioneerDDJ1000.jog.armTimer = 0;
    }
    PioneerDDJ1000.jog.state = "idle";
    PioneerDDJ1000.jog.unlocked = false;
};

// Handshake replies (SysEx 0x11, 0x13, 0x15).
PioneerDDJ1000.incomingData = function(data) {
    if (typeof DDJ1000Jog === "undefined") {
        return;
    }
    const bytes = (data instanceof ArrayBuffer) ? new Uint8Array(data) : data;
    if (!bytes || bytes.length < 12 || bytes[0] !== 0xF0) {
        return;
    }
    const type = DDJ1000Jog.msgType(bytes);
    if (type === null) {
        return;
    }
    PioneerDDJ1000.jog.lastReplyMs = Date.now();
    if (type === 0x11) {
        // Ready: also after an unlock, when the unit has fallen back.
        if (PioneerDDJ1000.jog.state === "arming" || PioneerDDJ1000.jog.unlocked) {
            PioneerDDJ1000.jog.unlocked = false;
            PioneerDDJ1000.jogSetState("ready");
        }
    } else if (type === 0x13) {
        const reply = DDJ1000Jog.parse13(bytes);
        if (!reply || reply.r === null) {
            return;
        }
        const match = (DDJ1000Jog.predictUnitAnswer(PioneerDDJ1000.jog.hc, reply.r) >>> 0) ===
            (reply.unitAnswer >>> 0);
        if (!match) {
            engine.log("DDJ-1000 jog: 0x13 answer mismatch (firmware change?)");
        }
        PioneerDDJ1000.jogSend(DDJ1000Jog.buildMsg14(reply.r));
        PioneerDDJ1000.jogSetState("responded");
    } else if (type === 0x15) {
        if (!PioneerDDJ1000.jog.unlocked) {
            PioneerDDJ1000.jog.unlocked = true;
            PioneerDDJ1000.jogSetState("unlocked");
            engine.log("DDJ-1000 jog: performance mode unlocked");
            midi.sendShortMsg(PioneerDDJ1000.midiStatus.unit, PioneerDDJ1000.unitNote.deckView, 0x7F);
            // Resend the FX screen and the lights.
            PioneerDDJ1000.beatFx.screen = {name: null, beat: null, bpm: null};
            PioneerDDJ1000.beatFx.screenQueue = [];
            if (PioneerDDJ1000.lightTimer) {
                engine.stopTimer(PioneerDDJ1000.lightTimer);
                PioneerDDJ1000.lightTimer = 0;
            }
            if (PioneerDDJ1000.opened) {
                PioneerDDJ1000.refreshAll();
                PioneerDDJ1000.settleVinyl();
            }
        }
    }
};

PioneerDDJ1000.open = function() {
    PioneerDDJ1000.opened = true;
    PioneerDDJ1000.decks.forEach((deck) => {
        midi.sendShortMsg(PioneerDDJ1000.deckStatus(deck), PioneerDDJ1000.display.info, 0x00);
        midi.sendShortMsg(PioneerDDJ1000.deckStatus(deck), PioneerDDJ1000.display.ring, 0x01);
    });
    // With the jog displays on, the lights wait for the jog-display unlock
    // (incomingData), unless it has not come after unlockWaitMs.
    if (PioneerDDJ1000.jog.enabled && !PioneerDDJ1000.jog.unlocked) {
        PioneerDDJ1000.lightTimer = engine.beginTimer(PioneerDDJ1000.config.unlockWaitMs, () => {
            PioneerDDJ1000.lightTimer = 0;
            PioneerDDJ1000.refreshAll();
            PioneerDDJ1000.settleVinyl();
        }, true);
    } else {
        PioneerDDJ1000.refreshAll();
        PioneerDDJ1000.settleVinyl();
    }
};

// Startup: switch VINYL on for every deck (the unit takes the light as its
// state), then follow the unit's reports.
PioneerDDJ1000.settleVinyl = function() {
    if (!PioneerDDJ1000.vinylSettling || PioneerDDJ1000.vinylTimer) {
        return;
    }
    PioneerDDJ1000.vinylTimer = engine.beginTimer(PioneerDDJ1000.config.vinylSettleMs, () => {
        PioneerDDJ1000.vinylTimer = 0;
        PioneerDDJ1000.vinylSettling = false;
        PioneerDDJ1000.decks.forEach((deck) => {
            PioneerDDJ1000.deck[deck].vinyl = true;
            PioneerDDJ1000.send(PioneerDDJ1000.deckStatus(deck), PioneerDDJ1000.deckNote.vinyl, 0x7F, true);
        });
    }, true);
};

// Forget what was sent and light everything again (also after a deck switch).
// Only redraws: the track load reaction (KEY SYNC reset, jog ring animation)
// is a listener and is not replayed.
PioneerDDJ1000.refreshAll = function() {
    PioneerDDJ1000.sent = {};
    PioneerDDJ1000.connections.forEach((connection) => connection.trigger());
    PioneerDDJ1000.decks.forEach((deck) => {
        const state = PioneerDDJ1000.deck[deck];
        PioneerDDJ1000.updateModeLeds(deck);
        PioneerDDJ1000.updateLoopLeds(deck);
        PioneerDDJ1000.deckLed(deck, PioneerDDJ1000.deckNote.vinyl, state.vinyl);
        PioneerDDJ1000.deckLed(deck, PioneerDDJ1000.deckNote.keySync, state.keySync);
        PioneerDDJ1000.updateClock(deck);
    });
    PioneerDDJ1000.led(PioneerDDJ1000.midiStatus.beatFx, PioneerDDJ1000.beatFxNote.state, PioneerDDJ1000.beatFx.on);
    PioneerDDJ1000.updateColorFxLeds();
    PioneerDDJ1000.queueAllPads();
};

PioneerDDJ1000.tick = function() {
    if (!PioneerDDJ1000.opened) {
        PioneerDDJ1000.open();
    }
    const now = Date.now();
    if (now - PioneerDDJ1000.blinkAt >= PioneerDDJ1000.config.blinkMs) {
        PioneerDDJ1000.blink = !PioneerDDJ1000.blink;
        PioneerDDJ1000.blinkAt = now;
        PioneerDDJ1000.decks.forEach((deck) => {
            PioneerDDJ1000.updateLoopLeds(deck);
            PioneerDDJ1000.updateSlipLed(deck);
            PioneerDDJ1000.renderBlinkingPads(deck);
        });
    }
    const queued = PioneerDDJ1000.padQueue.shift();
    if (queued) {
        PioneerDDJ1000.renderMode(queued[0], queued[1]);
    }
    PioneerDDJ1000.decks.forEach((deck) => {
        PioneerDDJ1000.watchFreeSpin(deck, now);
        PioneerDDJ1000.updateBend(deck, now);
        PioneerDDJ1000.watchCuePin(deck, now);
        PioneerDDJ1000.updateSearch(deck, now);
        PioneerDDJ1000.updateClock(deck);
    });
    PioneerDDJ1000.updateFxScreen();
};

// ---------------------------------------------------------------------------
// LEDs driven by Mixxx controls
// ---------------------------------------------------------------------------

PioneerDDJ1000.connectDeck = function(deck) {
    const group = PioneerDDJ1000.group(deck);
    const n = PioneerDDJ1000.deckNote;
    const light = function(key, notes, isOn) {
        PioneerDDJ1000.connect(group, key, (value) => {
            notes.forEach((note) => PioneerDDJ1000.deckLed(deck, note, isOn ? isOn(value) : value > 0));
        });
    };

    // PLAY: drawn here rather than from play_indicator (see updatePlayLed).
    ["play", "track_loaded"].forEach((key) => {
        PioneerDDJ1000.connect(group, key, () => PioneerDDJ1000.updatePlayLed(deck));
    });
    PioneerDDJ1000.connect("[App]", "indicator_500ms", () => PioneerDDJ1000.updatePlayLed(deck));
    light("cue_indicator", [n.cue, n.cueShift]);
    light("sync_enabled", [n.beatSync]);
    // The master deck's BEAT SYNC is lit under SHIFT.
    ["play", "track_loaded"].forEach((key) => {
        PioneerDDJ1000.connect(group, key, () => PioneerDDJ1000.updateMaster());
    });
    light("keylock", [n.masterTempo, n.tempoRange]);
    light("quantize", [n.quantize]);
    // SLIP stays lit while slip_enabled is briefly off for a return.
    const slipOn = (value) => value > 0 || PioneerDDJ1000.deck[deck].slipMode;
    ["slip_enabled", "reverseroll"].forEach((key) => {
        PioneerDDJ1000.connect(group, key, () => PioneerDDJ1000.updateSlipLed(deck));
    });
    light("reverse", [n.reverse]);
    light("reverseroll", [n.slipReverse]);
    light("pfl", [n.headphoneCue]);

    // Moving a loop end needs a playing loop: stop when either ends.
    ["play", "loop_enabled"].forEach((key) => {
        PioneerDDJ1000.listen(group, key, (value) => {
            if (!value && PioneerDDJ1000.deck[deck].loopAdjust) {
                PioneerDDJ1000.setLoopAdjust(deck, null);
            }
        });
    });
    PioneerDDJ1000.connect(group, "loop_enabled", (value) => {
        if (value > 0) {
            PioneerDDJ1000.deck[deck].loopInPending = false;
        }
        PioneerDDJ1000.sendUnit(PioneerDDJ1000.unitNote.loopRunning, deck, value > 0);
        PioneerDDJ1000.updateLoopLeds(deck);
    });
    PioneerDDJ1000.connect(group, "slip_enabled", (value) => {
        PioneerDDJ1000.sendUnit(PioneerDDJ1000.unitNote.slipOn, deck, slipOn(value));
    });
    // With SLIP on, leaving a loop or REVERSE returns to where the track would
    // have been, as on rekordbox.
    PioneerDDJ1000.listen(group, "loop_enabled", (value) => {
        if (!value) {
            PioneerDDJ1000.slipReturn(deck);
        }
    });
    PioneerDDJ1000.listen(group, "reverse", (value) => {
        if (!value) {
            PioneerDDJ1000.slipReturn(deck);
        }
    });
    // A loop roll ends by switching slip off, also when SLIP was on before
    // it, and loading a track does too: switch it on again.
    PioneerDDJ1000.listen(group, "slip_enabled", (value) => {
        if (!value) {
            PioneerDDJ1000.slipResume(deck);
        }
    });
    PioneerDDJ1000.connect(group, "playposition", (value) => {
        PioneerDDJ1000.deck[deck].position = {value: value, at: Date.now()};
    });
    PioneerDDJ1000.connect(group, "vu_meter", (value) => {
        PioneerDDJ1000.send(PioneerDDJ1000.deckCcStatus(deck), PioneerDDJ1000.deckCc.levelMeter, Math.round(value * 127));
    });
    ["track_loaded", "track_samplerate", "cue_point", "bpm", "rate_ratio", "key", "pitch", "sync_mode", "sync_enabled"]
        .forEach((key) => PioneerDDJ1000.connect(group, key, () => PioneerDDJ1000.updateDisplayInfo(deck)));

    // Mixxx sets track_loaded on every load, also when one track replaces
    // another. A listener, so a redraw does not count as a load.
    PioneerDDJ1000.listen(group, "track_loaded", (value) => {
        PioneerDDJ1000.deck[deck].loopInPending = false;
        PioneerDDJ1000.deck[deck].cuePinned = false;
        PioneerDDJ1000.updateLoopLeds(deck);
        PioneerDDJ1000.onLoad(deck, value > 0);
    });
    PioneerDDJ1000.connectPads(deck);
};

// Pad colours are redrawn when the Mixxx controls they show change.
PioneerDDJ1000.connectPads = function(deck) {
    const group = PioneerDDJ1000.group(deck);
    const m = PioneerDDJ1000.mode;
    for (let number = 1; number <= PioneerDDJ1000.padHotCues; number++) {
        const page = number > 8 ? 2 : 1;
        const pad = (number - 1) % 8;
        ["status", "color", "type"].forEach((property) => {
            PioneerDDJ1000.listen(group, `hotcue_${number}_${property}`, () => {
                PioneerDDJ1000.renderPad(deck, m.hotCue, page, pad);
            });
        });
    }
    PioneerDDJ1000.listen(group, "pitch_adjust", () => {
        PioneerDDJ1000.renderMode(deck, m.keyboard);
        PioneerDDJ1000.renderMode(deck, m.keyShift);
    });
    ["loop_enabled", "beatloop_size"].forEach((key) => {
        PioneerDDJ1000.listen(group, key, () => PioneerDDJ1000.renderMode(deck, m.beatLoop));
    });
};

PioneerDDJ1000.connectGlobal = function() {
    PioneerDDJ1000.connect("[Master]", "headSplit", (value) => {
        PioneerDDJ1000.decks.forEach((deck) => PioneerDDJ1000.deckLed(deck, PioneerDDJ1000.deckNote.monoSplit, value > 0));
    });
    PioneerDDJ1000.connect(PioneerDDJ1000.beatFxUnit, "enabled", () => {
        PioneerDDJ1000.led(PioneerDDJ1000.midiStatus.beatFx, PioneerDDJ1000.beatFxNote.state, PioneerDDJ1000.beatFx.on);
    });
    // Samplers can be added later (by the skin); connect those too.
    PioneerDDJ1000.listen("[App]", "num_samplers", PioneerDDJ1000.connectSamplers);
    PioneerDDJ1000.connectSamplers();
};

// Connect the samplers added since the last call.
PioneerDDJ1000.connectSamplers = function() {
    const count = PioneerDDJ1000.numSamplers();
    if (count <= PioneerDDJ1000.samplersConnected) {
        return;
    }
    for (let i = PioneerDDJ1000.samplersConnected + 1; i <= count; i++) {
        const group = `[Sampler${i}]`;
        PioneerDDJ1000.connect(group, "pfl", PioneerDDJ1000.updateSamplerCueLed);
        PioneerDDJ1000.listen(group, "track_loaded", () => PioneerDDJ1000.renderSamplerPad(i));
        PioneerDDJ1000.listen(group, "play", () => PioneerDDJ1000.renderSamplerPad(i));
        PioneerDDJ1000.listen(group, "track_color", () => PioneerDDJ1000.renderSamplerPad(i));
    }
    PioneerDDJ1000.samplersConnected = count;
    PioneerDDJ1000.decks.forEach((deck) => PioneerDDJ1000.renderMode(deck, PioneerDDJ1000.mode.sampler));
};

PioneerDDJ1000.updateSamplerCueLed = function() {
    const cued = PioneerDDJ1000.samplerGroups().some((group) => engine.getValue(group, "pfl") > 0);
    PioneerDDJ1000.led(PioneerDDJ1000.midiStatus.mixer, PioneerDDJ1000.mixerNote.samplerCue, cued);
};

PioneerDDJ1000.onLoad = function(deck, loaded) {
    const state = PioneerDDJ1000.deck[deck];
    state.keySync = false;
    PioneerDDJ1000.deckLed(deck, PioneerDDJ1000.deckNote.keySync, false);
    if (!loaded || !PioneerDDJ1000.opened) {
        return;
    }
    PioneerDDJ1000.sendUnit(PioneerDDJ1000.unitNote.loadAnimation, deck, true, true);
    if (state.loadTimer) {
        engine.stopTimer(state.loadTimer);
    }
    state.loadTimer = engine.beginTimer(1000, () => {
        state.loadTimer = 0;
        PioneerDDJ1000.sendUnit(PioneerDDJ1000.unitNote.loadAnimation, deck, false, true);
    }, true);
};

// ---------------------------------------------------------------------------
// Jog dial display
// ---------------------------------------------------------------------------

PioneerDDJ1000.secondsPerRevolution = () => 60 / PioneerDDJ1000.config.vinylRpm;

PioneerDDJ1000.keyCode = (key) => DDJ1000Jog.keyCode(key);

// Angle of a platter spinning at 33 1/3 after the given number of seconds.
PioneerDDJ1000.platterAngle = function(seconds) {
    const turns = seconds / PioneerDDJ1000.secondsPerRevolution();
    return Math.floor((turns - Math.floor(turns)) * 360) % 360;
};

// Mixxx updates playposition only 15 times a second. Between updates,
// advance it by the time passed at the current playing speed.
PioneerDDJ1000.estimateElapsed = function(deck, group, duration) {
    const sample = PioneerDDJ1000.deck[deck].position;
    const reported = PioneerDDJ1000.clamp(engine.getValue(group, "playposition"), 0, 1) * duration;
    if (!sample || !engine.getValue(group, "play") || PioneerDDJ1000.isScratching(deck) || duration <= 0) {
        return reported;
    }
    const speed = (engine.getValue(group, "rate_ratio") || 1) * (engine.getValue(group, "reverse") ? -1 : 1);
    const seconds = Math.min(0.1, (Date.now() - sample.at) / 1000);
    return PioneerDDJ1000.clamp(PioneerDDJ1000.clamp(sample.value, 0, 1) * duration + seconds * speed, 0, duration);
};

// Display values that change only with the track, the tempo or a button.
PioneerDDJ1000.updateDisplayInfo = function(deck) {
    const group = PioneerDDJ1000.group(deck);
    const note = PioneerDDJ1000.deckStatus(deck);
    const cc = PioneerDDJ1000.deckCcStatus(deck);
    const d = PioneerDDJ1000.display;

    PioneerDDJ1000.send(note, d.syncMaster, deck === PioneerDDJ1000.master ? 0x7F : 0);
    PioneerDDJ1000.send(note, d.syncOn, engine.getValue(group, "sync_enabled") ? 0x7F : 0);

    if (!engine.getValue(group, "track_loaded")) {
        PioneerDDJ1000.send14(cc, d.bpm, 0);
        PioneerDDJ1000.send14(cc, d.cueMarker, 0x3FFF);
        PioneerDDJ1000.send(note, d.key, 0);
        PioneerDDJ1000.send(note, d.keyShift, 0x0D);
        return;
    }

    const cue = engine.getValue(group, "cue_point");
    PioneerDDJ1000.send14(cc, d.cueMarker, cue >= 0
        ? PioneerDDJ1000.platterAngle(cue / PioneerDDJ1000.samplesPerSecond(group))
        : 0x3FFF);

    PioneerDDJ1000.send14(cc, d.bpm, PioneerDDJ1000.clamp(engine.getValue(group, "bpm") * 10, 0, 9999));
    // -100 % .. +100 % spans 0..9999.
    const ratio = engine.getValue(group, "rate_ratio") || 1;
    PioneerDDJ1000.send14(cc, d.speed, PioneerDDJ1000.clamp(ratio * 4999.5, 0, 9999));

    PioneerDDJ1000.send(note, d.key, PioneerDDJ1000.keyCode(engine.getValue(group, "key")));
    const shift = PioneerDDJ1000.clamp(Math.round(engine.getValue(group, "pitch")), -12, 12);
    PioneerDDJ1000.send(note, d.keyShift, 0x0D + shift);
};

// From the timer: the time and the position bar.
PioneerDDJ1000.updateClock = function(deck) {
    // In performance mode the HID mapping draws the jog screens.
    if (PioneerDDJ1000.jog.unlocked) {
        return;
    }
    const group = PioneerDDJ1000.group(deck);
    const note = PioneerDDJ1000.deckStatus(deck);
    const d = PioneerDDJ1000.display;

    if (!engine.getValue(group, "track_loaded")) {
        PioneerDDJ1000.send(note, d.minutes, 0);
        PioneerDDJ1000.send(note, d.seconds, 0);
        return;
    }
    const duration = engine.getValue(group, "duration");
    const elapsed = PioneerDDJ1000.estimateElapsed(deck, group, duration);
    const remaining = engine.getValue("[Controls]", "ShowDurationRemaining") !== 0;
    const shown = remaining ? Math.max(0, duration - elapsed) : elapsed;
    PioneerDDJ1000.send(note, d.timeMode, remaining ? 0x7F : 0);
    PioneerDDJ1000.send(note, d.minutes, Math.min(99, Math.floor(shown / 60)));
    PioneerDDJ1000.send(note, d.seconds, Math.floor(shown % 60));
    PioneerDDJ1000.send14(PioneerDDJ1000.deckCcStatus(deck), d.positionBar, PioneerDDJ1000.platterAngle(elapsed));
};

// ---------------------------------------------------------------------------
// Transport, tempo, key
// ---------------------------------------------------------------------------

// Pausing a playing deck brakes it like a turntable; PLAY during the brake
// cancels it.
PioneerDDJ1000.play = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    const deck = PioneerDDJ1000.deckFromGroup(group);
    const cfg = PioneerDDJ1000.config;
    PioneerDDJ1000.deck[deck].cuePinned = false;
    PioneerDDJ1000.deck[deck].cueJogAt = 0;
    // A scratch still running on an untouched platter would override PLAY.
    if (PioneerDDJ1000.isScratching(deck) && !PioneerDDJ1000.deck[deck].touched
            && !engine.isBrakeActive(deck) && !engine.isSpinbackActive(deck)) {
        PioneerDDJ1000.endScratch(deck);
    }
    if (engine.isBrakeActive(deck)) {
        engine.brake(deck, false);
        PioneerDDJ1000.slipReturn(deck);
    } else if (engine.getValue(group, "play")) {
        if (cfg.pauseBrake && !PioneerDDJ1000.isScratching(deck)) {
            engine.brake(deck, true, cfg.pauseBrakeFactor);
        } else {
            engine.setValue(group, "play", 0);
        }
    } else {
        engine.setValue(group, "play", 1);
        PioneerDDJ1000.slipReturn(deck);
    }
};

PioneerDDJ1000.cue = function(_channel, _control, value, _status, group) {
    engine.setValue(group, "cue_default", value ? 1 : 0);
    if (value) {
        // The deck ends up paused at the cue point: pin it there until PLAY.
        const state = PioneerDDJ1000.deck[PioneerDDJ1000.deckFromGroup(group)];
        state.cuePinned = true;
        state.cueJogAt = 0;
    }
};

// A jog moved while pinned to the cue point: remember when, to snap back.
PioneerDDJ1000.cueJogMoved = function(deck, group) {
    const state = PioneerDDJ1000.deck[deck];
    if (state.cuePinned && !engine.getValue(group, "play")) {
        state.cueJogAt = Date.now();
    }
};

// From the timer: a deck pinned to its cue point goes back there once the
// jog has stopped and is not held.
PioneerDDJ1000.watchCuePin = function(deck, now) {
    const state = PioneerDDJ1000.deck[deck];
    if (!state.cuePinned || !state.cueJogAt) {
        return;
    }
    const group = PioneerDDJ1000.group(deck);
    if (engine.getValue(group, "play") && !PioneerDDJ1000.isScratching(deck)) {
        state.cuePinned = false;
        state.cueJogAt = 0;
        return;
    }
    if (state.touched || PioneerDDJ1000.isScratching(deck) || now - state.cueJogAt < PioneerDDJ1000.config.cueSnapMs) {
        return;
    }
    state.cueJogAt = 0;
    engine.setValue(group, "cue_gotoandstop", 1);
};

PioneerDDJ1000.jumpToStart = function(_channel, _control, value, _status, group) {
    if (value) {
        engine.setValue(group, "start", 1);
    }
};

// Top of the TEMPO slider is "-" (MSB 0x00).
PioneerDDJ1000.tempo = function(_channel, control, value, status, group) {
    const position = PioneerDDJ1000.readHighRes(status, control, value);
    if (position !== undefined) {
        engine.setValue(group, "rate", (position * 2 - 1) * (engine.getValue(group, "rate_dir") || 1));
    }
};

PioneerDDJ1000.masterTempo = function(_channel, _control, value, _status, group) {
    if (value) {
        PioneerDDJ1000.toggle(group, "keylock");
    }
};

// SHIFT + MASTER TEMPO: TEMPO RANGE ±6 -> ±10 -> ±16 -> WIDE.
PioneerDDJ1000.tempoRange = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    const ranges = PioneerDDJ1000.config.tempoRanges;
    const current = engine.getValue(group, "rateRange");
    const next = ranges.find((range) => range > current + 0.001);
    engine.setValue(group, "rateRange", next === undefined ? ranges[0] : next);
};

// The MASTER deck, shared with the HID mapping in
// [ControllerShared],master_deck (0 = none). Set with SHIFT + BEAT SYNC, or
// automatically when the master stops or is unloaded; BEAT SYNC leaves it.
PioneerDDJ1000.masterGroup = "[ControllerShared]";
PioneerDDJ1000.master = 0;
PioneerDDJ1000.masterWasPlaying = false;

// BEAT SYNC toggles SYNC on its own deck. Synced decks follow the master: when
// the master has SYNC on too, it is made Mixxx's sync leader.
PioneerDDJ1000.sync = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    PioneerDDJ1000.toggle(group, "sync_enabled");
    PioneerDDJ1000.leadSync();
};

// SHIFT + BEAT SYNC makes the deck the master; on the master it does nothing.
PioneerDDJ1000.syncMaster = function(_channel, _control, value, _status, group) {
    const deck = PioneerDDJ1000.decks.find((d) => PioneerDDJ1000.group(d) === group);
    if (!value || !deck || deck === PioneerDDJ1000.master ||
            !engine.getValue(group, "track_loaded")) {
        return;
    }
    engine.setValue(PioneerDDJ1000.masterGroup, "master_deck", deck);
};

// Make the master Mixxx's sync leader, if it has SYNC on and is not already.
PioneerDDJ1000.leadSync = function() {
    const master = PioneerDDJ1000.master;
    if (!master) {
        return;
    }
    const group = PioneerDDJ1000.group(master);
    if (engine.getValue(group, "sync_enabled") && !engine.getValue(group, "sync_leader")) {
        engine.setValue(group, "sync_leader", 1);
    }
};

// Keep the master valid (automatic rule), then show it: the master's BEAT SYNC
// lit under SHIFT and the MASTER flag of the MIDI-mode jog display.
PioneerDDJ1000.updateMaster = function() {
    const previous = PioneerDDJ1000.master;
    const stored = engine.getValue(PioneerDDJ1000.masterGroup, "master_deck");
    const decks = PioneerDDJ1000.decks.map((deck) => {
        const group = PioneerDDJ1000.group(deck);
        return {deck: deck, loaded: engine.getValue(group, "track_loaded") > 0,
            playing: engine.getValue(group, "play") > 0};
    });
    const wasPlaying = stored === previous && PioneerDDJ1000.masterWasPlaying;
    const master = DDJ1000Jog.pickMaster(stored, decks, wasPlaying);
    PioneerDDJ1000.master = master;
    PioneerDDJ1000.masterWasPlaying = decks.some((d) => d.deck === master && d.playing);
    if (master !== stored) {
        engine.setValue(PioneerDDJ1000.masterGroup, "master_deck", master);
    }
    PioneerDDJ1000.decks.forEach((deck) => {
        PioneerDDJ1000.deckLed(deck, PioneerDDJ1000.deckNote.syncLeader, deck === master);
        if (master !== previous) {
            PioneerDDJ1000.updateDisplayInfo(deck);
        }
    });
    if (master !== previous) {
        PioneerDDJ1000.leadSync();
    }
};

PioneerDDJ1000.keySync = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    const deck = PioneerDDJ1000.deckFromGroup(group);
    const state = PioneerDDJ1000.deck[deck];
    state.keySync = !state.keySync;
    if (state.keySync) {
        engine.setValue(group, "sync_key", 1);
    }
    PioneerDDJ1000.deckLed(deck, PioneerDDJ1000.deckNote.keySync, state.keySync);
};

PioneerDDJ1000.keyReset = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    const deck = PioneerDDJ1000.deckFromGroup(group);
    engine.setValue(group, "reset_key", 1);
    PioneerDDJ1000.deck[deck].keySync = false;
    PioneerDDJ1000.deckLed(deck, PioneerDDJ1000.deckNote.keySync, false);
};

// ---------------------------------------------------------------------------
// Loops
// ---------------------------------------------------------------------------

// LOOP IN / OUT and their 1/2X / 2X variants. They work as usual while a
// loop point is being adjusted; only SHIFT + LOOP IN / OUT end that.
PioneerDDJ1000.loopButton = function(key) {
    return function(_channel, _control, value, _status, group) {
        engine.setValue(group, key, value ? 1 : 0);
    };
};

PioneerDDJ1000.loopInButton = PioneerDDJ1000.loopButton("loop_in");
PioneerDDJ1000.loopOutButton = PioneerDDJ1000.loopButton("loop_out");

// SHIFT + LOOP IN / OUT while looping arrive as the plain notes: start or
// stop moving that loop end with the jog. Returns true when it did.
PioneerDDJ1000.shiftLoopAdjust = function(deck, group, value, which) {
    const state = PioneerDDJ1000.deck[deck];
    if (!state.shift || !(engine.getValue(group, "loop_enabled") || state.loopAdjust)) {
        return false;
    }
    if (value) {
        PioneerDDJ1000.toggleLoopAdjust(deck, group, which);
    }
    return true;
};

// Start moving a loop end (only while the deck plays and loops), or stop if
// that end is already being moved. The other end switches over.
PioneerDDJ1000.toggleLoopAdjust = function(deck, group, which) {
    const state = PioneerDDJ1000.deck[deck];
    if (state.loopAdjust === which) {
        PioneerDDJ1000.setLoopAdjust(deck, null);
    } else if (engine.getValue(group, "play") && engine.getValue(group, "loop_enabled")) {
        PioneerDDJ1000.setLoopAdjust(deck, which);
    }
};

// LOOP IN sets the loop start; its button blinks from then until the loop
// runs (LOOP OUT, or anything else that starts one), as on rekordbox.
PioneerDDJ1000.loopIn = function(channel, control, value, status, group) {
    const deck = PioneerDDJ1000.deckFromGroup(group);
    const state = PioneerDDJ1000.deck[deck];
    if (PioneerDDJ1000.shiftLoopAdjust(deck, group, value, "in")) {
        return;
    }
    if (value && !state.loopAdjust && !engine.getValue(group, "loop_enabled")) {
        // A new loop starts here. Forget the old loop's end first: Mixxx
        // starts looping at once when LOOP IN lands before a stored end.
        engine.setValue(group, "loop_end_position", -1);
        state.loopInPending = true;
        // Also a real-time cue, as on a CDJ.
        engine.setValue(group, "cue_set", 1);
        state.cuePinned = false;
        state.cueJogAt = 0;
    }
    PioneerDDJ1000.loopInButton(channel, control, value, status, group);
    PioneerDDJ1000.updateLoopLeds(deck);
};

// Make the cue point the start of a new loop. Returns false, leaving the old
// loop alone, when the loop would not end after the cue point.
PioneerDDJ1000.loopFromCue = function(group) {
    const cue = engine.getValue(group, "cue_point");
    let end = PioneerDDJ1000.playSamples(group);
    if (engine.getValue(group, "quantize")) {
        // Mixxx moves the loop end to the closest beat (-1 without beats).
        const beat = engine.getValue(group, "beat_closest");
        end = beat >= 0 ? beat : end;
    }
    if (cue < 0 || end <= cue) {
        return false;
    }
    engine.setValue(group, "loop_end_position", -1);
    engine.setValue(group, "loop_start_position", cue);
    return true;
};

PioneerDDJ1000.loopOut = function(channel, control, value, status, group) {
    const deck = PioneerDDJ1000.deckFromGroup(group);
    if (PioneerDDJ1000.shiftLoopAdjust(deck, group, value, "out")) {
        return;
    }
    // With no loop running LOOP OUT closes a loop begun with LOOP IN, or else
    // loops from the cue point; it does not bring back an old loop's start
    // (SHIFT + LOOP OUT: RELOOP).
    if (!engine.getValue(group, "loop_enabled") && !PioneerDDJ1000.deck[deck].loopInPending &&
            !(value && PioneerDDJ1000.loopFromCue(group))) {
        return;
    }
    PioneerDDJ1000.loopOutButton(channel, control, value, status, group);
    if (value) {
        PioneerDDJ1000.deck[deck].loopInPending = false;
        PioneerDDJ1000.updateLoopLeds(deck);
    }
};

// LOOP 1/2X / 2X. Mixxx leaves a loop alone whose length is not
// beatloop_size beats, so halve or double such a loop here.
PioneerDDJ1000.loopResize = function(key, factor) {
    const button = PioneerDDJ1000.loopButton(key);
    return function(channel, control, value, status, group) {
        const start = engine.getValue(group, "loop_start_position");
        const end = engine.getValue(group, "loop_end_position");
        const bpm = engine.getValue(group, "file_bpm");
        const size = engine.getValue(group, "beatloop_size");
        if (!engine.getValue(group, "loop_enabled") || start < 0 || end <= start || bpm <= 0 || size <= 0) {
            button(channel, control, value, status, group);
            return;
        }
        const beats = (end - start) / PioneerDDJ1000.samplesPerSecond(group) * bpm / 60;
        if (Math.abs(beats - size) / size < 0.01) {
            button(channel, control, value, status, group);
        } else if (value) {
            // Keep the end on a whole stereo frame.
            const length = 2 * Math.round((end - start) * factor / 2);
            engine.setValue(group, "loop_end_position", start + Math.max(2, length));
        }
    };
};

PioneerDDJ1000.loopHalve = PioneerDDJ1000.loopResize("loop_halve", 0.5);
PioneerDDJ1000.loopDouble = PioneerDDJ1000.loopResize("loop_double", 2);

// SHIFT + LOOP IN: move the loop-in point with the jog until pressed again.
PioneerDDJ1000.loopInAdjust = function(_channel, _control, value, _status, group) {
    if (value) {
        PioneerDDJ1000.toggleLoopAdjust(PioneerDDJ1000.deckFromGroup(group), group, "in");
    }
};

// SHIFT + LOOP OUT: adjust loop-out while looping, otherwise RELOOP.
PioneerDDJ1000.loopOutShift = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    const deck = PioneerDDJ1000.deckFromGroup(group);
    const adjusting = PioneerDDJ1000.deck[deck].loopAdjust;
    if (engine.getValue(group, "loop_enabled") || adjusting) {
        PioneerDDJ1000.toggleLoopAdjust(deck, group, "out");
    } else {
        engine.setValue(group, "reloop_toggle", 1);
    }
};

PioneerDDJ1000.setLoopAdjust = function(deck, which) {
    PioneerDDJ1000.deck[deck].loopAdjust = which;
    PioneerDDJ1000.updateLoopLeds(deck);
};

// PLAY: lit while playing, blinking while a loaded deck is stopped.
PioneerDDJ1000.updatePlayLed = function(deck) {
    const group = PioneerDDJ1000.group(deck);
    const n = PioneerDDJ1000.deckNote;
    let on = false;
    if (engine.getValue(group, "play") > 0) {
        on = true;
    } else if (engine.getValue(group, "track_loaded") > 0) {
        on = engine.getValue("[App]", "indicator_500ms") > 0;
    }
    PioneerDDJ1000.deckLed(deck, n.play, on);
    PioneerDDJ1000.deckLed(deck, n.playShift, on);
};

// SLIP: lit while on, blinking while SLIP REVERSE is held.
PioneerDDJ1000.updateSlipLed = function(deck) {
    const state = PioneerDDJ1000.deck[deck];
    if (!state) {
        return;
    }
    const group = PioneerDDJ1000.group(deck);
    let on = engine.getValue(group, "slip_enabled") > 0 || state.slipMode;
    if (engine.getValue(group, "reverseroll") > 0) {
        on = PioneerDDJ1000.blink;
    }
    PioneerDDJ1000.deckLed(deck, PioneerDDJ1000.deckNote.slip, on);
};

PioneerDDJ1000.updateLoopLeds = function(deck) {
    const state = PioneerDDJ1000.deck[deck];
    if (!state) {
        return;
    }
    // Lit with no loop, blinking while looping. While a loop end is moved
    // only its button blinks; after LOOP IN, LOOP IN blinks.
    const n = PioneerDDJ1000.deckNote;
    const looping = engine.getValue(PioneerDDJ1000.group(deck), "loop_enabled") > 0;
    const lit = (end) => {
        if (state.loopAdjust) {
            return state.loopAdjust === end ? PioneerDDJ1000.blink : false;
        }
        if (looping) {
            return PioneerDDJ1000.blink;
        }
        return state.loopInPending && end === "in" ? PioneerDDJ1000.blink : true;
    };
    PioneerDDJ1000.deckLed(deck, n.loopIn, lit("in"));
    PioneerDDJ1000.deckLed(deck, n.loopInShift, lit("in"));
    PioneerDDJ1000.deckLed(deck, n.loopOut, lit("out"));
    PioneerDDJ1000.deckLed(deck, n.loopOutShift, lit("out"));
    PioneerDDJ1000.deckLed(deck, n.beatLoop4, looping);
    PioneerDDJ1000.deckLed(deck, n.beatLoop4Shift, looping);
};

PioneerDDJ1000.moveLoopPoint = function(deck, ticks) {
    const group = PioneerDDJ1000.group(deck);
    const start = engine.getValue(group, "loop_start_position");
    const end = engine.getValue(group, "loop_end_position");
    if (start < 0 || end < 0) {
        return;
    }
    const cfg = PioneerDDJ1000.config;
    const seconds = ticks / cfg.jogTicksPerRevolution * cfg.loopAdjustSecondsPerRevolution;
    // Keep the point on a whole stereo frame.
    const offset = 2 * Math.round(seconds * PioneerDDJ1000.samplesPerSecond(group) / 2);
    if (PioneerDDJ1000.deck[deck].loopAdjust === "in") {
        engine.setValue(group, "loop_start_position", PioneerDDJ1000.clamp(start + offset, 0, end - 2));
    } else {
        engine.setValue(group, "loop_end_position", Math.max(start + 2, end + offset));
    }
};

// 4 BEAT LOOP / EXIT.
PioneerDDJ1000.beatLoop4 = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    if (engine.getValue(group, "loop_enabled")) {
        engine.setValue(group, "loop_enabled", 0);
    } else {
        engine.setValue(group, "beatloop_4_activate", 1);
    }
};

// SHIFT + 4 BEAT LOOP: make the stored loop active or inactive.
PioneerDDJ1000.loopActive = function(_channel, _control, value, _status, group) {
    if (value && engine.getValue(group, "loop_start_position") >= 0) {
        PioneerDDJ1000.toggle(group, "loop_enabled");
    }
};

// ---------------------------------------------------------------------------
// Deck buttons
// ---------------------------------------------------------------------------

// QUANTIZE applies to all decks, as in rekordbox.
PioneerDDJ1000.quantize = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    const on = engine.getValue(group, "quantize") ? 0 : 1;
    PioneerDDJ1000.decks.forEach((deck) => engine.setValue(PioneerDDJ1000.group(deck), "quantize", on));
};

PioneerDDJ1000.slip = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    const deck = PioneerDDJ1000.deckFromGroup(group);
    const state = PioneerDDJ1000.deck[deck];
    if (state.slipReturnTimer) {
        engine.stopTimer(state.slipReturnTimer);
        state.slipReturnTimer = 0;
    }
    state.slipMode = !state.slipMode;
    engine.setValue(group, "slip_enabled", state.slipMode ? 1 : 0);
    PioneerDDJ1000.updateSlipLed(deck);
    PioneerDDJ1000.sendUnit(PioneerDDJ1000.unitNote.slipOn, deck, state.slipMode);
};

// Mixxx returns to the slip position only when slip is switched off, so it
// is switched off briefly when a scratch, pause, loop or reverse ends.
PioneerDDJ1000.slipReturn = function(deck) {
    if (!PioneerDDJ1000.deck[deck].slipMode) {
        return;
    }
    PioneerDDJ1000.slipResume(deck);
    engine.setValue(PioneerDDJ1000.group(deck), "slip_enabled", 0);
};

// Switch slip on again shortly, if SLIP is on.
PioneerDDJ1000.slipResume = function(deck) {
    const state = PioneerDDJ1000.deck[deck];
    if (!state.slipMode || state.slipReturnTimer) {
        return;
    }
    state.slipReturnTimer = engine.beginTimer(PioneerDDJ1000.config.slipReturnMs, () => {
        state.slipReturnTimer = 0;
        if (state.slipMode) {
            engine.setValue(PioneerDDJ1000.group(deck), "slip_enabled", 1);
        }
    }, true);
};

// SHIFT + SLIP: VINYL mode for the jog.
PioneerDDJ1000.vinyl = function(_channel, _control, value, _status, group) {
    if (value) {
        const deck = PioneerDDJ1000.deckFromGroup(group);
        PioneerDDJ1000.setVinyl(deck, !PioneerDDJ1000.deck[deck].vinyl);
    }
};

// The unit also reports its VINYL state on its own.
PioneerDDJ1000.vinylState = function(_channel, _control, value, _status, group) {
    if (PioneerDDJ1000.vinylSettling) {
        return;
    }
    PioneerDDJ1000.setVinyl(PioneerDDJ1000.deckFromGroup(group), value > 0);
};

PioneerDDJ1000.setVinyl = function(deck, on) {
    PioneerDDJ1000.deck[deck].vinyl = on;
    PioneerDDJ1000.deckLed(deck, PioneerDDJ1000.deckNote.vinyl, on);
};

// SLIP REVERSE: reverse while held; lets go by itself after 8 beats.
PioneerDDJ1000.slipReverse = function(_channel, _control, value, _status, group) {
    const state = PioneerDDJ1000.deck[PioneerDDJ1000.deckFromGroup(group)];
    if (state.reverseTimer) {
        engine.stopTimer(state.reverseTimer);
        state.reverseTimer = 0;
    }
    engine.setValue(group, "reverseroll", value ? 1 : 0);
    const bpm = engine.getValue(group, "bpm");
    if (value && bpm > 0) {
        const ms = Math.round(PioneerDDJ1000.config.slipReverseBeats * 60000 / bpm);
        state.reverseTimer = engine.beginTimer(ms, () => {
            state.reverseTimer = 0;
            engine.setValue(group, "reverseroll", 0);
        }, true);
    }
};

PioneerDDJ1000.reverse = function(_channel, _control, value, _status, group) {
    if (value) {
        PioneerDDJ1000.toggle(group, "reverse");
    }
};

// SHIFT + QUANTIZE: headphones mono split (cue in the left ear, main in the
// right). The HEADPHONES MIXING knob should be fully on CUE while it is on.
PioneerDDJ1000.monoSplit = function(_channel, _control, value) {
    if (value) {
        PioneerDDJ1000.toggle("[Master]", "headSplit");
    }
};

PioneerDDJ1000.headphoneCue = function(_channel, _control, value, _status, group) {
    if (value) {
        PioneerDDJ1000.toggle(group, "pfl");
    }
};

// SHIFT + headphones CUE: TAP.
PioneerDDJ1000.tapBpm = function(_channel, _control, value, _status, group) {
    if (value) {
        engine.setValue(group, "bpm_tap", 1);
    }
};

// SHIFT + channel fader / crossfader: fader start.
PioneerDDJ1000.faderStartPlay = function(_channel, _control, value, _status, group) {
    if (value && !engine.getValue(group, "play")) {
        engine.setValue(group, "play", 1);
    }
};

PioneerDDJ1000.faderStartCue = function(_channel, _control, value, _status, group) {
    if (value) {
        engine.setValue(group, "cue_gotoandstop", 1);
    }
};

PioneerDDJ1000.crossfaderAssign = function(_channel, control, value, _status, group) {
    const note = PioneerDDJ1000.deckNote;
    // Mixxx's orientation: 0 left, 1 center, 2 right.
    const side = {
        [note.crossfaderA]: 0,
        [note.crossfaderThru]: 1,
        [note.crossfaderB]: 2,
    }[control];
    if (value && side !== undefined) {
        engine.setValue(group, "orientation", side);
    }
};

// DECK 1/3, 2/4: the unit may redraw that side, so send it everything again.
PioneerDDJ1000.deckSelect = function(_channel, _control, value) {
    if (value) {
        PioneerDDJ1000.refreshAll();
    }
};

// Beat grid edit states: while one is on, SHIFT + jog edits the grid.
PioneerDDJ1000.gridAdjustState = function(_channel, _control, value, _status, group) {
    PioneerDDJ1000.deck[PioneerDDJ1000.deckFromGroup(group)].gridMode = value ? "adjust" : null;
};

PioneerDDJ1000.gridSlideState = function(_channel, _control, value, _status, group) {
    PioneerDDJ1000.deck[PioneerDDJ1000.deckFromGroup(group)].gridMode = value ? "slide" : null;
};

// SHIFT is mostly resolved inside the unit, which sends different notes; but
// SHIFT + LOOP IN / OUT while looping sends the plain notes, so keep track.
PioneerDDJ1000.shift = function(_channel, _control, value, _status, group) {
    PioneerDDJ1000.deck[PioneerDDJ1000.deckFromGroup(group)].shift = value > 0;
};

// ---------------------------------------------------------------------------
// SEARCH, CUE/LOOP CALL, MEMORY
// ---------------------------------------------------------------------------

// A tap on SEARCH is a track search; holding it (the unit sends a second
// note once a press becomes a hold) searches through the track.
PioneerDDJ1000.searchTap = function(direction) {
    return function(_channel, _control, value, _status, group) {
        const deck = PioneerDDJ1000.deckFromGroup(group);
        const state = PioneerDDJ1000.deck[deck];
        if (value) {
            state.searchHeld = false;
            return;
        }
        PioneerDDJ1000.stopSearch(deck);
        if (!state.searchHeld) {
            PioneerDDJ1000.trackSearch(deck, direction);
        }
    };
};

PioneerDDJ1000.searchHold = function(direction) {
    return function(_channel, _control, value, _status, group) {
        const deck = PioneerDDJ1000.deckFromGroup(group);
        if (!value) {
            PioneerDDJ1000.stopSearch(deck);
            return;
        }
        PioneerDDJ1000.deck[deck].searchHeld = true;
        PioneerDDJ1000.deck[deck].search = {direction: direction, started: Date.now()};
        engine.setValue(group, "rateSearch", direction * PioneerDDJ1000.config.searchStartRate);
    };
};

PioneerDDJ1000.searchBack = PioneerDDJ1000.searchTap(-1);
PioneerDDJ1000.searchForward = PioneerDDJ1000.searchTap(1);
PioneerDDJ1000.searchBackLong = PioneerDDJ1000.searchHold(-1);
PioneerDDJ1000.searchForwardLong = PioneerDDJ1000.searchHold(1);

PioneerDDJ1000.stopSearch = function(deck) {
    if (PioneerDDJ1000.deck[deck].search) {
        PioneerDDJ1000.deck[deck].search = null;
        engine.setValue(PioneerDDJ1000.group(deck), "rateSearch", 0);
    }
};

PioneerDDJ1000.updateSearch = function(deck, now) {
    const search = PioneerDDJ1000.deck[deck].search;
    if (search) {
        const cfg = PioneerDDJ1000.config;
        const rate = Math.min(cfg.searchMaxRate, cfg.searchStartRate * Math.pow(2, (now - search.started) / 1000));
        engine.setValue(PioneerDDJ1000.group(deck), "rateSearch", search.direction * rate);
    }
};

// |<< goes to the start of the track, or to the previous track when already
// there; >>| loads the next track. Never on a playing deck.
PioneerDDJ1000.trackSearch = function(deck, direction) {
    const group = PioneerDDJ1000.group(deck);
    const elapsed = engine.getValue(group, "playposition") * engine.getValue(group, "duration");
    if (direction < 0 && elapsed > 1) {
        engine.setValue(group, "start", 1);
    } else if (!engine.getValue(group, "play")) {
        engine.setValue("[Library]", "MoveVertical", direction);
        engine.setValue(group, "LoadSelectedTrack", 1);
    }
};

// SHIFT + SEARCH: CUE/LOOP CALL, the previous / next stored point.
PioneerDDJ1000.cueCall = function(direction) {
    return function(_channel, _control, value, _status, group) {
        if (!value || !engine.getValue(group, "track_loaded")) {
            return;
        }
        const here = PioneerDDJ1000.playSamples(group);
        const margin = PioneerDDJ1000.samplesPerSecond(group) * 0.05;
        const points = [engine.getValue(group, "cue_point")];
        for (let i = 1; i <= PioneerDDJ1000.memoryLast; i++) {
            points.push(engine.getValue(group, `hotcue_${i}_position`));
        }
        const candidates = points.filter((p) => p >= 0 && (direction < 0 ? p < here - margin : p > here + margin));
        if (!candidates.length) {
            return;
        }
        const target = direction < 0 ? Math.max.apply(null, candidates) : Math.min.apply(null, candidates);
        PioneerDDJ1000.seekSamples(group, target);
        if (!engine.getValue(group, "play")) {
            // A called cue becomes the CUE point, as on a CDJ.
            engine.setValue(group, "cue_set", 1);
        }
    };
};

PioneerDDJ1000.cueCallBack = PioneerDDJ1000.cueCall(-1);
PioneerDDJ1000.cueCallForward = PioneerDDJ1000.cueCall(1);

// MEMORY: store the current position (or the running loop) as a memory cue.
PioneerDDJ1000.memory = function(_channel, _control, value, _status, group) {
    if (!value || !engine.getValue(group, "track_loaded")) {
        return;
    }
    const here = PioneerDDJ1000.playSamples(group);
    const margin = PioneerDDJ1000.samplesPerSecond(group) * 0.05;
    let free = 0;
    for (let i = PioneerDDJ1000.memoryFirst; i <= PioneerDDJ1000.memoryLast; i++) {
        const position = engine.getValue(group, `hotcue_${i}_position`);
        if (position >= 0 && Math.abs(position - here) < margin) {
            return;
        }
        if (position < 0 && !free) {
            free = i;
        }
    }
    if (free) {
        engine.setValue(group, `hotcue_${free}_set`, 1);
        engine.setValue(group, `hotcue_${free}_color`, PioneerDDJ1000.memoryColor);
    }
};

// SHIFT + MEMORY: delete the memory cue nearest the current position (within 1 s).
PioneerDDJ1000.memoryDelete = function(_channel, _control, value, _status, group) {
    if (!value || !engine.getValue(group, "track_loaded")) {
        return;
    }
    const here = PioneerDDJ1000.playSamples(group);
    let nearest = 0;
    let distance = PioneerDDJ1000.samplesPerSecond(group);
    for (let i = PioneerDDJ1000.memoryFirst; i <= PioneerDDJ1000.memoryLast; i++) {
        const position = engine.getValue(group, `hotcue_${i}_position`);
        if (position >= 0 && Math.abs(position - here) <= distance) {
            nearest = i;
            distance = Math.abs(position - here);
        }
    }
    if (nearest) {
        engine.setValue(group, `hotcue_${nearest}_clear`, 1);
    }
};

// ---------------------------------------------------------------------------
// Jog wheel
// ---------------------------------------------------------------------------

PioneerDDJ1000.playingTicksPerSecond = () =>
    PioneerDDJ1000.config.jogTicksPerRevolution / PioneerDDJ1000.secondsPerRevolution();

// Remember platter movement for the last 100 ms, to know how fast it turns.
PioneerDDJ1000.recordSpin = function(state, ticks, now) {
    state.spinTicks.push([now, ticks]);
    while (state.spinTicks.length && now - state.spinTicks[0][0] > 100) {
        state.spinTicks.shift();
    }
};

PioneerDDJ1000.spinSpeed = function(state, now) {
    const recent = state.spinTicks.filter(([time]) => now - time <= 100);
    const total = recent.reduce((sum, [, ticks]) => sum + ticks, 0);
    return Math.abs(total) * 10 / PioneerDDJ1000.playingTicksPerSecond(); // 1.0 = playing speed
};

// Shared with the HID mapping, which draws the playhead red.
PioneerDDJ1000.setJogHeld = function(deck, held) {
    engine.setValue(PioneerDDJ1000.masterGroup, `jog_touch_${deck}`, held ? 1 : 0);
};

PioneerDDJ1000.jogTouch = function(_channel, _control, value, _status, group) {
    const deck = PioneerDDJ1000.deckFromGroup(group);
    const state = PioneerDDJ1000.deck[deck];
    const cfg = PioneerDDJ1000.config;
    state.touched = value > 0;
    state.settling = false;
    if (value) {
        PioneerDDJ1000.stopBend(deck);
        state.freeSpin = false;
        state.handedBack = false;
        state.spinTicks = [];
        if (state.vinyl && !state.loopAdjust) {
            engine.scratchEnable(deck, cfg.jogTicksPerRevolution, cfg.vinylRpm, cfg.scratchAlpha, cfg.scratchBeta);
            PioneerDDJ1000.setJogHeld(deck, true);
        }
    } else {
        PioneerDDJ1000.setJogHeld(deck, false);
        if (PioneerDDJ1000.isScratching(deck)) {
            // Let go spinning, the record follows the platter until it slows.
            state.freeSpin = true;
        }
    }
};

PioneerDDJ1000.jogScratch = function(_channel, _control, value, _status, group) {
    const deck = PioneerDDJ1000.deckFromGroup(group);
    const state = PioneerDDJ1000.deck[deck];
    const ticks = PioneerDDJ1000.jogDelta(value);
    PioneerDDJ1000.cueJogMoved(deck, group);
    if (state.loopAdjust) {
        PioneerDDJ1000.moveLoopPoint(deck, ticks);
    } else if (PioneerDDJ1000.isScratching(deck) && (state.touched || state.freeSpin)) {
        PioneerDDJ1000.recordSpin(state, ticks, Date.now());
        engine.scratchTick(deck, ticks);
    } else if (PioneerDDJ1000.isScratching(deck)) {
        // Coasting while Mixxx ramps back to playback.
        state.settledAt = Date.now();
    } else {
        PioneerDDJ1000.bend(group, ticks);
    }
};

PioneerDDJ1000.jogBend = function(_channel, _control, value, _status, group) {
    const deck = PioneerDDJ1000.deckFromGroup(group);
    const ticks = PioneerDDJ1000.jogDelta(value);
    PioneerDDJ1000.cueJogMoved(deck, group);
    if (PioneerDDJ1000.deck[deck].loopAdjust) {
        PioneerDDJ1000.moveLoopPoint(deck, ticks);
    } else {
        PioneerDDJ1000.bend(group, ticks);
    }
};

// The outer ring reports even when the top is not touched.
PioneerDDJ1000.jogRing = function(_channel, _control, value, _status, group) {
    const deck = PioneerDDJ1000.deckFromGroup(group);
    const state = PioneerDDJ1000.deck[deck];
    const ticks = PioneerDDJ1000.jogDelta(value);
    PioneerDDJ1000.cueJogMoved(deck, group);
    if (state.loopAdjust) {
        PioneerDDJ1000.moveLoopPoint(deck, ticks);
    } else if (state.freeSpin) {
        PioneerDDJ1000.recordSpin(state, ticks, Date.now());
        engine.scratchTick(deck, ticks);
    } else if (state.settling) {
        // Still coasting after a scratch: do not bend.
        state.settledAt = Date.now();
    } else if (!PioneerDDJ1000.isScratching(deck)) {
        PioneerDDJ1000.bend(group, ticks);
    }
};

// Bends with "wheel", not "jog": Mixxx averages "jog" over 25 audio buffers,
// and keeps only the last value set within a buffer.
PioneerDDJ1000.bend = function(group, ticks) {
    const deck = PioneerDDJ1000.deckFromGroup(group);
    const state = PioneerDDJ1000.deck[deck];
    const now = Date.now();
    state.bendTicks.push([now, ticks]);
    // The ring reports every 1 ms.
    if (now - state.bendAt >= 5) {
        PioneerDDJ1000.updateBend(deck, now);
    }
};

// Also called from the timer, so the bend ends when the ring stops.
PioneerDDJ1000.updateBend = function(deck, now) {
    const state = PioneerDDJ1000.deck[deck];
    if (!state.bending && !state.bendTicks.length) {
        return;
    }
    const cfg = PioneerDDJ1000.config;
    const group = PioneerDDJ1000.group(deck);
    const playing = engine.getValue(group, "play") > 0;
    state.bendTicks = state.bendTicks.filter(([time]) => now - time < cfg.bendWindowMs);
    if (PioneerDDJ1000.isScratching(deck) || (state.ringScrub && playing)) {
        PioneerDDJ1000.stopBend(deck);
        return;
    }
    if (!state.bendTicks.length) {
        if (state.ringScrub && now - state.bendAt < cfg.ringReleaseMs) {
            // Let the engine finish the movement before the scrub ends.
            engine.setValue(group, "scratch2", 0);
        } else {
            PioneerDDJ1000.stopBend(deck);
        }
        return;
    }
    const ticks = state.bendTicks.reduce((sum, [, n]) => sum + n, 0);
    const turnsPerSecond = ticks / cfg.jogTicksPerRevolution * 1000 / cfg.bendWindowMs;
    state.bendAt = now;
    state.bending = true;
    if (playing) {
        engine.setValue(group, "wheel", turnsPerSecond * cfg.bendSecondsPerRevolution);
        return;
    }
    // Not "wheel" on a paused deck: with keylock on, the track then covers
    // only part of an uneven movement.
    engine.setValue(group, "scratch2", turnsPerSecond * PioneerDDJ1000.secondsPerRevolution());
    if (!state.ringScrub) {
        state.ringScrub = true;
        engine.setValue(group, "wheel", 0);
        // Tells the HID mapping that this scratch is not a hand on the platter.
        engine.setValue(PioneerDDJ1000.masterGroup, `jog_touch_${deck}`, -1);
        engine.setValue(group, "scratch2_enable", 1);
    }
};

PioneerDDJ1000.stopBend = function(deck) {
    const state = PioneerDDJ1000.deck[deck];
    const group = PioneerDDJ1000.group(deck);
    state.bendTicks = [];
    if (state.bending) {
        state.bending = false;
        engine.setValue(group, "wheel", 0);
    }
    if (state.ringScrub) {
        state.ringScrub = false;
        engine.setValue(group, "scratch2", 0);
        engine.setValue(group, "scratch2_enable", 0);
        PioneerDDJ1000.setJogHeld(deck, false);
    }
};

// A scratch by the platter, a brake or a backspin; not the ring moving a
// paused deck, which uses the same controls.
PioneerDDJ1000.isScratching = function(deck) {
    return !PioneerDDJ1000.deck[deck].ringScrub && engine.isScratching(deck);
};

// End a scratch on an untouched deck at once: no ramp, the deck goes back to
// its own play state and speed. The platter is ignored until it rests.
PioneerDDJ1000.endScratch = function(deck) {
    const state = PioneerDDJ1000.deck[deck];
    state.freeSpin = false;
    state.handedBack = false;
    state.settling = true;
    state.settledAt = Date.now();
    engine.scratchDisable(deck, false);
};

// From the timer: hand a released platter back to normal playback once it
// has slowed down or stopped reporting.
PioneerDDJ1000.watchFreeSpin = function(deck, now) {
    const state = PioneerDDJ1000.deck[deck];
    if (state.settling && now - state.settledAt > 150) {
        state.settling = false;
    }
    // Brakes and backspins run as scratches too.
    if (state.touched || !PioneerDDJ1000.isScratching(deck) ||
            engine.isBrakeActive(deck) || engine.isSpinbackActive(deck)) {
        state.freeSpin = false;
        state.handedBack = false;
        return;
    }
    // Handed back once only: calling scratchDisable during the ramp restarts
    // it. A ramp that does not end is cut short.
    if (state.handedBack) {
        if (now - state.handedBackAt > PioneerDDJ1000.config.handBackTimeoutMs) {
            PioneerDDJ1000.endScratch(deck);
        }
        return;
    }
    const lastReport = state.spinTicks.length ? state.spinTicks[state.spinTicks.length - 1][0] : 0;
    if (!state.freeSpin || now - lastReport > 60
            || PioneerDDJ1000.spinSpeed(state, now) < PioneerDDJ1000.config.freeSpinMinSpeed) {
        state.freeSpin = false;
        state.handedBack = true;
        state.handedBackAt = now;
        state.settling = true;
        state.settledAt = now;
        // No ramp with SLIP on: the track jumps back at once.
        engine.scratchDisable(deck, !state.slipMode);
        PioneerDDJ1000.slipReturn(deck);
    }
};

// SHIFT + platter or ring: search the track, or edit the beat grid while a
// grid edit state is on.
PioneerDDJ1000.jogShiftTop = function(_channel, _control, value, _status, group) {
    const deck = PioneerDDJ1000.deckFromGroup(group);
    const ticks = PioneerDDJ1000.jogDelta(value);
    const mode = PioneerDDJ1000.deck[deck].gridMode;
    if (PioneerDDJ1000.deck[deck].loopAdjust) {
        PioneerDDJ1000.moveLoopPoint(deck, ticks);
    } else if (mode === "adjust") {
        PioneerDDJ1000.gridStep(deck, ticks, "beats_adjust_faster", "beats_adjust_slower");
    } else if (mode === "slide") {
        PioneerDDJ1000.gridStep(deck, ticks, "beats_translate_later", "beats_translate_earlier");
    } else {
        PioneerDDJ1000.searchByJog(group, ticks, 1);
    }
};

PioneerDDJ1000.jogShiftRing = function(_channel, _control, value, _status, group) {
    const deck = PioneerDDJ1000.deckFromGroup(group);
    const ticks = PioneerDDJ1000.jogDelta(value);
    if (PioneerDDJ1000.deck[deck].loopAdjust) {
        PioneerDDJ1000.moveLoopPoint(deck, ticks);
    } else if (PioneerDDJ1000.deck[deck].gridMode) {
        PioneerDDJ1000.gridStep(deck, ticks, "beats_translate_later", "beats_translate_earlier");
    } else {
        PioneerDDJ1000.searchByJog(group, ticks, 1);
    }
};

// SEARCH held + platter: fast search.
PioneerDDJ1000.jogSearchFast = function(_channel, _control, value, _status, group) {
    PioneerDDJ1000.searchByJog(group, PioneerDDJ1000.jogDelta(value), 5);
};

PioneerDDJ1000.searchByJog = function(group, ticks, factor) {
    const duration = engine.getValue(group, "duration");
    if (duration <= 0) {
        return;
    }
    const cfg = PioneerDDJ1000.config;
    const seconds = ticks / cfg.jogTicksPerRevolution * cfg.searchSecondsPerRevolution * factor;
    const position = engine.getValue(group, "playposition") + seconds / duration;
    engine.setValue(group, "playposition", PioneerDDJ1000.clamp(position, 0, 1));
};

// One grid step per 1/32 of a revolution.
PioneerDDJ1000.gridStep = function(deck, ticks, forward, backward) {
    const state = PioneerDDJ1000.deck[deck];
    const step = PioneerDDJ1000.config.jogTicksPerRevolution / 32;
    state.gridRemainder += ticks;
    const steps = Math.trunc(state.gridRemainder / step);
    state.gridRemainder -= steps * step;
    for (let i = 0; i < Math.abs(steps); i++) {
        engine.setValue(PioneerDDJ1000.group(deck), steps > 0 ? forward : backward, 1);
    }
};

// ---------------------------------------------------------------------------
// Browser
// ---------------------------------------------------------------------------

PioneerDDJ1000.browse = function(_channel, _control, value) {
    const delta = PioneerDDJ1000.encoderDelta(value);
    if (delta) {
        engine.setValue("[Library]", "MoveVertical", delta);
    }
};

// SHIFT + rotary: waveform zoom (clockwise enlarges).
PioneerDDJ1000.browseShift = function(_channel, _control, value) {
    const delta = PioneerDDJ1000.encoderDelta(value);
    PioneerDDJ1000.decks.forEach((deck) => {
        const group = PioneerDDJ1000.group(deck);
        engine.setValue(group, "waveform_zoom",
            PioneerDDJ1000.clamp(engine.getValue(group, "waveform_zoom") - delta * 0.5, 1, 10));
    });
};

// Rotary press: load the selected track to the deck on that side, or open
// the folder when the tree has focus. Pressed twice quickly: instant double
// from the other deck on the same side.
PioneerDDJ1000.browsePress = function(_channel, control, value) {
    if (!value) {
        return;
    }
    const deck = control - PioneerDDJ1000.mixerNote.browseLoad + 1;
    const group = PioneerDDJ1000.group(deck);
    const state = PioneerDDJ1000.deck[deck];
    const now = Date.now();
    if (engine.getValue("[Library]", "focused_widget") === 2) {
        engine.setValue("[Library]", "GoToItem", 1);
    } else if (now - state.lastLoad < PioneerDDJ1000.config.doublePressMs) {
        state.lastLoad = 0;
        engine.setValue(group, "CloneFromDeck", deck <= 2 ? deck + 2 : deck - 2);
    } else {
        state.lastLoad = now;
        engine.setValue(group, "LoadSelectedTrack", 1);
    }
};

// BACK: switch between the tree and the track list.
PioneerDDJ1000.back = function(_channel, _control, value) {
    if (value) {
        const focused = engine.getValue("[Library]", "focused_widget");
        engine.setValue("[Library]", "focused_widget", focused === 2 ? 3 : 2);
    }
};

// VIEW: maximise the library.
PioneerDDJ1000.view = function(_channel, _control, value) {
    if (value) {
        PioneerDDJ1000.toggle("[Skin]", "show_maximized_library");
    }
};

// VIEW held: add the selected track to the Auto DJ queue.
PioneerDDJ1000.viewLong = function(_channel, _control, value) {
    if (value) {
        engine.setValue("[Library]", "AutoDjAddBottom", 1);
    }
};

// ---------------------------------------------------------------------------
// Sampler section
// ---------------------------------------------------------------------------

PioneerDDJ1000.samplerVolume = function(_channel, control, value, status) {
    const level = PioneerDDJ1000.readHighRes(status, control, value);
    if (level !== undefined) {
        PioneerDDJ1000.samplerGroups().forEach((group) => engine.setParameter(group, "volume", level));
    }
};

PioneerDDJ1000.samplerCue = function(_channel, _control, value) {
    if (!value) {
        return;
    }
    const on = engine.getValue("[Sampler1]", "pfl") ? 0 : 1;
    PioneerDDJ1000.samplerGroups().forEach((group) => engine.setValue(group, "pfl", on));
    PioneerDDJ1000.updateSamplerCueLed();
};

// ---------------------------------------------------------------------------
// SOUND COLOR FX (the decks' Quick Effects)
// ---------------------------------------------------------------------------

// The SOUND COLOR FX buttons latch in the unit, which sends each new state.
// An off for a button that is not the lit one is ignored.
PioneerDDJ1000.colorFxButton = function(_channel, control, value) {
    const which = (control & 0x03) + 1;
    if (value) {
        PioneerDDJ1000.colorFx = which;
    } else if (PioneerDDJ1000.colorFx === which) {
        PioneerDDJ1000.colorFx = 0;
    } else {
        return;
    }
    PioneerDDJ1000.applyColorFx();
};

// Notes 0x10-0x13 (the same state, if the unit reports it there).
PioneerDDJ1000.colorFxState = PioneerDDJ1000.colorFxButton;

// Each button loads its Quick Effect chain preset on every deck (settings
// colorFxPreset1-4; 0 keeps the decks' own). With colorFxNeedsButton the
// COLOR knobs do nothing until a button is lit; without it they act as the
// FILTER preset with no button lit.
PioneerDDJ1000.applyColorFx = function() {
    const which = PioneerDDJ1000.colorFx;
    const preset = PioneerDDJ1000.setting(`colorFxPreset${which || 4}`, which || 4);
    const needsButton = PioneerDDJ1000.setting("colorFxNeedsButton", true);
    const knobs = {};
    PioneerDDJ1000.decks.forEach((deck) => {
        const unit = `[QuickEffectRack1_${PioneerDDJ1000.group(deck)}]`;
        if (preset > 0 && preset < engine.getValue(unit, "num_chain_presets")
                && engine.getValue(unit, "loaded_chain_preset") !== preset) {
            knobs[unit] = engine.getValue(unit, "super1");
            engine.setValue(unit, "loaded_chain_preset", preset);
        }
        if (needsButton) {
            PioneerDDJ1000.override(unit, "enabled", which ? 1 : 0);
        }
    });
    // A preset sets the super knob to its own value as it loads; put each
    // deck's back to where its COLOR knob is once it has.
    if (Object.keys(knobs).length) {
        engine.beginTimer(PioneerDDJ1000.config.beatFxPresetLoadMs, () => {
            Object.keys(knobs).forEach((unit) => engine.setValue(unit, "super1", knobs[unit]));
        }, true);
    }
    PioneerDDJ1000.updateColorFxLeds();
};

PioneerDDJ1000.updateColorFxLeds = function() {
    const mixer = PioneerDDJ1000.midiStatus.mixer;
    for (let i = 0; i < 4; i++) {
        PioneerDDJ1000.led(mixer, PioneerDDJ1000.mixerNote.colorFx + i, PioneerDDJ1000.colorFx === i + 1);
        PioneerDDJ1000.led(mixer, PioneerDDJ1000.mixerNote.colorFxShift + i, PioneerDDJ1000.colorFx === i + 1);
    }
};

// ---------------------------------------------------------------------------
// BEAT FX (effect unit 1)
// ---------------------------------------------------------------------------

PioneerDDJ1000.beatFxUnit = "[EffectRack1_EffectUnit1]";

PioneerDDJ1000.beatFxLed = function(note, on) {
    PioneerDDJ1000.led(PioneerDDJ1000.midiStatus.beatFx, note, on);
};

PioneerDDJ1000.rollType = function() {
    const name = PioneerDDJ1000.beatFxPositions[PioneerDDJ1000.beatFx.position];
    if (name === "SLIP ROLL") {
        return "slip";
    }
    return name === "ROLL" ? "loop" : null;
};

// The BEAT < / > list of the selected effect (LOW CUT ECHO's until FX SELECT
// is first moved) and the index of its current value.
PioneerDDJ1000.beatFxParam = function() {
    const fx = PioneerDDJ1000.beatFx;
    const position = fx.position === null ? 0 : fx.position;
    const param = PioneerDDJ1000.beatFxParams[PioneerDDJ1000.beatFxPositions[position]];
    if (fx.paramIndex[position] === undefined) {
        fx.paramIndex[position] = param.values.indexOf(param.start);
    }
    return {param: param, position: position, index: fx.paramIndex[position]};
};

// The current BEAT < / > value as the FX screen shows it.
PioneerDDJ1000.beatText = function() {
    const current = PioneerDDJ1000.beatFxParam();
    return current.param.values[current.index];
};

// The BEAT < / > value sets parameter 1 of the chain's first effect: Echo's
// time, Flanger's speed, Phaser's period (all in beats), Reverb's decay or
// Pitch shift's pitch. Values past Mixxx's range are clamped; signs are
// dropped.
PioneerDDJ1000.beatFxParamKind = {
    "LOW CUT ECHO": "echo", "ECHO": "echo", "MT DELAY": "echo", "SPIRAL": "echo", "TRANS": "echo",
    "REVERB": "reverb",
    "ENIGMA JET": "flanger", "FLANGER": "flanger", "MOBIUS TRI": "flanger",
    "PHASER": "phaser", "MOBIUS SAW": "phaser",
    "PITCH": "pitch",
};

PioneerDDJ1000.applyBeatFxParam = function() {
    PioneerDDJ1000.beatFx.tapDeckBpm = PioneerDDJ1000.fxDeckBpm();
    const current = PioneerDDJ1000.beatFxParam();
    const kind = PioneerDDJ1000.beatFxParamKind[PioneerDDJ1000.beatFxPositions[current.position]];
    const text = current.param.values[current.index];
    let value;
    if (kind === "reverb" || kind === "pitch") {
        const percent = parseFloat(text);
        // Pitch shift is 2^pitch: +100 % is one octave up, -50 % one down.
        value = kind === "reverb" ? percent / 100 : Math.log2(1 + percent / 100);
    } else {
        const range = {echo: [1 / 16, 2], flanger: [1 / 4, 32], phaser: [1 / 16, 4]}[kind];
        if (!range) {
            return;
        }
        let beats = Math.abs(PioneerDDJ1000.beatValue());
        const fx = PioneerDDJ1000.beatFx;
        const deckBpm = fx.tapDeckBpm;
        if (fx.tapBpm !== null && deckBpm > 0) {
            // Mixxx counts these beats at the deck's tempo.
            beats *= deckBpm / fx.tapBpm;
        }
        value = PioneerDDJ1000.clamp(beats, range[0], range[1]);
    }
    engine.setValue("[EffectRack1_EffectUnit1_Effect1]", "parameter1", value);
};

// The current value in beats, for SLIP ROLL and ROLL ("1/16" -> 0.0625).
PioneerDDJ1000.beatValue = function() {
    const [num, den] = PioneerDDJ1000.beatText().split("/").map(Number);
    return den ? num / den : num;
};

// CH SELECT: route effect unit 1 to the selected source alone. MIC is
// Mixxx's microphone channels.
PioneerDDJ1000.routeBeatFx = function(target) {
    let routed;
    if (typeof target === "number") {
        routed = [PioneerDDJ1000.group(target)];
    } else if (target === "master") {
        routed = ["[Master]"];
    } else if (target === "mic") {
        routed = PioneerDDJ1000.microphoneGroups();
    } else {
        routed = PioneerDDJ1000.samplerGroups();
    }
    PioneerDDJ1000.routingGroups().forEach((group) => {
        PioneerDDJ1000.override(PioneerDDJ1000.beatFxUnit, `group_${group}_enable`, routed.includes(group) ? 1 : 0);
    });
};

// The decks a roll plays on: the decks effect unit 1 is routed to, or every
// playing deck when it is routed to Main.
PioneerDDJ1000.rollDecks = function() {
    const unit = PioneerDDJ1000.beatFxUnit;
    const onMain = engine.getValue(unit, "group_[Master]_enable") > 0;
    return PioneerDDJ1000.decks.filter((deck) => {
        const group = PioneerDDJ1000.group(deck);
        return onMain ? engine.getValue(group, "play") > 0 : engine.getValue(unit, `group_${group}_enable`) > 0;
    });
};

// FX SELECT: position N loads effect unit 1's chain preset N (the order is
// set in Preferences > Effects); SLIP ROLL and ROLL use the deck's loops.
// Preset 0 is always Mixxx's empty "---" preset, so LOW CUT ECHO loads the
// first preset of the list.
PioneerDDJ1000.beatFxSelect = function(_channel, control, value) {
    const position = control - PioneerDDJ1000.beatFxNote.select;
    if (!value || position === PioneerDDJ1000.beatFx.position) {
        return;
    }
    PioneerDDJ1000.ignoreBeatFxState();
    const wasOn = PioneerDDJ1000.beatFx.on;
    PioneerDDJ1000.setBeatFx(false, false);
    PioneerDDJ1000.beatFx.position = position;
    if (!PioneerDDJ1000.rollType()) {
        const preset = PioneerDDJ1000.beatFxPositions
            .slice(0, position + 1)
            .filter((name) => name !== "SLIP ROLL" && name !== "ROLL").length;
        if (preset < engine.getValue(PioneerDDJ1000.beatFxUnit, "num_chain_presets")) {
            engine.setValue(PioneerDDJ1000.beatFxUnit, "loaded_chain_preset", preset);
            // The preset loads its own parameter values a moment later; put
            // this effect's BEAT value back once it has.
            engine.beginTimer(PioneerDDJ1000.config.beatFxPresetLoadMs, PioneerDDJ1000.applyBeatFxParam, true);
        }
    }
    PioneerDDJ1000.setBeatFx(wasOn, false);
};

// CH SELECT: CH1-CH4, MASTER, MIC, SAMPLER.
PioneerDDJ1000.beatFxChannel = function(_channel, control, value) {
    const target = [1, 2, 3, 4, "master", "mic", "sampler"][control - PioneerDDJ1000.beatFxNote.channel];
    if (!value || target === undefined) {
        return;
    }
    const wasOn = PioneerDDJ1000.beatFx.on;
    PioneerDDJ1000.setBeatFx(false, false);
    PioneerDDJ1000.beatFx.target = target;
    PioneerDDJ1000.routeBeatFx(target);
    PioneerDDJ1000.setBeatFx(wasOn, false);
};

PioneerDDJ1000.beatFxLevel = function(_channel, control, value, status) {
    const level = PioneerDDJ1000.readHighRes(status, control, value);
    if (level !== undefined) {
        PioneerDDJ1000.beatFx.levelMoved = true;
        engine.setParameter(PioneerDDJ1000.beatFxUnit, "mix", level);
    }
};

PioneerDDJ1000.beatFxOn = function(_channel, _control, value) {
    if (value) {
        PioneerDDJ1000.setBeatFx(!PioneerDDJ1000.beatFx.on);
    }
};

PioneerDDJ1000.ignoreBeatFxState = function() {
    const fx = PioneerDDJ1000.beatFx;
    fx.ignoreStateUntil = Date.now() + PioneerDDJ1000.config.beatFxStateGlitchMs +
        PioneerDDJ1000.config.displayIntervalMs * (fx.screenQueue.length + 1);
};

// BEAT FX ON/OFF as the unit latched it. The unit lights the button itself.
PioneerDDJ1000.beatFxState = function(_channel, _control, value) {
    const fx = PioneerDDJ1000.beatFx;
    if (Date.now() < fx.ignoreStateUntil) {
        fx.resyncState = true;
        return;
    }
    PioneerDDJ1000.sent[`${PioneerDDJ1000.midiStatus.beatFx}:${PioneerDDJ1000.beatFxNote.state}`] = value > 0 ? 0x7F : 0x00;
    if ((value > 0) !== PioneerDDJ1000.beatFx.on) {
        PioneerDDJ1000.setBeatFx(value > 0);
    }
};

// The unit reports FX SELECT, CH SELECT and LEVEL/DEPTH only once moved.
// Until then, where effect unit 1 would be silent, load the first chain
// preset, route it to Main and set the mix halfway.
PioneerDDJ1000.prepareBeatFx = function() {
    const fx = PioneerDDJ1000.beatFx;
    const unit = PioneerDDJ1000.beatFxUnit;
    if (fx.position === null && engine.getValue(unit, "num_chain_presets") > 1) {
        const slots = PioneerDDJ1000.numberedGroups(engine.getValue(unit, "num_effectslots"),
            (i) => `[EffectRack1_EffectUnit1_Effect${i}]`);
        if (!slots.some((slot) => engine.getValue(slot, "loaded") > 0)) {
            engine.setValue(unit, "loaded_chain_preset", 1);
        }
    }
    if (fx.target === null
            && !PioneerDDJ1000.routingGroups().some((group) => engine.getValue(unit, `group_${group}_enable`) > 0)) {
        PioneerDDJ1000.routeBeatFx("master");
    }
    if (!fx.levelMoved && engine.getValue(unit, "mix") === 0) {
        PioneerDDJ1000.override(unit, "mix", 0.5);
    }
};

// Chain presets do not store the effects' own switches.
PioneerDDJ1000.enableBeatFxSlots = function() {
    const unit = PioneerDDJ1000.beatFxUnit;
    PioneerDDJ1000.numberedGroups(engine.getValue(unit, "num_effectslots"),
        (i) => `[EffectRack1_EffectUnit1_Effect${i}]`)
        .forEach((slot) => PioneerDDJ1000.override(slot, "enabled", 1));
};

// The unit takes the BEAT FX ON/OFF light as its state, so light is false
// for a brief off and on. tail: an echo or reverb switched off rings out.
PioneerDDJ1000.setBeatFx = function(on, light = true, tail = light) {
    const fx = PioneerDDJ1000.beatFx;
    const roll = PioneerDDJ1000.rollType();
    const wasOn = fx.on;
    PioneerDDJ1000.endBeatFxTail(false);
    if (on) {
        PioneerDDJ1000.prepareBeatFx();
        PioneerDDJ1000.enableBeatFxSlots();
    }
    fx.rolling.forEach((deck) => PioneerDDJ1000.stopRoll(deck, fx.rollSlip));
    fx.rolling = [];
    if (roll && on) {
        fx.rollSlip = roll === "slip";
        fx.rolling = PioneerDDJ1000.rollDecks();
        fx.rolling.forEach((deck) => PioneerDDJ1000.startRoll(deck, PioneerDDJ1000.beatValue(), fx.rollSlip));
    }
    fx.on = on;
    if (on || !wasOn || !tail || roll || !PioneerDDJ1000.startBeatFxTail()) {
        engine.setValue(PioneerDDJ1000.beatFxUnit, "enabled", on && !roll ? 1 : 0);
    }
    if (light) {
        PioneerDDJ1000.beatFxLed(PioneerDDJ1000.beatFxNote.state, on);
    }
};

PioneerDDJ1000.startRoll = function(deck, beats, slip) {
    const group = PioneerDDJ1000.group(deck);
    engine.setValue(group, "beatloop_size", beats);
    engine.setValue(group, slip ? "beatlooproll_activate" : "beatloop_activate", 1);
};

PioneerDDJ1000.stopRoll = function(deck, slip) {
    engine.setValue(PioneerDDJ1000.group(deck), slip ? "beatlooproll_activate" : "loop_enabled", 0);
};

// BEAT FX OFF on an echo or reverb: its SEND (parameter4 of Mixxx's Echo
// and Reverb) goes to 0 and the unit stays on while the tail rings out. The
// chain's other effects are switched off meanwhile. Returns false when the
// effect has no tail.
PioneerDDJ1000.beatFxTailEffects = ["LOW CUT ECHO", "ECHO", "MT DELAY", "SPIRAL", "REVERB"];
PioneerDDJ1000.beatFxTail = null;

PioneerDDJ1000.startBeatFxTail = function() {
    const fx = PioneerDDJ1000.beatFx;
    const unit = PioneerDDJ1000.beatFxUnit;
    const name = fx.position === null ? null : PioneerDDJ1000.beatFxPositions[fx.position];
    if (!PioneerDDJ1000.beatFxTailEffects.includes(name) || !engine.getValue(unit, "enabled")) {
        return false;
    }
    const slots = PioneerDDJ1000.numberedGroups(engine.getValue(unit, "num_effectslots"),
        (i) => `[EffectRack1_EffectUnit1_Effect${i}]`)
        .filter((slot) => engine.getValue(slot, "loaded") > 0);
    const ringing = slots.filter((slot) => engine.getValue(slot, "num_parameters") > 3);
    if (!ringing.length) {
        return false;
    }
    const sends = {};
    ringing.forEach((slot) => {
        sends[slot] = engine.getValue(slot, "parameter4");
        engine.setValue(slot, "parameter4", 0);
    });
    const muted = slots.filter((slot) => !ringing.includes(slot) && engine.getValue(slot, "enabled") > 0);
    muted.forEach((slot) => engine.setValue(slot, "enabled", 0));
    const cfg = PioneerDDJ1000.config;
    const bpm = PioneerDDJ1000.fxDeckBpm() || 120;
    const ms = Math.max(cfg.beatFxTailMinMs, cfg.beatFxTailBeats * 60000 / bpm);
    PioneerDDJ1000.beatFxTail = {
        sends: sends,
        muted: muted,
        timer: engine.beginTimer(ms, () => {
            PioneerDDJ1000.beatFxTail.timer = 0;
            PioneerDDJ1000.endBeatFxTail();
        }, true),
    };
    return true;
};

// End a ringing Beat FX tail: put SEND back and, unless off is false (BEAT
// FX is being switched on or over), switch effect unit 1 off.
PioneerDDJ1000.endBeatFxTail = function(off = true) {
    const tail = PioneerDDJ1000.beatFxTail;
    if (!tail) {
        return;
    }
    PioneerDDJ1000.beatFxTail = null;
    if (tail.timer) {
        engine.stopTimer(tail.timer);
    }
    if (off) {
        engine.setValue(PioneerDDJ1000.beatFxUnit, "enabled", 0);
    }
    Object.keys(tail.sends).forEach((slot) => engine.setValue(slot, "parameter4", tail.sends[slot]));
    tail.muted.forEach((slot) => engine.setValue(slot, "enabled", 1));
};

// SHIFT + BEAT FX ON/OFF: RELEASE FX switches the Beat FX off. With CH SELECT
// on one deck (CH1-CH4) that deck also stops with a vinyl brake; MASTER, MIC
// and SAMPLER never stop a deck.
PioneerDDJ1000.releaseFx = function(_channel, _control, value) {
    PioneerDDJ1000.beatFxLed(PioneerDDJ1000.beatFxNote.release, value > 0);
    if (value) {
        const target = PioneerDDJ1000.beatFx.target;
        PioneerDDJ1000.setBeatFx(false, true, false);
        if (typeof target === "number") {
            engine.brake(target, true);
        }
    }
};

// BEAT < / >: the beat value on the FX screen, and with it the roll length or
// the first effect's first parameter (its time for echo, flanger, phaser and
// similar effects).
PioneerDDJ1000.beatStep = function(direction, note) {
    return function(_channel, _control, value) {
        PioneerDDJ1000.beatFxLed(note, value > 0);
        if (!value) {
            return;
        }
        const current = PioneerDDJ1000.beatFxParam();
        const index = PioneerDDJ1000.clamp(current.index + direction, 0, current.param.values.length - 1);
        if (index === current.index) {
            return;
        }
        PioneerDDJ1000.beatFx.paramIndex[current.position] = index;
        if (PioneerDDJ1000.rollType()) {
            PioneerDDJ1000.beatFx.rolling.forEach((deck) => {
                engine.setValue(PioneerDDJ1000.group(deck), "beatloop_size", PioneerDDJ1000.beatValue());
            });
        } else {
            PioneerDDJ1000.applyBeatFxParam();
        }
    };
};

PioneerDDJ1000.beatDown = PioneerDDJ1000.beatStep(-1, PioneerDDJ1000.beatFxNote.beatDown);
PioneerDDJ1000.beatUp = PioneerDDJ1000.beatStep(1, PioneerDDJ1000.beatFxNote.beatUp);

// The FX screen shows the BPM of the CH SELECT deck; for MASTER, MIC and
// SAMPLER that of the sync leader, else the first playing deck. 0 if none.
PioneerDDJ1000.fxDeckBpm = function() {
    const deck = PioneerDDJ1000.fxBpmDeck();
    return deck ? engine.getValue(PioneerDDJ1000.group(deck), "bpm") : 0;
};

PioneerDDJ1000.fxBpmDeck = function() {
    const target = PioneerDDJ1000.beatFx.target;
    if (typeof target === "number") {
        return target;
    }
    const decks = PioneerDDJ1000.decks;
    return decks.find((deck) => engine.getValue(PioneerDDJ1000.group(deck), "sync_leader") > 0)
        || decks.find((deck) => engine.getValue(PioneerDDJ1000.group(deck), "play") > 0)
        || null;
};

// The unit keeps only the last of several FX screen messages sent together,
// so they go out one per tick. It redraws the beat value only after a name,
// so a beat change resends the name.
PioneerDDJ1000.updateFxScreen = function() {
    const fx = PioneerDDJ1000.beatFx;
    const queued = fx.screenQueue.shift();
    if (queued) {
        PioneerDDJ1000.jogSend(queued);
        return;
    }
    if (fx.resyncState && Date.now() >= fx.ignoreStateUntil) {
        fx.resyncState = false;
        PioneerDDJ1000.send(PioneerDDJ1000.midiStatus.beatFx, PioneerDDJ1000.beatFxNote.state, fx.on ? 0x7F : 0x00, true);
    }
    const screen = fx.screen;
    const name = fx.position === null ? null : PioneerDDJ1000.beatFxPositions[fx.position];
    const deckBpm = PioneerDDJ1000.fxDeckBpm();
    if (fx.tapBpm !== null && !PioneerDDJ1000.rollType() &&
        Math.abs(deckBpm - (fx.tapDeckBpm || 0)) > 0.01) {
        PioneerDDJ1000.applyBeatFxParam();
    }
    const bpm = fx.tapBpm !== null ? fx.tapBpm : deckBpm;
    const value = Math.round((bpm > 0 ? bpm : 120) * 100);
    const beat = PioneerDDJ1000.beatText();
    const tap = fx.tapBpm !== null;
    const nameChanged = name !== null && name !== screen.name;
    const beatChanged = beat !== screen.beat;
    if (!nameChanged && !beatChanged && value === screen.bpm && tap === screen.tap) {
        return;
    }
    if ((nameChanged || beatChanged) && name !== null) {
        screen.name = name;
        fx.screenQueue.push(DDJ1000Jog.buildFxName(name));
        PioneerDDJ1000.ignoreBeatFxState();
    }
    screen.beat = beat;
    screen.bpm = value;
    screen.tap = tap;
    fx.screenQueue.push(DDJ1000Jog.buildFxBeat(beat));
    fx.screenQueue.push(DDJ1000Jog.buildFxBpm(value / 100, tap));
    PioneerDDJ1000.jogSend(fx.screenQueue.shift());
};

// SHIFT + BEAT < / >: AUTO and TAP. Mixxx effects follow the deck's tempo,
// so with a tapped BPM their beat values are scaled to it.
PioneerDDJ1000.beatAuto = function(_channel, _control, value) {
    PioneerDDJ1000.beatFxLed(PioneerDDJ1000.beatFxNote.auto, value > 0);
    const fx = PioneerDDJ1000.beatFx;
    if (value && fx.tapBpm !== null) {
        fx.tapBpm = null;
        fx.taps = [];
        PioneerDDJ1000.applyBeatFxParam();
    }
};

PioneerDDJ1000.beatTap = function(_channel, _control, value) {
    PioneerDDJ1000.beatFxLed(PioneerDDJ1000.beatFxNote.tap, value > 0);
    if (!value) {
        return;
    }
    const fx = PioneerDDJ1000.beatFx;
    const now = Date.now();
    const last = fx.taps[fx.taps.length - 1];
    if (last === undefined || now - last > PioneerDDJ1000.config.tapResetMs) {
        fx.taps = [];
    }
    fx.taps.push(now);
    fx.taps = fx.taps.slice(-(PioneerDDJ1000.config.tapAverage + 1));
    if (fx.taps.length < 2) {
        return;
    }
    const interval = (fx.taps[fx.taps.length - 1] - fx.taps[0]) / (fx.taps.length - 1);
    fx.tapBpm = PioneerDDJ1000.clamp(60000 / interval, 20, 999);
    PioneerDDJ1000.applyBeatFxParam();
};

// ---------------------------------------------------------------------------
// Performance pads: modes and pages
// ---------------------------------------------------------------------------

PioneerDDJ1000.padMode = function(_channel, control, value, _status, group) {
    const mode = PioneerDDJ1000.modeButtons.indexOf(control);
    if (value && mode >= 0) {
        const deck = PioneerDDJ1000.deckFromGroup(group);
        PioneerDDJ1000.deck[deck].mode = mode;
        PioneerDDJ1000.updateModeLeds(deck);
    }
};

// PAGE < / >. In BEAT JUMP and KEY SHIFT they step through their pages; in
// SAMPLER they change the bank.
PioneerDDJ1000.page = function(notes, direction) {
    return function(_channel, control, value, _status, group) {
        const mode = notes.indexOf(control);
        if (!value || mode < 0) {
            return;
        }
        const deck = PioneerDDJ1000.deckFromGroup(group);
        const state = PioneerDDJ1000.deck[deck];
        state.mode = mode;
        if (mode === PioneerDDJ1000.mode.beatJump) {
            state.jumpPage = PioneerDDJ1000.clamp(state.jumpPage + direction, 1, PioneerDDJ1000.beatJumpPages.length);
        } else if (mode === PioneerDDJ1000.mode.keyShift) {
            state.keyPage = PioneerDDJ1000.clamp(state.keyPage + direction, 0, PioneerDDJ1000.keyShiftPages.length - 1);
            PioneerDDJ1000.renderMode(deck, mode);
        } else if (mode === PioneerDDJ1000.mode.sampler) {
            PioneerDDJ1000.stepSamplerBank(deck, direction);
        } else {
            state.page[mode] = direction > 0 ? 2 : 1;
        }
        PioneerDDJ1000.updateModeLeds(deck);
    };
};

PioneerDDJ1000.pagePrev = PioneerDDJ1000.page(PioneerDDJ1000.pagePrevNotes, -1);
PioneerDDJ1000.pageNext = PioneerDDJ1000.page(PioneerDDJ1000.pageNextNotes, 1);

// SHIFT + PAGE < / > changes the sampler bank in every mode.
PioneerDDJ1000.bankStep = function(direction) {
    return function(_channel, _control, value, _status, group) {
        if (value) {
            PioneerDDJ1000.stepSamplerBank(PioneerDDJ1000.deckFromGroup(group), direction);
        }
    };
};

PioneerDDJ1000.bankPrev = PioneerDDJ1000.bankStep(-1);
PioneerDDJ1000.bankNext = PioneerDDJ1000.bankStep(1);

// Banks of 8 samplers that exist in Mixxx.
PioneerDDJ1000.samplerBankCount = () =>
    PioneerDDJ1000.clamp(Math.ceil(PioneerDDJ1000.numSamplers() / 8), 1, PioneerDDJ1000.config.samplerBanks);

PioneerDDJ1000.stepSamplerBank = function(deck, direction) {
    const state = PioneerDDJ1000.deck[deck];
    state.samplerBank = PioneerDDJ1000.clamp(state.samplerBank + direction, 0, PioneerDDJ1000.samplerBankCount() - 1);
    PioneerDDJ1000.renderMode(deck, PioneerDDJ1000.mode.sampler);
};

PioneerDDJ1000.updateModeLeds = function(deck) {
    const state = PioneerDDJ1000.deck[deck];
    if (!state) {
        return;
    }
    // Lighting a mode button tells the unit to switch to that mode, so only
    // the active mode is lit, never blinked; PAGE lights are left to the unit.
    PioneerDDJ1000.modeButtons.forEach((note, mode) => {
        PioneerDDJ1000.deckLed(deck, note, mode === state.mode);
    });
};

// ---------------------------------------------------------------------------
// Performance pads: what a press does
// ---------------------------------------------------------------------------

// Pads: note = mode * 16 + (page - 1) * 8 + pad; SHIFT uses the next channel.
PioneerDDJ1000.pad = function(_channel, control, value, status) {
    const channelOffset = (status & 0x0F) - (PioneerDDJ1000.midiStatus.pads & 0x0F);
    const deck = (channelOffset >> 1) + 1;
    const shifted = (channelOffset & 1) === 1;
    const mode = control >> 4;
    const page = control & 0x08 ? 2 : 1;
    const pad = control & 0x07;
    const state = PioneerDDJ1000.deck[deck];

    // The unit changes mode by itself; a pad of another mode means it did.
    if (state.mode !== mode) {
        state.mode = mode;
        PioneerDDJ1000.updateModeLeds(deck);
    }
    state.pressed[mode] = state.pressed[mode] || {};
    state.pressed[mode][pad] = value > 0;
    PioneerDDJ1000.padActions[mode](deck, page, pad, value, shifted);
    PioneerDDJ1000.renderMode(deck, mode);
};

PioneerDDJ1000.padActions = {
    [PioneerDDJ1000.mode.hotCue]: (deck, page, pad, value, shifted) =>
        PioneerDDJ1000.padHotCue(deck, pad + 1 + (page - 1) * 8, value, shifted),
    [PioneerDDJ1000.mode.padFx1]: (deck, page, pad, value, shifted) => {
        PioneerDDJ1000.padEffect(deck, PioneerDDJ1000.padFx[PioneerDDJ1000.mode.padFx1][page - 1][pad], value);
        if (value > 0 && (pad === 3 || pad === 7)) {
            const note = shifted ? PioneerDDJ1000.unitNote.padFxFlashShift : PioneerDDJ1000.unitNote.padFxFlash;
            PioneerDDJ1000.send(PioneerDDJ1000.midiStatus.unit, note, 0x7F, true);
        }
    },
    [PioneerDDJ1000.mode.padFx2]: (deck, page, pad, value) =>
        PioneerDDJ1000.padEffect(deck, PioneerDDJ1000.padFx[PioneerDDJ1000.mode.padFx2][page - 1][pad], value),
    [PioneerDDJ1000.mode.beatJump]: (deck, page, pad, value) =>
        PioneerDDJ1000.padBeatJump(deck, pad, value),
    [PioneerDDJ1000.mode.sampler]: (deck, page, pad, value, shifted) =>
        PioneerDDJ1000.padSampler(PioneerDDJ1000.deck[deck].samplerBank * 8 + pad + 1, value, shifted),
    [PioneerDDJ1000.mode.keyboard]: (deck, page, pad, value, shifted) =>
        PioneerDDJ1000.padKeyboard(deck, PioneerDDJ1000.semitones[page - 1][pad], pad, value, shifted),
    [PioneerDDJ1000.mode.beatLoop]: (deck, page, pad, value, shifted) =>
        PioneerDDJ1000.padBeatLoop(deck, PioneerDDJ1000.beatLoopBeats[page - 1][pad], value && !shifted),
    [PioneerDDJ1000.mode.keyShift]: (deck, page, pad, value) =>
        PioneerDDJ1000.padKeyShift(deck, PioneerDDJ1000.keyShiftPad(deck, pad), value),
};

PioneerDDJ1000.padHotCue = function(deck, number, value, shifted) {
    const group = PioneerDDJ1000.group(deck);
    if (value && !shifted) {
        PioneerDDJ1000.deck[deck].cuePinned = false;
    }
    if (shifted) {
        if (value) {
            engine.setValue(group, `hotcue_${number}_clear`, 1);
        }
        return;
    }
    const state = PioneerDDJ1000.deck[deck];
    state.loopCuePressed = state.loopCuePressed || {};
    // A saved loop on a playing deck restarts from its start instead of
    // toggling.
    if (value && engine.getValue(group, "play")
            && engine.getValue(group, `hotcue_${number}_status`) > 0
            && engine.getValue(group, `hotcue_${number}_type`) === 4) {
        engine.setValue(group, `hotcue_${number}_gotoandloop`, 1);
        state.loopCuePressed[number] = true;
        state.keyboardCue = number;
        return;
    }
    if (!value && state.loopCuePressed[number]) {
        delete state.loopCuePressed[number];
        return;
    }
    // A new hot cue gets a random colour.
    const empty = value && !engine.getValue(group, `hotcue_${number}_status`);
    engine.setValue(group, `hotcue_${number}_activate`, value ? 1 : 0);
    if (empty && engine.getValue(group, `hotcue_${number}_status`)
            && engine.getValue(group, `hotcue_${number}_type`) !== 4) {
        engine.setValue(group, `hotcue_${number}_color`, DDJ1000Jog.newHotCueRgb());
    }
    if (value) {
        state.keyboardCue = number;
    }
};

// PAD FX (see PioneerDDJ1000.padFx). Each acts only while its pad is held and
// leaves the deck or effect unit as it found it when the pad is released.
PioneerDDJ1000.padEffect = function(deck, entry, value) {
    if (entry.roll !== undefined) {
        const group = PioneerDDJ1000.group(deck);
        if (entry.reverse && !value) {
            engine.setValue(group, "reverse", 0);
        }
        PioneerDDJ1000.padRoll(deck, entry.roll, value);
        if (entry.reverse && value) {
            engine.setValue(group, "reverse", 1);
        }
    } else if (entry.brake || entry.spinback) {
        PioneerDDJ1000.padTrick(deck, entry.spinback, value);
    } else if (entry.reverse) {
        // Mixxx's slip reverse returns to where the track would have been.
        engine.setValue(PioneerDDJ1000.group(deck), "reverseroll", value ? 1 : 0);
    } else if (entry.preset) {
        PioneerDDJ1000.padPreset(deck, entry, value);
    } else if (value) {
        PioneerDDJ1000.holdUnit(deck, entry.unit, entry.slot);
    } else {
        PioneerDDJ1000.releaseUnit(entry.unit);
    }
};

// A slip loop roll while held.
PioneerDDJ1000.padRoll = function(deck, beats, value) {
    if (value) {
        PioneerDDJ1000.startRoll(deck, beats, true);
    } else {
        PioneerDDJ1000.stopRoll(deck, true);
    }
};

// Vinyl brake or backspin while held, with slip, so a playing deck carries on
// where it would have been. With several such pads held the newest plays.
PioneerDDJ1000.padTrick = function(deck, spinback, value) {
    const group = PioneerDDJ1000.group(deck);
    const state = PioneerDDJ1000.deck[deck];
    const run = function(backspin, on) {
        if (backspin) {
            engine.spinback(deck, on);
        } else {
            engine.brake(deck, on);
        }
    };
    const held = state.heldTricks;
    if (value) {
        if (!state.trickRestore) {
            state.trickRestore = {
                play: engine.getValue(group, "play"),
            };
        }
        engine.setValue(group, "slip_enabled", 1);
        held.push(spinback);
        run(spinback, true);
        return;
    }
    const index = held.lastIndexOf(spinback);
    if (index !== -1) {
        held.splice(index, 1);
    }
    if (held.length) {
        if (index === held.length) {
            run(spinback, false);
            run(held[held.length - 1], true);
        }
        return;
    }
    run(spinback, false);
    if (state.trickRestore) {
        // Play first: switching slip off then jumps to the slip position.
        if (state.trickRestore.play) {
            engine.setValue(group, "play", 1);
        }
        if (state.slipMode) {
            PioneerDDJ1000.slipReturn(deck);
        } else {
            engine.setValue(group, "slip_enabled", 0);
        }
        state.trickRestore = null;
    }
};

// Hold an effect unit, or one effect of it (slot), on this deck alone.
// Everything changed here is saved and put back by releaseUnit().
PioneerDDJ1000.holdUnit = function(deck, unitNumber, slot) {
    const unit = `[EffectRack1_EffectUnit${unitNumber}]`;
    const deckGroup = PioneerDDJ1000.group(deck);
    if (PioneerDDJ1000.heldUnits[unitNumber]) {
        PioneerDDJ1000.releaseUnit(unitNumber);
    }
    const saved = {enabled: engine.getValue(unit, "enabled"), routing: {}, slots: {}};
    PioneerDDJ1000.routingGroups().forEach((group) => {
        const key = `group_${group}_enable`;
        saved.routing[key] = engine.getValue(unit, key);
        engine.setValue(unit, key, group === deckGroup ? 1 : 0);
    });
    if (slot) {
        for (let i = 1; i <= 3; i++) {
            const slotGroup = `[EffectRack1_EffectUnit${unitNumber}_Effect${i}]`;
            saved.slots[slotGroup] = engine.getValue(slotGroup, "enabled");
            engine.setValue(slotGroup, "enabled", i === slot ? 1 : 0);
        }
    }
    PioneerDDJ1000.heldUnits[unitNumber] = saved;
    engine.setValue(unit, "enabled", 1);
};

PioneerDDJ1000.releaseUnit = function(unitNumber) {
    const saved = PioneerDDJ1000.heldUnits[unitNumber];
    if (!saved) {
        return;
    }
    const unit = `[EffectRack1_EffectUnit${unitNumber}]`;
    if (saved.mix !== undefined) {
        engine.setValue(unit, "mix", saved.mix);
    }
    engine.setValue(unit, "enabled", saved.enabled);
    Object.keys(saved.routing).forEach((key) => engine.setValue(unit, key, saved.routing[key]));
    Object.keys(saved.slots).forEach((slotGroup) => engine.setValue(slotGroup, "enabled", saved.slots[slotGroup]));
    delete PioneerDDJ1000.heldUnits[unitNumber];
};

// A PAD FX chain preset on the PAD FX unit, this deck only, fully wet, while
// the pad is held. A release FX echo stops taking in sound when the pad is
// let go and rings out for releaseEchoBeats before the unit is put back.
PioneerDDJ1000.padPreset = function(deck, entry, value) {
    const number = PioneerDDJ1000.padFxUnit;
    const unit = `[EffectRack1_EffectUnit${number}]`;
    const echo = `[EffectRack1_EffectUnit${number}_Effect1]`;
    const send = "parameter4"; // the echo's SEND knob
    if (value) {
        PioneerDDJ1000.endReleaseTail();
        const preset = PioneerDDJ1000.padFxPresetFirst + PioneerDDJ1000.padFxPresets.indexOf(entry.preset);
        if (preset < engine.getValue(unit, "num_chain_presets")
                && engine.getValue(unit, "loaded_chain_preset") !== preset) {
            engine.setValue(unit, "loaded_chain_preset", preset);
        }
        if (entry.release) {
            engine.setValue(echo, send, 1);
        }
        Object.keys(entry.params || {}).forEach((key) => engine.setValue(echo, key, entry.params[key]));
        const mix = engine.getValue(unit, "mix");
        PioneerDDJ1000.holdUnit(deck, number);
        PioneerDDJ1000.heldUnits[number].mix = mix;
        engine.setValue(unit, "mix", 1);
        return;
    }
    if (!entry.release) {
        PioneerDDJ1000.releaseUnit(number);
        return;
    }
    engine.setValue(echo, send, 0);
    const bpm = engine.getValue(PioneerDDJ1000.group(deck), "bpm") || 120;
    const ms = Math.max(1000, PioneerDDJ1000.releaseEchoBeats * 60000 / bpm);
    PioneerDDJ1000.releaseTail = engine.beginTimer(ms, () => {
        PioneerDDJ1000.releaseTail = 0;
        PioneerDDJ1000.releaseUnit(number);
        engine.setValue(echo, send, 1);
    }, true);
};

PioneerDDJ1000.releaseTail = 0;

// Cut a ringing release echo short: another PAD FX preset needs the unit.
PioneerDDJ1000.endReleaseTail = function() {
    if (PioneerDDJ1000.releaseTail) {
        engine.stopTimer(PioneerDDJ1000.releaseTail);
        PioneerDDJ1000.releaseTail = 0;
        PioneerDDJ1000.releaseUnit(PioneerDDJ1000.padFxUnit);
        engine.setValue(`[EffectRack1_EffectUnit${PioneerDDJ1000.padFxUnit}_Effect1]`, "parameter4", 1);
    }
};

PioneerDDJ1000.padBeatJump = function(deck, pad, value) {
    if (value) {
        engine.setValue(PioneerDDJ1000.group(deck), "beatjump", PioneerDDJ1000.beatJumpBeats(deck, pad));
    }
};

// SAMPLER: play the slot from the start; SHIFT stops it; an empty slot loads
// the selected track. Pads past the last sampler do nothing.
PioneerDDJ1000.padSampler = function(number, value, shifted) {
    if (!value || number > PioneerDDJ1000.numSamplers()) {
        return;
    }
    const group = `[Sampler${number}]`;
    if (shifted) {
        engine.setValue(group, "cue_gotoandstop", 1);
    } else if (engine.getValue(group, "track_loaded")) {
        engine.setValue(group, "cue_gotoandplay", 1);
    } else {
        engine.setValue(group, "LoadSelectedTrack", 1);
    }
};

// KEYBOARD: play the chosen hot cue in another key; SHIFT + pad chooses the
// hot cue (1-8). Without that hot cue the CUE point is used.
PioneerDDJ1000.padKeyboard = function(deck, semitones, pad, value, shifted) {
    const group = PioneerDDJ1000.group(deck);
    const state = PioneerDDJ1000.deck[deck];
    if (shifted) {
        if (value) {
            state.keyboardCue = pad + 1;
        }
        return;
    }
    if (value) {
        engine.setValue(group, "pitch_adjust", semitones);
    }
    if (engine.getValue(group, `hotcue_${state.keyboardCue}_position`) >= 0) {
        engine.setValue(group, `hotcue_${state.keyboardCue}_activate`, value ? 1 : 0);
    } else if (value) {
        engine.setValue(group, "cue_gotoandplay", 1);
    }
};

// BEAT LOOP: a loop of that size; the lit pad again leaves it.
PioneerDDJ1000.padBeatLoop = function(deck, beats, pressed) {
    if (!pressed) {
        return;
    }
    const group = PioneerDDJ1000.group(deck);
    const sameSize = Math.abs(engine.getValue(group, "beatloop_size") - beats) < 1e-6;
    if (engine.getValue(group, "loop_enabled") && sameSize) {
        engine.setValue(group, "loop_enabled", 0);
    } else {
        engine.setValue(group, "beatloop_size", beats);
        engine.setValue(group, "beatloop_activate", 1);
    }
};

// KEY SHIFT: shift the key; the lit pad again returns to 0.
PioneerDDJ1000.padKeyShift = function(deck, semitones, value) {
    if (typeof semitones === "string") {
        engine.setValue(PioneerDDJ1000.group(deck), semitones, value ? 1 : 0);
    } else if (value && semitones !== null) {
        const group = PioneerDDJ1000.group(deck);
        const current = Math.round(engine.getValue(group, "pitch_adjust"));
        engine.setValue(group, "pitch_adjust", current === semitones ? 0 : semitones);
    }
};

// ---------------------------------------------------------------------------
// Performance pads: colours
// ---------------------------------------------------------------------------

// Send one pad's colour on both its channels (with and without SHIFT).
PioneerDDJ1000.renderPad = function(deck, mode, page, pad) {
    const state = PioneerDDJ1000.deck[deck];
    if (!state || !PioneerDDJ1000.opened) {
        return;
    }
    const note = mode * 16 + (page - 1) * 8 + pad;
    PioneerDDJ1000.padBlinks = false;
    const colour = PioneerDDJ1000.padColors[mode](deck, page, pad);
    if (PioneerDDJ1000.padBlinks) {
        state.blinking[note] = [mode, page, pad];
    } else {
        delete state.blinking[note];
    }
    PioneerDDJ1000.send(PioneerDDJ1000.padStatus(deck, false), note, colour);
    PioneerDDJ1000.send(PioneerDDJ1000.padStatus(deck, true), note, colour);
};

PioneerDDJ1000.renderMode = function(deck, mode) {
    for (let page = 1; page <= 2; page++) {
        for (let pad = 0; pad < 8; pad++) {
            PioneerDDJ1000.renderPad(deck, mode, page, pad);
        }
    }
};

PioneerDDJ1000.renderBlinkingPads = function(deck) {
    const blinking = PioneerDDJ1000.deck[deck].blinking;
    Object.keys(blinking).forEach((note) => {
        const [mode, page, pad] = blinking[note];
        PioneerDDJ1000.renderPad(deck, mode, page, pad);
    });
};

// Every pad of every deck: the modes on screen now, the rest from the timer.
PioneerDDJ1000.queueAllPads = function() {
    PioneerDDJ1000.padQueue = [];
    PioneerDDJ1000.decks.forEach((deck) => {
        const onScreen = PioneerDDJ1000.deck[deck].mode;
        PioneerDDJ1000.renderMode(deck, onScreen);
        for (let mode = 0; mode < 8; mode++) {
            if (mode !== onScreen) {
                PioneerDDJ1000.padQueue.push([deck, mode]);
            }
        }
    });
};

// A sampler changed: redraw its pad on the decks showing its bank.
PioneerDDJ1000.renderSamplerPad = function(number) {
    const bank = Math.floor((number - 1) / 8);
    const pad = (number - 1) % 8;
    PioneerDDJ1000.decks.forEach((deck) => {
        if (PioneerDDJ1000.deck[deck].samplerBank === bank) {
            PioneerDDJ1000.renderPad(deck, PioneerDDJ1000.mode.sampler, 1, pad);
            PioneerDDJ1000.renderPad(deck, PioneerDDJ1000.mode.sampler, 2, pad);
        }
    });
};

// A blinking colour: `on` on the blink, `off` in between. Marks the pad so
// the timer redraws it on every blink.
PioneerDDJ1000.blinkColor = function(on, off) {
    PioneerDDJ1000.padBlinks = true;
    return PioneerDDJ1000.blink ? on : off;
};

PioneerDDJ1000.isPressed = function(deck, mode, pad) {
    const pressed = PioneerDDJ1000.deck[deck].pressed[mode];
    return !!(pressed && pressed[pad]);
};

PioneerDDJ1000.hotCueColor = function(deck, number) {
    const group = PioneerDDJ1000.group(deck);
    const status = engine.getValue(group, `hotcue_${number}_status`);
    if (!status) {
        return PioneerDDJ1000.color.off;
    }
    // A saved loop lights orange and blinks while it runs.
    const type = engine.getValue(group, `hotcue_${number}_type`);
    const colour = DDJ1000Jog.hotCueColor(type, engine.getValue(group, `hotcue_${number}_color`));
    if (type === 4 && status === 2) {
        return PioneerDDJ1000.blinkColor(colour, PioneerDDJ1000.color.off);
    }
    return colour;
};

// Idle pads dim, held pads bright, as rekordbox does.
PioneerDDJ1000.padFxColor = function(deck, mode, page, pad) {
    const colour = PioneerDDJ1000.padFx[mode][page - 1][pad].color;
    return PioneerDDJ1000.isPressed(deck, mode, pad) ? colour : PioneerDDJ1000.dim(colour);
};

PioneerDDJ1000.dim = (colour) => colour + 64;

// Red and orange in a checkerboard, one colour per size; held pads bright.
PioneerDDJ1000.beatJumpPadColors = {idle: [106, 101, 101, 106], held: [42, 38, 38, 42]};

PioneerDDJ1000.beatJumpColor = function(deck, pad) {
    const held = PioneerDDJ1000.isPressed(deck, PioneerDDJ1000.mode.beatJump, pad);
    return PioneerDDJ1000.beatJumpPadColors[held ? "held" : "idle"][pad >> 1];
};

PioneerDDJ1000.samplerPadColors = {empty: 63, loaded: 109, playing: 45};

PioneerDDJ1000.samplerColor = function(deck, pad) {
    const c = PioneerDDJ1000.color;
    const number = PioneerDDJ1000.deck[deck].samplerBank * 8 + pad + 1;
    if (number > PioneerDDJ1000.numSamplers()) {
        return c.off;
    }
    const sampler = `[Sampler${number}]`;
    const colours = PioneerDDJ1000.samplerPadColors;
    if (!engine.getValue(sampler, "track_loaded")) {
        return colours.empty;
    }
    const pressed = PioneerDDJ1000.isPressed(deck, PioneerDDJ1000.mode.sampler, pad);
    return pressed || engine.getValue(sampler, "play") ? colours.playing : colours.loaded;
};

// KEYBOARD and KEY SHIFT: the current key shift is white, no shift yellow.
PioneerDDJ1000.semitoneColor = function(deck, mode, page, pad) {
    const c = PioneerDDJ1000.color;
    const semitones = PioneerDDJ1000.semitones[page - 1][pad];
    if (Math.round(engine.getValue(PioneerDDJ1000.group(deck), "pitch_adjust")) === semitones) {
        return c.white;
    }
    if (semitones === 0) {
        return c.yellow;
    }
    return mode === PioneerDDJ1000.mode.keyboard ? c.purple : c.pink;
};

// KEY SHIFT: up orange, down azure, the current shift blinking. KEY SYNC,
// KEY RESET and SEMITONE UP / DOWN dim, bright while held.
PioneerDDJ1000.keyShiftColor = function(deck, pad) {
    const c = PioneerDDJ1000.color;
    const entry = PioneerDDJ1000.keyShiftPad(deck, pad);
    if (entry === null) {
        return c.off;
    }
    if (typeof entry === "string") {
        const colour = {sync_key: c.green, reset_key: c.yellow}[entry] || c.amber;
        return PioneerDDJ1000.isPressed(deck, PioneerDDJ1000.mode.keyShift, pad) ? colour : PioneerDDJ1000.dim(colour);
    }
    const colour = entry < 0 ? 9 : 39;
    if (Math.round(engine.getValue(PioneerDDJ1000.group(deck), "pitch_adjust")) === entry) {
        return PioneerDDJ1000.blinkColor(colour, c.off);
    }
    return colour;
};

// Dim per page; the running loop's pad and a held pad bright.
PioneerDDJ1000.beatLoopPadColors = [36, 38];

PioneerDDJ1000.beatLoopColor = function(deck, page, pad) {
    const group = PioneerDDJ1000.group(deck);
    const beats = PioneerDDJ1000.beatLoopBeats[page - 1][pad];
    const active = engine.getValue(group, "loop_enabled")
        && Math.abs(engine.getValue(group, "beatloop_size") - beats) < 1e-6;
    const bright = active || PioneerDDJ1000.isPressed(deck, PioneerDDJ1000.mode.beatLoop, pad);
    const colour = PioneerDDJ1000.beatLoopPadColors[page - 1];
    return bright ? (page === 1 ? 37 : colour) : PioneerDDJ1000.dim(colour);
};

PioneerDDJ1000.padColors = {
    [PioneerDDJ1000.mode.hotCue]: (deck, page, pad) => PioneerDDJ1000.hotCueColor(deck, pad + 1 + (page - 1) * 8),
    [PioneerDDJ1000.mode.padFx1]: (deck, page, pad) =>
        PioneerDDJ1000.padFxColor(deck, PioneerDDJ1000.mode.padFx1, page, pad),
    [PioneerDDJ1000.mode.padFx2]: (deck, page, pad) =>
        PioneerDDJ1000.padFxColor(deck, PioneerDDJ1000.mode.padFx2, page, pad),
    [PioneerDDJ1000.mode.beatJump]: (deck, page, pad) => PioneerDDJ1000.beatJumpColor(deck, pad),
    [PioneerDDJ1000.mode.sampler]: (deck, page, pad) => PioneerDDJ1000.samplerColor(deck, pad),
    [PioneerDDJ1000.mode.keyboard]: (deck, page, pad) =>
        PioneerDDJ1000.semitoneColor(deck, PioneerDDJ1000.mode.keyboard, page, pad),
    [PioneerDDJ1000.mode.beatLoop]: (deck, page, pad) => PioneerDDJ1000.beatLoopColor(deck, page, pad),
    [PioneerDDJ1000.mode.keyShift]: (deck, page, pad) => PioneerDDJ1000.keyShiftColor(deck, pad),
};
