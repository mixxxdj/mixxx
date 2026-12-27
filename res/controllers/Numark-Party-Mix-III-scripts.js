// Numark Party Mix III (V10.1)
// Author: GRDN COLLECTIVE
// Stable release. Pad 4 = momentary 1/2 beat roll. Pad 5-8 = custom lights.
// Plain ASCII only.

var NumarkPartyMix = (function() {

    var that = {};

    var FLASH_DELAY = 200;
    var USE_FLASH = false;
    var USE_SAMPLE_BANK = true;
    var USE_LED_SYSEX = true;
    var USE_PARTY_LIGHTS = true;
    var USE_DEBUG_PRINT = true;

    // ==========================================================
    //  PARTY LIGHT TUNING
    // ==========================================================
    var PARTY_LIGHT_VU_TIMER_MS = 20;

    var PARTY_LIGHT_FADER_EXPONENT = 2.0;

    var FADER_SILENT_THRESHOLD = 0.05;
    var CROSSFADER_SILENT_THRESHOLD = 0.9;

    // Pad 7: sensitivity levels.
    var PARTY_LIGHT_SENS_LEVELS = [0.3, 0.2, 0.15, 0.1, 0.05];
    var PARTY_LIGHT_SENS_DEFAULT_IDX = 0;

    // Hardcoded fade gamma.
    var PARTY_LIGHT_FADE_GAMMA = 3.5;

    // Pad 8: floor between beats.
    var PARTY_LIGHT_FLOORS = [0.0, 0.05, 0.1, 0.15, 0.25];
    var PARTY_LIGHT_FLOOR_DEFAULT_IDX = 0;

    // Pad 5: pattern cycle.
    var PARTY_LIGHT_PATTERNS = ['all', 'red', 'green', 'blue', 'beatcycle', 'twocolor'];
    var PARTY_LIGHT_PATTERN_DEFAULT_IDX = 0;

    var PULSE_ROTATE_RISE = 0.6;
    var PULSE_ROTATE_FALL = 0.35;
    var TWOCOLOR_SWITCH_CHANCE = 0.15;

    // Pad 6: beat division.
    var BEAT_DIVISIONS = [1, 2, 4, 0.5];
    var BEAT_DIV_DEFAULT_IDX = 0;

    // Hardcoded section envelope (0.7s peak-hold).
    var SECTION_ENV_ATTACK = 1.00;
    var SECTION_ENV_RELEASE = 0.082;

    // Hardcoded quiet-section brightness (2%).
    var SECTION_QUIET_BRIGHTNESS = 0.02;

    var SECTION_THRESHOLD = 0.4;
    var SECTION_RANGE = 0.6;
    // ==========================================================

    var RESOLUTION = 300;
    var RECORD_SPEED = 33 + (1 / 3);
    var ALPHA = 1.0 / 8;
    var BETA = ALPHA / 32;
    var RAMP_DOWN = true;
    var RAMP_UP = false;

    var ON = 0x7F;
    var OFF = 0x00;
    var DIM = 0x01;
    var FLASH = 0x40;

    var SELF = 'SELF';
    var NOOP = 'NOOP';

    var PFL_CONTROL = 0x1B;
    var STEM_COUNT = 4;

    var PAD_CH_L = 0x94;
    var PAD_CH_R = 0x95;

    var MODE_NOTE_CUE = 1;
    var MODE_NOTE_LOOP = 2;
    var MODE_NOTE_SAMPLE = 3;
    var MODE_NOTE_STEMS = 4;

    var ACAPELLA_NOTE = 0x46;
    var INSTRUMENTAL_NOTE = 0x48;

    var FADE_FX_STATUS = 0x9F;
    var FADE_FX_NOTE_A = 0x46;
    var FADE_FX_NOTE_B = 0x47;

    var PARTY_LIGHT_STATUS = 0xBF;
    var PARTY_LIGHT_RED = 0x40;
    var PARTY_LIGHT_GREEN = 0x41;
    var PARTY_LIGHT_BLUE = 0x43;

    var FX_UNIT_1 = '[EffectRack1_EffectUnit1]';
    var FX_UNIT_2 = '[EffectRack1_EffectUnit2]';

    var FX1_SLOT1 = '[EffectRack1_EffectUnit1_Effect1]';
    var FX1_SLOT2 = '[EffectRack1_EffectUnit1_Effect2]';
    var FX1_SLOT3 = '[EffectRack1_EffectUnit1_Effect3]';
    var FX2_SLOT1 = '[EffectRack1_EffectUnit2_Effect1]';
    var FX2_SLOT2 = '[EffectRack1_EffectUnit2_Effect2]';
    var FX2_SLOT3 = '[EffectRack1_EffectUnit2_Effect3]';

    var stemIsolationMode = {};
    var stemMuteSnapshot = {};
    var deckPadMode = {};
    var padCallbackMappings = {};
    var flashTimer = 0;
    var flashVal = DIM;
    var flashSet = {};
    var flashCount = 0;
    var heartbeatTimer = 0;
    var fadeFxTimer = 0;
    var fadeFxBlinkState = false;
    var fadeFxEnabled = false;
    var fadeFxPresetIndex = 0;
    var FADE_FX_PRESETS = ['Reverb', 'Echo', 'Flanger'];

    var partyLightVuTimer = 0;
    var partyLightWasBelow = true;
    var partyLightRotIdx = 0;
    var partyLightTwoColorIdx = 0;
    var partyLightLastR = -1;
    var partyLightLastG = -1;
    var partyLightLastB = -1;

    var partyLightPatternIdx = PARTY_LIGHT_PATTERN_DEFAULT_IDX;
    var partyLightSensIdx = PARTY_LIGHT_SENS_DEFAULT_IDX;
    var partyLightFloorIdx = PARTY_LIGHT_FLOOR_DEFAULT_IDX;

    var sectionEnv = 0.0;

    var beatDivIdx = BEAT_DIV_DEFAULT_IDX;
    var beatTrack = {
        'DECK1': { lastD: 0, beatIdx: 0 },
        'DECK2': { lastD: 0, beatIdx: 0 }
    };

    var padHeld = {
        'DECK1': { pad1: false, pad2: false, pad3: false },
        'DECK2': { pad1: false, pad2: false, pad3: false }
    };
    var activePadCount = { 'DECK1': 0, 'DECK2': 0 };

    var acapellaLedState = { 'DECK1': false, 'DECK2': false };
    var instrumentalLedState = { 'DECK1': false, 'DECK2': false };

    var fadeFxSavedSlot2 = { 1: false, 2: false };
    var fadeFxSavedSlot3 = { 1: false, 2: false };

    var padFxSaved = {
        'DECK1': { s1: 0, s2: 0, s3: 0, mix: 0 },
        'DECK2': { s1: 0, s2: 0, s3: 0, mix: 0 }
    };

    var forEach = function(array, func) {
        for (var i = 0; i < array.length; i++) {
            func(array[i]);
        }
    };

    var iterItems = function(obj, func) {
        for (var k in obj) {
            if (!obj.hasOwnProperty(k)) {
                continue;
            }
            func(k, obj[k]);
        }
    };

    var lookup = function(dict) {
        iterItems(dict, function(k, v) {
            dict[v] = k;
        });
        return dict;
    };

    var outShort = function(status, d1, d2) {
        midi.sendShortMsg(status, d1, d2);
    };

    var outSysex = function(data) {
        if (!data || typeof data.length !== 'number' || data.length === 0) {
            return;
        }
        midi.sendSysexMsg(data, data.length);
    };

    var flashLoop = function() {
        flashVal = (flashVal === DIM) ? ON : DIM;
        iterItems(flashSet, function(key, controlBytes) {
            outShort(controlBytes[0], controlBytes[1], flashVal);
        });
    };

    var makeFlash = function(statusByte, controlByte) {
        var key = [statusByte, controlByte];
        if (!(key in flashSet)) {
            flashSet[key] = key;
            flashCount = flashCount + 1;
            if (!flashTimer) {
                flashTimer = engine.beginTimer(FLASH_DELAY, flashLoop, false);
            }
        }
    };

    var stopFlash = function(statusByte, controlByte) {
        var key = [statusByte, controlByte];
        var val = flashSet[key];
        if (val !== undefined) {
            delete flashSet[key];
            flashCount = flashCount - 1;
            if (!flashCount && flashTimer) {
                engine.stopTimer(flashTimer);
                flashTimer = 0;
            }
        }
    };

    var sendPadLed = function(deck, controlByte, valueByte) {
        if (deck === 'DECK1') {
            outShort(PAD_CH_L, controlByte, valueByte);
        } else if (deck === 'DECK2') {
            outShort(PAD_CH_R, controlByte, valueByte);
        }
    };

    var setModeLed = function(deck, modeName) {
        var status;
        if (deck === 'DECK1') {
            status = PAD_CH_L;
        } else if (deck === 'DECK2') {
            status = PAD_CH_R;
        } else {
            return;
        }

        outShort(status, MODE_NOTE_CUE, DIM);
        outShort(status, MODE_NOTE_LOOP, DIM);
        outShort(status, MODE_NOTE_SAMPLE, DIM);
        outShort(status, MODE_NOTE_STEMS, DIM);

        if (modeName === 'CUE') {
            outShort(status, MODE_NOTE_CUE, ON);
        } else if (modeName === 'LOOP') {
            outShort(status, MODE_NOTE_LOOP, ON);
        } else if (modeName === 'PADFX') {
            outShort(status, MODE_NOTE_LOOP, ON);
            outShort(status, MODE_NOTE_SAMPLE, ON);
        } else if (modeName === 'SAMPLER') {
            outShort(status, MODE_NOTE_SAMPLE, ON);
        } else if (modeName === 'STEMS') {
            outShort(status, MODE_NOTE_STEMS, ON);
        }
    };

    var setAcapellaLed = function(deck, isOn) {
        var status = (deck === 1) ? 0x90 : 0x91;
        outShort(status, ACAPELLA_NOTE, isOn ? ON : DIM);
    };

    var setInstrumentalLed = function(deck, isOn) {
        var status = (deck === 1) ? 0x90 : 0x91;
        outShort(status, INSTRUMENTAL_NOTE, isOn ? ON : DIM);
    };

    var refreshPflLeds = function() {
        var pfl1 = engine.getValue('[Channel1]', 'pfl');
        var pfl2 = engine.getValue('[Channel2]', 'pfl');
        outShort(0x90, PFL_CONTROL, pfl1 ? ON : DIM);
        outShort(0x91, PFL_CONTROL, pfl2 ? ON : DIM);
    };

    var fadeFxBlinkTick = function() {
        fadeFxBlinkState = !fadeFxBlinkState;
        var value = fadeFxBlinkState ? ON : DIM;
        outShort(FADE_FX_STATUS, FADE_FX_NOTE_A, value);
        outShort(FADE_FX_STATUS, FADE_FX_NOTE_B, value);
    };

    var startFadeFxBlink = function() {
        if (fadeFxTimer) {
            engine.stopTimer(fadeFxTimer);
        }
        fadeFxBlinkState = false;
        fadeFxTimer = engine.beginTimer(250, fadeFxBlinkTick, false);
    };

    var stopFadeFxBlink = function() {
        if (fadeFxTimer) {
            engine.stopTimer(fadeFxTimer);
            fadeFxTimer = 0;
        }
        outShort(FADE_FX_STATUS, FADE_FX_NOTE_A, DIM);
        outShort(FADE_FX_STATUS, FADE_FX_NOTE_B, DIM);
    };

    // ---- Party light ----

    var readFaderPosition = function() {
        var f1 = engine.getValue('[Channel1]', 'volume');
        var f2 = engine.getValue('[Channel2]', 'volume');
        if (f1 < 0) { f1 = 0; } else if (f1 > 1) { f1 = 1; }
        if (f2 < 0) { f2 = 0; } else if (f2 > 1) { f2 = 1; }
        return (f1 > f2) ? f1 : f2;
    };

    var readBeatDistance = function(group) {
        var v = engine.getValue(group, 'beat_distance');
        if (v === undefined || v === null) {
            return 1.0;
        }
        if (v < 0) { v = 0; } else if (v > 1) { v = 1; }
        return v;
    };

    var deckAudibleByCrossfader = function(deckKey) {
        var x = engine.getValue('[Master]', 'crossfader');
        if (deckKey === 'DECK1') {
            return x < CROSSFADER_SILENT_THRESHOLD;
        }
        return x > -CROSSFADER_SILENT_THRESHOLD;
    };

    var deckContributes = function(deckKey, group) {
        var p = engine.getValue(group, 'play');
        if (!p) { return false; }
        var f = engine.getValue(group, 'volume');
        if (f <= FADER_SILENT_THRESHOLD) { return false; }
        if (!deckAudibleByCrossfader(deckKey)) { return false; }
        return true;
    };

    var readPreFaderVu = function() {
        var v1 = deckContributes('DECK1', '[Channel1]') ? engine.getValue('[Channel1]', 'VuMeter') : 0;
        var v2 = deckContributes('DECK2', '[Channel2]') ? engine.getValue('[Channel2]', 'VuMeter') : 0;
        if (v1 < 0) { v1 = 0; } else if (v1 > 1) { v1 = 1; }
        if (v2 < 0) { v2 = 0; } else if (v2 > 1) { v2 = 1; }
        return (v1 > v2) ? v1 : v2;
    };

    var readPlaying = function() {
        return deckContributes('DECK1', '[Channel1]') || deckContributes('DECK2', '[Channel2]');
    };

    var computePulseForDeck = function(deckKey, group) {
        var div = BEAT_DIVISIONS[beatDivIdx];
        var d = readBeatDistance(group);
        var t = beatTrack[deckKey];
        if (t.lastD > 0.7 && d < 0.3) {
            t.beatIdx = (t.beatIdx + 1) % 16;
        }
        t.lastD = d;
        var position = t.beatIdx + d;
        var phase = position / div;
        phase = phase - Math.floor(phase);
        return 1 - phase;
    };

    var readPulse = function() {
        var best = 0.0;
        if (deckContributes('DECK1', '[Channel1]')) {
            var pulse1 = computePulseForDeck('DECK1', '[Channel1]');
            if (pulse1 > best) { best = pulse1; }
        }
        if (deckContributes('DECK2', '[Channel2]')) {
            var pulse2 = computePulseForDeck('DECK2', '[Channel2]');
            if (pulse2 > best) { best = pulse2; }
        }
        if (best < 0) { best = 0; } else if (best > 1) { best = 1; }
        return best;
    };

    var padLedForIdx = function(idx, total) {
        if (total <= 1) { return 0x7F; }
        if (idx < 0) { idx = 0; }
        if (idx >= total) { idx = total - 1; }
        var lo = 0x15;
        var hi = 0x7F;
        var range = hi - lo;
        return lo + Math.round((range * idx) / (total - 1));
    };

    var refreshPadFxLightLeds = function() {
        forEach(['DECK1', 'DECK2'], function(deck) {
            if (deckPadMode[deck] === 'PADFX') {
                sendPadLed(deck, PAD_NUM_CONTROL_BYTE.PAD5, padLedForIdx(partyLightPatternIdx, PARTY_LIGHT_PATTERNS.length));
                sendPadLed(deck, PAD_NUM_CONTROL_BYTE.PAD6, padLedForIdx(beatDivIdx, BEAT_DIVISIONS.length));
                sendPadLed(deck, PAD_NUM_CONTROL_BYTE.PAD7, padLedForIdx(partyLightSensIdx, PARTY_LIGHT_SENS_LEVELS.length));
                sendPadLed(deck, PAD_NUM_CONTROL_BYTE.PAD8, padLedForIdx(partyLightFloorIdx, PARTY_LIGHT_FLOORS.length));
            }
        });
    };

    var startPartyLightVu = function() {
        if (partyLightVuTimer) {
            return;
        }

        outShort(PARTY_LIGHT_STATUS, PARTY_LIGHT_GREEN, 0);
        outShort(PARTY_LIGHT_STATUS, PARTY_LIGHT_BLUE, 0);
        outShort(PARTY_LIGHT_STATUS, PARTY_LIGHT_RED, 0);

        partyLightWasBelow = true;
        partyLightRotIdx = 0;
        partyLightTwoColorIdx = 0;
        partyLightLastR = -1;
        partyLightLastG = -1;
        partyLightLastB = -1;
        sectionEnv = 0.0;
        beatTrack['DECK1'].lastD = 0; beatTrack['DECK1'].beatIdx = 0;
        beatTrack['DECK2'].lastD = 0; beatTrack['DECK2'].beatIdx = 0;

        if (USE_DEBUG_PRINT) {
            print("V10.1 party light: ready");
        }

        partyLightVuTimer = engine.beginTimer(PARTY_LIGHT_VU_TIMER_MS, function() {
            var playing = readPlaying();

            var peak = 0.0;
            var combined = 0.0;
            var pulse = 0.0;

            if (playing) {
                pulse = readPulse();

                var fader = readFaderPosition();
                var faderShaped = Math.pow(fader, PARTY_LIGHT_FADER_EXPONENT);
                var sens = PARTY_LIGHT_SENS_LEVELS[partyLightSensIdx];
                peak = faderShaped * sens;
                if (peak > 1) { peak = 1; } else if (peak < 0) { peak = 0; }

                var shaped = Math.pow(pulse, PARTY_LIGHT_FADE_GAMMA);

                var floorVal = PARTY_LIGHT_FLOORS[partyLightFloorIdx];
                combined = floorVal + (1.0 - floorVal) * shaped;
            }

            var sectionVU = readPreFaderVu();
            var sAlpha = (sectionVU > sectionEnv) ? SECTION_ENV_ATTACK : SECTION_ENV_RELEASE;
            sectionEnv = sAlpha * sectionVU + (1.0 - sAlpha) * sectionEnv;
            if (sectionEnv < 0) { sectionEnv = 0; } else if (sectionEnv > 1) { sectionEnv = 1; }

            var shapedSection = (sectionEnv - SECTION_THRESHOLD) / SECTION_RANGE;
            if (shapedSection < 0) { shapedSection = 0; }
            else if (shapedSection > 1) { shapedSection = 1; }

            var sectionGain = SECTION_QUIET_BRIGHTNESS + (1.0 - SECTION_QUIET_BRIGHTNESS) * shapedSection;

            var output = peak * combined * sectionGain;
            if (output < 0) { output = 0; } else if (output > 1) { output = 1; }

            if (playing && pulse > PULSE_ROTATE_RISE && partyLightWasBelow) {
                partyLightRotIdx = (partyLightRotIdx + 1) % 3;
                if (Math.random() < TWOCOLOR_SWITCH_CHANCE) {
                    var newIdx = Math.floor(Math.random() * 3);
                    if (newIdx === partyLightTwoColorIdx) {
                        newIdx = (newIdx + 1) % 3;
                    }
                    partyLightTwoColorIdx = newIdx;
                }
                partyLightWasBelow = false;
            } else if (!playing || pulse < PULSE_ROTATE_FALL) {
                partyLightWasBelow = true;
            }

            var cc = Math.round(output * 127);
            if (cc < 0) { cc = 0; } else if (cc > 127) { cc = 127; }

            var r = 0, g = 0, b = 0;
            var pattern = PARTY_LIGHT_PATTERNS[partyLightPatternIdx];
            if (pattern === 'all') {
                r = cc; g = cc; b = cc;
            } else if (pattern === 'red') {
                r = cc;
            } else if (pattern === 'green') {
                g = cc;
            } else if (pattern === 'blue') {
                b = cc;
            } else if (pattern === 'beatcycle') {
                if (partyLightRotIdx === 0) { r = cc; }
                else if (partyLightRotIdx === 1) { g = cc; }
                else { b = cc; }
            } else if (pattern === 'twocolor') {
                if (partyLightTwoColorIdx === 0) { r = cc; g = cc; }
                else if (partyLightTwoColorIdx === 1) { g = cc; b = cc; }
                else { r = cc; b = cc; }
            }

            if (r !== partyLightLastR) {
                outShort(PARTY_LIGHT_STATUS, PARTY_LIGHT_RED, r);
                partyLightLastR = r;
            }
            if (g !== partyLightLastG) {
                outShort(PARTY_LIGHT_STATUS, PARTY_LIGHT_GREEN, g);
                partyLightLastG = g;
            }
            if (b !== partyLightLastB) {
                outShort(PARTY_LIGHT_STATUS, PARTY_LIGHT_BLUE, b);
                partyLightLastB = b;
            }
        }, false);
    };

    // ---- PADFX ----

    var handlePadFx = function(deck, padNum, isPressed) {
        var deckNum = (deck === 'DECK1') ? 1 : 2;
        var unit = (deckNum === 1) ? FX_UNIT_1 : FX_UNIT_2;
        var slot1 = '[EffectRack1_EffectUnit' + deckNum + '_Effect1]';
        var slot2 = '[EffectRack1_EffectUnit' + deckNum + '_Effect2]';
        var slot3 = '[EffectRack1_EffectUnit' + deckNum + '_Effect3]';
        var group = '[Channel' + deckNum + ']';

        if (fadeFxEnabled) {
            return;
        }

        if (padNum === 'PAD1' || padNum === 'PAD2' || padNum === 'PAD3') {
            var padKey = padNum.toLowerCase();
            var slotMap = { 'pad1': slot1, 'pad2': slot2, 'pad3': slot3 };
            var slot = slotMap[padKey];
            var held = padHeld[deck];

            if (isPressed) {
                if (held[padKey]) { return; }
                if (!held.pad1) { engine.setValue(slot1, 'enabled', 0); }
                if (!held.pad2) { engine.setValue(slot2, 'enabled', 0); }
                if (!held.pad3) { engine.setValue(slot3, 'enabled', 0); }
                engine.setValue(slot, 'enabled', 1);
                held[padKey] = true;
                activePadCount[deck] = activePadCount[deck] + 1;
                engine.setParameter(unit, 'mix', 0.8);
            } else {
                if (!held[padKey]) { return; }
                engine.setValue(slot, 'enabled', 0);
                held[padKey] = false;
                activePadCount[deck] = activePadCount[deck] - 1;
                if (activePadCount[deck] <= 0) {
                    activePadCount[deck] = 0;
                    engine.setParameter(unit, 'mix', 0);
                }
            }
        } else if (padNum === 'PAD4') {
            if (isPressed) {
                engine.setValue(group, 'beatlooproll_0.5_activate', 1);
            } else {
                engine.setValue(group, 'beatlooproll_0.5_activate', 0);
            }
        } else if (padNum === 'PAD5') {
            if (isPressed) {
                partyLightPatternIdx = (partyLightPatternIdx + 1) % PARTY_LIGHT_PATTERNS.length;
                if (USE_DEBUG_PRINT) {
                    print("V10.1 pattern: " + PARTY_LIGHT_PATTERNS[partyLightPatternIdx]);
                }
            }
        } else if (padNum === 'PAD6') {
            if (isPressed) {
                beatDivIdx = (beatDivIdx + 1) % BEAT_DIVISIONS.length;
                beatTrack['DECK1'].beatIdx = 0;
                beatTrack['DECK2'].beatIdx = 0;
                if (USE_DEBUG_PRINT) {
                    print("V10.1 beat division: " + BEAT_DIVISIONS[beatDivIdx] + "x");
                }
            }
        } else if (padNum === 'PAD7') {
            if (isPressed) {
                partyLightSensIdx = (partyLightSensIdx + 1) % PARTY_LIGHT_SENS_LEVELS.length;
                if (USE_DEBUG_PRINT) {
                    print("V10.1 sensitivity: " + PARTY_LIGHT_SENS_LEVELS[partyLightSensIdx]);
                }
            }
        } else if (padNum === 'PAD8') {
            if (isPressed) {
                partyLightFloorIdx = (partyLightFloorIdx + 1) % PARTY_LIGHT_FLOORS.length;
                if (USE_DEBUG_PRINT) {
                    print("V10.1 floor: " + PARTY_LIGHT_FLOORS[partyLightFloorIdx]);
                }
            }
        }
    };

    var syncPadLedCallbackHelper = function(group, control, valueByte) {
        var key = [group, control];
        var mappings = padCallbackMappings[key];
        if (!mappings) {
            return;
        }
        forEach(mappings, function(mapping) {
            if (deckPadMode[mapping.deck] === mapping.modeName) {
                if (valueByte === FLASH) {
                    makeFlash(mapping.statusByte, mapping.controlByte);
                } else {
                    stopFlash(mapping.statusByte, mapping.controlByte);
                    sendPadLed(mapping.deck, mapping.controlByte, valueByte);
                }
            }
        });
    };

    var padDefProto = {
        getCallbackKeyMappings: function() {
            var callbackKeyMappings = {};
            callbackKeyMappings[[this.group, this.bindingControl]] = function(value, group, control) {
                syncPadLedCallbackHelper(group, control, value ? ON : DIM);
            };
            return callbackKeyMappings;
        },
        handle: function(isPressed) {
            if (this.toggle) {
                if (isPressed) {
                    script.toggleControl(this.group, this.actionControl);
                }
            } else {
                engine.setValue(this.group, this.actionControl, isPressed);
            }
        }
    };

    var padDefCue = function(deck, cueNum) {
        this.group = '[Channel' + deck + ']';
        this.actionControl = 'hotcue_' + cueNum + '_activate';
        this.bindingControl = 'hotcue_' + cueNum + '_enabled';
        this.toggle = false;
    };
    padDefCue.prototype = padDefProto;

    var padDefLoop = function(deck, beatloopNum) {
        this.group = '[Channel' + deck + ']';
        this.actionControl = 'beatloop_' + beatloopNum;
        this.bindingControl = this.actionControl;
        this.toggle = true;
    };
    padDefLoop.prototype = padDefProto;

    var padDefSampler = function(samplerNum) {
        var trackLoaded = {};

        var getCurrentBankedGroup = function() {
            if (USE_SAMPLE_BANK) {
                var bank = engine.getValue(this.group, 'sampler_bank_current');
                return '[Sampler' + ((bank * 4) + samplerNum) + ']';
            }
            return '[Sampler' + samplerNum + ']';
        };

        var trackPlayCallback = function(value, group, control) {
            if (getCurrentBankedGroup() === group) {
                var isLoaded = trackLoaded[group];
                var setLED = OFF;
                if (USE_FLASH && value) {
                    setLED = FLASH;
                } else if ((USE_FLASH && isLoaded && !value) || (!USE_FLASH && value)) {
                    setLED = ON;
                } else if ((USE_FLASH && !isLoaded) || (!USE_FLASH && isLoaded)) {
                    setLED = DIM;
                }
                syncPadLedCallbackHelper(group, control, setLED);
            }
        };

        var trackLoadedCallback = function(value, group, control) {
            trackLoaded[group] = value > 0;
            if (getCurrentBankedGroup() === group) {
                var isLoaded = trackLoaded[group];
                var setLED = ON;
                if (!isLoaded && !USE_FLASH) {
                    setLED = OFF;
                } else if ((isLoaded && !USE_FLASH) || (!isLoaded && USE_FLASH)) {
                    setLED = DIM;
                }
                syncPadLedCallbackHelper(group, control, setLED);
            }
        };

        this.getCallbackKeyMappings = function() {
            var callbackKeyMappings = {};
            for (var i = 0; i < 4; i++) {
                var bindingGroup = '[Sampler' + (samplerNum + (i * 4)) + ']';
                callbackKeyMappings[[bindingGroup, 'play']] = trackPlayCallback;
                callbackKeyMappings[[bindingGroup, 'track_samples']] = trackLoadedCallback;
            }
            return callbackKeyMappings;
        };

        this.handle = function(isPressed) {
            if (isPressed) {
                var bankedGroup = getCurrentBankedGroup();
                if (engine.getValue(bankedGroup, 'track_loaded') === 0) {
                    engine.setValue(bankedGroup, 'LoadSelectedTrack', 1);
                } else {
                    if (engine.getValue(bankedGroup, 'play') === 1) {
                        engine.setValue(bankedGroup, 'start_stop', 1);
                    } else {
                        engine.setValue(bankedGroup, 'start_play', 1);
                    }
                }
            }
        };
    };

    var padDefNoOp = {
        getCallbackKeyMappings: function() {
            var callbackKeyMappings = {};
            callbackKeyMappings[[SELF, NOOP]] = null;
            return callbackKeyMappings;
        },
        handle: function(isPressed) {}
    };

    var padDefStemMute = function(deck, stemNum) {
        this.group = '[Channel' + deck + '_Stem' + stemNum + ']';
        this.actionControl = 'mute';
        this.bindingControl = 'mute';
        this.toggle = true;
    };
    padDefStemMute.prototype = {
        getCallbackKeyMappings: function() {
            var callbackKeyMappings = {};
            var group = this.group;
            var bindingControl = this.bindingControl;
            callbackKeyMappings[[group, bindingControl]] = function(value, group, control) {
                syncPadLedCallbackHelper(group, control, value ? DIM : ON);
            };
            return callbackKeyMappings;
        },
        handle: function(isPressed) {
            if (this.toggle) {
                if (isPressed) {
                    script.toggleControl(this.group, this.actionControl);
                }
            }
        }
    };

    var PAD_MAPPINGS = {
        DECK1: {
            PAD1: { CUE: new padDefCue(1, 1), LOOP: new padDefLoop(1, 0.5), SAMPLER: new padDefSampler(1), STEMS: new padDefStemMute(1, 1), PADFX: padDefNoOp },
            PAD2: { CUE: new padDefCue(1, 2), LOOP: new padDefLoop(1, 1),   SAMPLER: new padDefSampler(2), STEMS: new padDefStemMute(1, 2), PADFX: padDefNoOp },
            PAD3: { CUE: new padDefCue(1, 3), LOOP: new padDefLoop(1, 2),   SAMPLER: new padDefSampler(3), STEMS: new padDefStemMute(1, 3), PADFX: padDefNoOp },
            PAD4: { CUE: new padDefCue(1, 4), LOOP: new padDefLoop(1, 4),   SAMPLER: new padDefSampler(4), STEMS: new padDefStemMute(1, 4), PADFX: padDefNoOp },
            PAD5: { CUE: new padDefCue(1, 5), LOOP: new padDefLoop(1, 8),   SAMPLER: new padDefSampler(5), STEMS: padDefNoOp, PADFX: padDefNoOp },
            PAD6: { CUE: new padDefCue(1, 6), LOOP: new padDefLoop(1, 16),  SAMPLER: new padDefSampler(6), STEMS: padDefNoOp, PADFX: padDefNoOp },
            PAD7: { CUE: new padDefCue(1, 7), LOOP: new padDefLoop(1, 32),  SAMPLER: new padDefSampler(7), STEMS: padDefNoOp, PADFX: padDefNoOp },
            PAD8: { CUE: new padDefCue(1, 8), LOOP: new padDefLoop(1, 64),  SAMPLER: new padDefSampler(8), STEMS: padDefNoOp, PADFX: padDefNoOp }
        },
        DECK2: {
            PAD1: { CUE: new padDefCue(2, 1), LOOP: new padDefLoop(2, 0.5), SAMPLER: USE_SAMPLE_BANK ? new padDefSampler(1) : padDefNoOp, STEMS: new padDefStemMute(2, 1), PADFX: padDefNoOp },
            PAD2: { CUE: new padDefCue(2, 2), LOOP: new padDefLoop(2, 1),   SAMPLER: USE_SAMPLE_BANK ? new padDefSampler(2) : padDefNoOp, STEMS: new padDefStemMute(2, 2), PADFX: padDefNoOp },
            PAD3: { CUE: new padDefCue(2, 3), LOOP: new padDefLoop(2, 2),   SAMPLER: USE_SAMPLE_BANK ? new padDefSampler(3) : padDefNoOp, STEMS: new padDefStemMute(2, 3), PADFX: padDefNoOp },
            PAD4: { CUE: new padDefCue(2, 4), LOOP: new padDefLoop(2, 4),   SAMPLER: USE_SAMPLE_BANK ? new padDefSampler(4) : padDefNoOp, STEMS: new padDefStemMute(2, 4), PADFX: padDefNoOp },
            PAD5: { CUE: new padDefCue(2, 5), LOOP: new padDefLoop(2, 8),   SAMPLER: USE_SAMPLE_BANK ? new padDefSampler(5) : padDefNoOp, STEMS: padDefNoOp, PADFX: padDefNoOp },
            PAD6: { CUE: new padDefCue(2, 6), LOOP: new padDefLoop(2, 16),  SAMPLER: USE_SAMPLE_BANK ? new padDefSampler(6) : padDefNoOp, STEMS: padDefNoOp, PADFX: padDefNoOp },
            PAD7: { CUE: new padDefCue(2, 7), LOOP: new padDefLoop(2, 32),  SAMPLER: USE_SAMPLE_BANK ? new padDefSampler(7) : padDefNoOp, STEMS: padDefNoOp, PADFX: padDefNoOp },
            PAD8: { CUE: new padDefCue(2, 8), LOOP: new padDefLoop(2, 64),  SAMPLER: USE_SAMPLE_BANK ? new padDefSampler(8) : padDefNoOp, STEMS: padDefNoOp, PADFX: padDefNoOp }
        }
    };

    var PAD_NUM_CONTROL_BYTE = lookup({
        PAD1: 0x14, PAD2: 0x15, PAD3: 0x16, PAD4: 0x17,
        PAD5: 0x18, PAD6: 0x19, PAD7: 0x1A, PAD8: 0x1B
    });

    var DECK_PAD_CHANNEL = lookup({
        DECK1: 4,
        DECK2: 5
    });

    var initPads = function() {
        iterItems(PAD_MAPPINGS, function(deck, pads) {
            iterItems(pads, function(pad, modes) {
                iterItems(modes, function(mode, defs) {
                    var deckPadChannel = DECK_PAD_CHANNEL[deck];
                    var statusByte = deckPadChannel + 0x90;
                    var controlByte = PAD_NUM_CONTROL_BYTE[pad];
                    var callbackKeys = defs.getCallbackKeyMappings();
                    iterItems(callbackKeys, function(key, callbackFunc) {
                        var existing = padCallbackMappings[key];
                        if (existing === undefined) {
                            existing = [];
                            padCallbackMappings[key] = existing;
                            var groupAndControl = key.split(',');
                            if (groupAndControl[0] !== SELF && callbackFunc) {
                                engine.connectControl(groupAndControl[0], groupAndControl[1], callbackFunc);
                            }
                        }
                        existing.push({
                            deck: deck, modeName: mode,
                            statusByte: statusByte, controlByte: controlByte
                        });
                    });
                });
            });
        });
    };

    var applyPadMode = function(deck, modeName) {
        for (var i = 0x14; i <= 0x1B; i++) {
            sendPadLed(deck, i, OFF);
        }

        deckPadMode[deck] = modeName;
        setModeLed(deck, modeName);

        iterItems(padCallbackMappings, function(key, mappings) {
            forEach(mappings, function(bindings) {
                if (bindings.deck === deck && bindings.modeName === modeName) {
                    var groupAndControl = key.split(',');
                    var triggerGroup = groupAndControl[0];
                    var triggerControl = groupAndControl[1];
                    if (triggerGroup !== SELF) {
                        if (triggerControl === 'mute' && triggerGroup.indexOf('_Stem') !== -1) {
                            var muted = engine.getValue(triggerGroup, triggerControl);
                            syncPadLedCallbackHelper(triggerGroup, triggerControl, muted ? DIM : ON);
                        } else {
                            engine.trigger(triggerGroup, triggerControl);
                        }
                    }
                }
            });
        });

        if (modeName === 'PADFX') {
            engine.beginTimer(50, function() {
                refreshPadFxLightLeds();
            }, true);
        }
    };

    var getStemMuteState = function(deck) {
        var state = [];
        for (var stem = 1; stem <= STEM_COUNT; stem++) {
            var value = engine.getValue('[Channel' + deck + '_Stem' + stem + ']', 'mute');
            if (value === undefined || value === null) {
                return null;
            }
            state.push(value ? 1 : 0);
        }
        return state;
    };

    var setStemMute = function(deck, stem, muted) {
        engine.setValue('[Channel' + deck + '_Stem' + stem + ']', 'mute', muted ? 1 : 0);
    };

    var restoreStemMutes = function(deck) {
        var snapshot = stemMuteSnapshot[deck];
        if (!snapshot) {
            return;
        }
        for (var stem = 1; stem <= STEM_COUNT; stem++) {
            setStemMute(deck, stem, snapshot[stem - 1]);
        }
        delete stemMuteSnapshot[deck];
        stemIsolationMode[deck] = 0;
    };

    var applyStemIsolation = function(deck, mode) {
        if (mode === 0) {
            restoreStemMutes(deck);
            return true;
        }
        if (!stemMuteSnapshot[deck]) {
            var snapshot = getStemMuteState(deck);
            if (!snapshot) {
                return false;
            }
            stemMuteSnapshot[deck] = snapshot;
        }
        if (mode === 1) {
            for (var stemA = 1; stemA <= STEM_COUNT; stemA++) {
                setStemMute(deck, stemA, stemA !== 4);
            }
        } else if (mode === 2) {
            for (var stemI = 1; stemI <= STEM_COUNT; stemI++) {
                setStemMute(deck, stemI, stemI === 4);
            }
        }
        stemIsolationMode[deck] = mode;
        return true;
    };

    that.init = function(id, debugging) {
        var pflLED = function(value, group, control) {
            var channel = (group === '[Channel1]') ? 0 : 1;
            if (value) {
                outShort(0x90 + channel, PFL_CONTROL, ON);
            } else {
                outShort(0x90 + channel, PFL_CONTROL, DIM);
            }
        };

        engine.connectControl('[Channel1]', 'pfl', pflLED);
        engine.connectControl('[Channel2]', 'pfl', pflLED);

        engine.setParameter(FX_UNIT_1, 'mix', 0);
        engine.setParameter(FX_UNIT_2, 'mix', 0);
        engine.setValue(FX1_SLOT2, 'enabled', 0);
        engine.setValue(FX1_SLOT3, 'enabled', 0);
        engine.setValue(FX2_SLOT2, 'enabled', 0);
        engine.setValue(FX2_SLOT3, 'enabled', 0);
        engine.setValue(FX1_SLOT1, 'enabled', 1);
        engine.setValue(FX2_SLOT1, 'enabled', 1);
        engine.setValue(FX_UNIT_1, 'group_[Channel1]_enable', 1);
        engine.setValue(FX_UNIT_1, 'group_[Channel2]_enable', 0);
        engine.setValue(FX_UNIT_2, 'group_[Channel1]_enable', 0);
        engine.setValue(FX_UNIT_2, 'group_[Channel2]_enable', 1);
        engine.setValue(FX_UNIT_1, 'enabled', 1);
        engine.setValue(FX_UNIT_2, 'enabled', 1);

        engine.beginTimer(500, function() {
            engine.setParameter(FX_UNIT_1, 'mix', 0);
            engine.setParameter(FX_UNIT_2, 'mix', 0);
        }, true);

        engine.beginTimer(1500, function() {
            engine.setParameter(FX_UNIT_1, 'mix', 0);
            engine.setParameter(FX_UNIT_2, 'mix', 0);
        }, true);

        initPads();
        deckPadMode.DECK1 = 'CUE';
        deckPadMode.DECK2 = 'CUE';

        outSysex([0xF0, 0x00, 0x20, 0x7F, 0x00, 0xF7]);

        if (USE_LED_SYSEX) {
            outSysex([0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7]);
            outSysex([0xF0, 0x7E, 0x00, 0x06, 0x01, 0xF7]);
            outSysex([0xF0, 0x00, 0x20, 0x7F, 0x03, 0x01, 0xF7]);

            if (heartbeatTimer) {
                engine.stopTimer(heartbeatTimer);
            }
            heartbeatTimer = engine.beginTimer(250, function() {
                midi.sendSysexMsg([0xF0, 0x00, 0x20, 0x7F, 0x05, 0xF7], 6);
            }, false);
        }

        if (USE_PARTY_LIGHTS) {
            engine.beginTimer(1500, function() {
                startPartyLightVu();
            }, true);
        }

        var padNotes = [0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B];

        engine.beginTimer(200, function() {
            for (var i = 0; i < padNotes.length; i++) {
                outShort(0x93, padNotes[i], OFF);
                outShort(0x94, padNotes[i], OFF);
                outShort(0x95, padNotes[i], OFF);
            }
            outShort(PAD_CH_L, MODE_NOTE_CUE, DIM);
            outShort(PAD_CH_L, MODE_NOTE_LOOP, DIM);
            outShort(PAD_CH_L, MODE_NOTE_SAMPLE, DIM);
            outShort(PAD_CH_L, MODE_NOTE_STEMS, DIM);
            outShort(PAD_CH_R, MODE_NOTE_CUE, DIM);
            outShort(PAD_CH_R, MODE_NOTE_LOOP, DIM);
            outShort(PAD_CH_R, MODE_NOTE_SAMPLE, DIM);
            outShort(PAD_CH_R, MODE_NOTE_STEMS, DIM);
            outShort(0x90, ACAPELLA_NOTE, DIM);
            outShort(0x90, INSTRUMENTAL_NOTE, DIM);
            outShort(0x91, ACAPELLA_NOTE, DIM);
            outShort(0x91, INSTRUMENTAL_NOTE, DIM);
            outShort(FADE_FX_STATUS, FADE_FX_NOTE_A, DIM);
            outShort(FADE_FX_STATUS, FADE_FX_NOTE_B, DIM);
        }, true);

        engine.beginTimer(300, function() {
            refreshPflLeds();
        }, true);

        engine.beginTimer(600, function() {
            for (var i = 0; i < padNotes.length; i++) {
                outShort(0x94, padNotes[i], DIM);
                outShort(0x95, padNotes[i], DIM);
            }
            setModeLed('DECK1', 'CUE');
            setModeLed('DECK2', 'CUE');
        }, true);

        engine.beginTimer(1000, function() {
            outShort(0x90, 0x00, DIM);
            outShort(0x91, 0x00, DIM);
            outShort(0x90, 0x01, DIM);
            outShort(0x91, 0x01, DIM);
            outShort(0x90, 0x02, DIM);
            outShort(0x91, 0x02, DIM);
            outShort(0x90, ACAPELLA_NOTE, DIM);
            outShort(0x91, ACAPELLA_NOTE, DIM);
            outShort(0x90, INSTRUMENTAL_NOTE, DIM);
            outShort(0x91, INSTRUMENTAL_NOTE, DIM);
            outShort(FADE_FX_STATUS, FADE_FX_NOTE_A, DIM);
            outShort(FADE_FX_STATUS, FADE_FX_NOTE_B, DIM);
        }, true);
    };

    that.handlePfl = function(channel, control, value, status, group) {
        if (!value) {
            return;
        }
        var current = engine.getValue(group, 'pfl');
        engine.setValue(group, 'pfl', current ? 0 : 1);
    };

    that.cyclePadMode = function(channel, control, value, status, group) {
        if (!value) {
            return;
        }
        var deck = DECK_PAD_CHANNEL[channel];
        var sequence = ['CUE', 'LOOP', 'PADFX', 'SAMPLER', 'STEMS'];
        var current = deckPadMode[deck];
        var index = 0;
        for (var i = 0; i < sequence.length; i++) {
            if (sequence[i] === current) {
                index = i;
                break;
            }
        }
        index = (index + 1) % sequence.length;
        applyPadMode(deck, sequence[index]);
    };

    that.handlePad = function(channel, control, value, status, group) {
        var deck = DECK_PAD_CHANNEL[channel];
        var modeName = deckPadMode[deck];
        var padNum = PAD_NUM_CONTROL_BYTE[control];

        if (modeName === undefined) {
            return;
        }

        if (modeName === 'PADFX') {
            handlePadFx(deck, padNum, value ? 1 : 0);
            var isMomentary = (padNum === 'PAD1' || padNum === 'PAD2' || padNum === 'PAD3' || padNum === 'PAD4');
            if (isMomentary) {
                sendPadLed(deck, PAD_NUM_CONTROL_BYTE[padNum], value ? ON : DIM);
            } else {
                engine.beginTimer(20, function() {
                    refreshPadFxLightLeds();
                }, true);
            }
            return;
        }

        var padDefinition = PAD_MAPPINGS[deck][padNum][modeName];
        padDefinition.handle(value ? 1 : 0);

        if (modeName === 'CUE' && padNum !== undefined) {
            var deckNum = script.deckFromGroup(group);
            var cueNum = parseInt(padNum.replace('PAD', ''), 10);
            var hcEnabled = engine.getValue('[Channel' + deckNum + ']', 'hotcue_' + cueNum + '_enabled');
            sendPadLed(deck, PAD_NUM_CONTROL_BYTE[padNum], hcEnabled ? ON : DIM);
        }
    };

    that.jogTouch = function(channel, control, value, status, group) {
        var deck = script.deckFromGroup(group);
        if (value > 0) {
            if (!engine.isScratching(deck)) {
                engine.scratchEnable(deck, RESOLUTION, RECORD_SPEED, ALPHA, BETA, RAMP_DOWN);
            }
        } else if (engine.isScratching(deck)) {
            engine.scratchDisable(deck, RAMP_UP);
        }
    };

    that.wheelTurn = function(channel, control, value, status, group) {
        var movement = 0;
        if (value === 1) {
            movement = 1;
        } else if (value === 127) {
            movement = -1;
        }
        if (movement === 0) {
            return;
        }
        var deck = script.deckFromGroup(group);
        if (engine.isScratching(deck)) {
            engine.scratchTick(deck, movement);
        } else {
            engine.setValue(group, 'jog', movement);
        }
    };

    that.acapella = function(channel, control, value, status, group) {
        if (!value) {
            return;
        }
        var deck = script.deckFromGroup(group);
        if (acapellaLedState[deck]) {
            acapellaLedState[deck] = false;
            setAcapellaLed(deck, false);
            if (stemIsolationMode[deck] === 1) {
                restoreStemMutes(deck);
            }
        } else {
            acapellaLedState[deck] = true;
            setAcapellaLed(deck, true);
            instrumentalLedState[deck] = false;
            setInstrumentalLed(deck, false);
            applyStemIsolation(deck, 1);
        }
    };

    that.instrumental = function(channel, control, value, status, group) {
        if (!value) {
            return;
        }
        var deck = script.deckFromGroup(group);
        if (instrumentalLedState[deck]) {
            instrumentalLedState[deck] = false;
            setInstrumentalLed(deck, false);
            if (stemIsolationMode[deck] === 2) {
                restoreStemMutes(deck);
            }
        } else {
            instrumentalLedState[deck] = true;
            setInstrumentalLed(deck, true);
            acapellaLedState[deck] = false;
            setAcapellaLed(deck, false);
            applyStemIsolation(deck, 2);
        }
    };

    that.fadeFx = function(channel, control, value, status, group) {
        if (!value) {
            return;
        }
        fadeFxEnabled = !fadeFxEnabled;
        if (fadeFxEnabled) {
            startFadeFxBlink();
            fadeFxSavedSlot2[1] = engine.getValue(FX1_SLOT2, 'enabled');
            fadeFxSavedSlot3[1] = engine.getValue(FX1_SLOT3, 'enabled');
            fadeFxSavedSlot2[2] = engine.getValue(FX2_SLOT2, 'enabled');
            fadeFxSavedSlot3[2] = engine.getValue(FX2_SLOT3, 'enabled');
            engine.setValue(FX1_SLOT2, 'enabled', 0);
            engine.setValue(FX1_SLOT3, 'enabled', 0);
            engine.setValue(FX2_SLOT2, 'enabled', 0);
            engine.setValue(FX2_SLOT3, 'enabled', 0);
            engine.setValue(FX1_SLOT1, 'enabled', 1);
            engine.setValue(FX2_SLOT1, 'enabled', 1);
            engine.setParameter(FX_UNIT_1, 'mix', 0);
            engine.setParameter(FX_UNIT_2, 'mix', 0);
        } else {
            stopFadeFxBlink();
            engine.setValue(FX1_SLOT2, 'enabled', fadeFxSavedSlot2[1] ? 1 : 0);
            engine.setValue(FX1_SLOT3, 'enabled', fadeFxSavedSlot3[1] ? 1 : 0);
            engine.setValue(FX2_SLOT2, 'enabled', fadeFxSavedSlot2[2] ? 1 : 0);
            engine.setValue(FX2_SLOT3, 'enabled', fadeFxSavedSlot3[2] ? 1 : 0);
            engine.setParameter(FX_UNIT_1, 'mix', 0);
            engine.setParameter(FX_UNIT_2, 'mix', 0);
        }
    };

    that.fadeFxShift = function(channel, control, value, status, group) {
        if (!value) {
            return;
        }
        fadeFxPresetIndex = (fadeFxPresetIndex + 1) % FADE_FX_PRESETS.length;
    };

    that.fadeFxCrossfader = function(channel, control, value, status, group) {
        var x = (value - 64) / 63.0;
        engine.setValue('[Master]', 'crossfader', x);

        if (!fadeFxEnabled) {
            return;
        }
        var deck1Amount = x > 0 ? x : 0;
        var deck2Amount = x < 0 ? -x : 0;

        engine.setParameter(FX_UNIT_1, 'mix', deck1Amount);
        engine.setParameter(FX_UNIT_2, 'mix', deck2Amount);
    };

    that.lightMode = function(channel, control, value, status, group) {
        if (USE_LED_SYSEX && value) {
            outSysex([0xF0, 0x7E, 0x00, 0x06, 0x01, 0xF7]);
        }
    };

    that.shutdown = function() {
        if (heartbeatTimer) {
            engine.stopTimer(heartbeatTimer);
            heartbeatTimer = 0;
        }
        if (fadeFxTimer) {
            engine.stopTimer(fadeFxTimer);
            fadeFxTimer = 0;
        }
        if (partyLightVuTimer) {
            engine.stopTimer(partyLightVuTimer);
            partyLightVuTimer = 0;
        }
        if (USE_PARTY_LIGHTS) {
            outShort(PARTY_LIGHT_STATUS, PARTY_LIGHT_RED, 0);
            outShort(PARTY_LIGHT_STATUS, PARTY_LIGHT_GREEN, 0);
            outShort(PARTY_LIGHT_STATUS, PARTY_LIGHT_BLUE, 0);
        }
        var padNotes = [0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B];
        for (var i = 0; i < padNotes.length; i++) {
            midi.sendShortMsg(PAD_CH_L, padNotes[i], OFF);
            midi.sendShortMsg(PAD_CH_R, padNotes[i], OFF);
        }
        midi.sendShortMsg(PAD_CH_L, MODE_NOTE_CUE, DIM);
        midi.sendShortMsg(PAD_CH_L, MODE_NOTE_LOOP, DIM);
        midi.sendShortMsg(PAD_CH_L, MODE_NOTE_SAMPLE, DIM);
        midi.sendShortMsg(PAD_CH_L, MODE_NOTE_STEMS, DIM);
        midi.sendShortMsg(PAD_CH_R, MODE_NOTE_CUE, DIM);
        midi.sendShortMsg(PAD_CH_R, MODE_NOTE_LOOP, DIM);
        midi.sendShortMsg(PAD_CH_R, MODE_NOTE_SAMPLE, DIM);
        midi.sendShortMsg(PAD_CH_R, MODE_NOTE_STEMS, DIM);
        midi.sendShortMsg(0x90, ACAPELLA_NOTE, DIM);
        midi.sendShortMsg(0x90, INSTRUMENTAL_NOTE, DIM);
        midi.sendShortMsg(0x91, ACAPELLA_NOTE, DIM);
        midi.sendShortMsg(0x91, INSTRUMENTAL_NOTE, DIM);
        midi.sendShortMsg(FADE_FX_STATUS, FADE_FX_NOTE_A, DIM);
        midi.sendShortMsg(FADE_FX_STATUS, FADE_FX_NOTE_B, DIM);

        forEach([0x90, 0x91], function(deck) {
            forEach([0x00, 0x01, 0x02], function(control) {
                midi.sendShortMsg(deck, control, OFF);
            });
        });
        forEach([0x80, 0x81], function(deck) {
            midi.sendShortMsg(deck, PFL_CONTROL, OFF);
        });
    };

    return that;
})();