// DJControl_Inpulse_300_script.js
//
// ***************************************************************************
// * Mixxx mapping script file for the Hercules DJControl Inpulse 300mk2.
// * Author: DJ Phatso, contributions by Kerrick Staley
// * Version 1.0 (August 2023)
// * Forum: https://www.mixxx.org/forums/viewtopic.php?f=7&t=12599
//
// * Based on Hercules DJControl Inpulse 300 mapping released with Mixxx v2.3.0
//
// *  -Remapped LOOP and VINYL section according to new DJControl 300 MK2 layout
// *  -FX section "Depth" knob works a SuperKnob / "Beat" works as Dry/Wet for Effect rack  
// *  -Fix for pad 8 LED in Deck A PAD Mode 5 (FX)
// *  -Fix soft-takeover for Pitch sliders Deck1/Deck2 
// ****************************************************************************
var DJCi300mk2 = {};
///////////////////////////////////////////////////////////////
//                       USER OPTIONS                        //
///////////////////////////////////////////////////////////////

// How fast scratching is.
DJCi300mk2.scratchScale = 1.0;

// How much faster seeking (shift+scratch) is than scratching.
DJCi300mk2.scratchShiftMultiplier = 4;

// How fast bending is.
DJCi300mk2.bendScale = 1.0;

// Other scratch related options
DJCi300mk2.kScratchActionNone = 0;
DJCi300mk2.kScratchActionScratch = 1;
DJCi300mk2.kScratchActionSeek = 2;
DJCi300mk2.kScratchActionBend = 3;

DJCi300mk2.vuMeterUpdateMaster = function(value, _group, _control) {
    value = (value * 122) + 5;
    midi.sendShortMsg(0xB0, 0x40, value);
    midi.sendShortMsg(0xB0, 0x41, value);
};

DJCi300mk2.vuMeterUpdateDeck = function(value, group, _control, _status) {
    value = (value * 122) + 5;
    var status = (group === "[Channel1]") ? 0xB1 : 0xB2;
    midi.sendShortMsg(status, 0x40, value);
};

DJCi300mk2.init = function() {
    // Scratch button state
    DJCi300mk2.scratchButtonState = true;
    // Scratch Action
    DJCi300mk2.scratchAction = {
    1: DJCi300mk2.kScratchActionNone,
    2: DJCi300mk2.kScratchActionNone
    };

    // Turn On Vinyl buttons LED(one for each deck).
    midi.sendShortMsg(0x94, 0x01, 0x7F);
    midi.sendShortMsg(0x95, 0x01, 0x7F);

    //Turn On Browser button LED
    midi.sendShortMsg(0x90, 0x04, 0x05);

   //Softtakeover for Pitch fader
   engine.softTakeover("[Channel1]", "rate", true);
   engine.softTakeover("[Channel2]", "rate", true);
   engine.softTakeoverIgnoreNextValue("[Channel1]", "rate");
   engine.softTakeoverIgnoreNextValue("[Channel2]", "rate");

   // Connect the VUMeters
    engine.connectControl("[Channel1]", "VuMeter", "DJCi300mk2.vuMeterUpdateDeck");
	engine.getValue("[Channel1]", "VuMeter", "DJCi300mk2.vuMeterUpdateDeck");
    engine.connectControl("[Channel2]", "VuMeter", "DJCi300mk2.vuMeterUpdateDeck");
	engine.getValue("[Channel2]", "VuMeter", "DJCi300mk2.vuMeterUpdateDeck");
    engine.connectControl("[Master]", "VuMeterL", "DJCi300mk2.vuMeterUpdateMaster");
    engine.connectControl("[Master]", "VuMeterR", "DJCi300mk2.vuMeterUpdateMaster");
	engine.getValue("[Master]", "VuMeterL", "DJCi300mk2.vuMeterUpdateMaster");
    engine.getValue("[Master]", "VuMeterR", "DJCi300mk2.vuMeterUpdateMaster");

    // Ask the controller to send all current knob/slider values over MIDI, which will update
    // the corresponding GUI controls in MIXXX.
    midi.sendShortMsg(0xB0, 0x7F, 0x7F);
};

// The Vinyl button, used to enable or disable scratching on the jog wheels (One per deck).
DJCi300mk2.vinylButton = function(_channel, _control, value, status, _group) {
    if (value) {
        if (DJCi300mk2.scratchButtonState) {
            DJCi300mk2.scratchButtonState = false;
            midi.sendShortMsg(status, 0x03, 0x00);
        } else {
            DJCi300mk2.scratchButtonState = true;
            midi.sendShortMsg(status, 0x03, 0x7F);
        }
    }
};

DJCi300mk2._scratchEnable = function(deck) {
    var alpha = 1.0/8;
    var beta = alpha/32;
    engine.scratchEnable(deck, 248, 33 + 1/3, alpha, beta);
};

DJCi300mk2._convertWheelRotation = function(value) {
    // When you rotate the jogwheel, the controller always sends either 0x1
    // (clockwise) or 0x7F (counter clockwise). 0x1 should map to 1, 0x7F
    // should map to -1 (IOW it's 7-bit signed).
    return value < 0x40 ? 1 : -1;
};

// The touch action on the jog wheel's top surface
DJCi300mk2.wheelTouch = function(channel, control, value, _status, _group) {
    var deck = channel;
    if (value > 0) {
        //  Touching the wheel.
        if (engine.getValue("[Channel" + deck + "]", "play") !== 1 || DJCi300mk2.scratchButtonState) {
            DJCi300mk2._scratchEnable(deck);
            DJCi300mk2.scratchAction[deck] = DJCi300mk2.kScratchActionScratch;
        } else {
            DJCi300mk2.scratchAction[deck] = DJCi300mk2.kScratchActionBend;
        }
    } else {
        // Released the wheel.
        engine.scratchDisable(deck);
        DJCi300mk2.scratchAction[deck] = DJCi300mk2.kScratchActionNone;
    }
};

// The touch action on the jog wheel's top surface while holding shift
DJCi300mk2.wheelTouchShift = function(channel, control, value, _status, _group) {
    var deck = channel - 3;
    // We always enable scratching regardless of button state.
    if (value > 0) {
        DJCi300mk2._scratchEnable(deck);
        DJCi300mk2.scratchAction[deck] = DJCi300mk2.kScratchActionSeek;
    } else {
        // Released the wheel.
        engine.scratchDisable(deck);
        DJCi300mk2.scratchAction[deck] = DJCi300mk2.kScratchActionNone;
    }
};

// Scratching on the jog wheel (rotating it while pressing the top surface)
DJCi300mk2.scratchWheel = function(channel, control, value, status, _group) {
    var deck;
    switch (status) {
    case 0xB1:
    case 0xB4:
        deck  = 1;
        break;
    case 0xB2:
    case 0xB5:
        deck  = 2;
        break;
    default:
        return;
    }
    var interval = DJCi300mk2._convertWheelRotation(value);
    var scratchAction = DJCi300mk2.scratchAction[deck];
    if (scratchAction === DJCi300mk2.kScratchActionScratch) {
        engine.scratchTick(deck, interval * DJCi300mk2.scratchScale);
    } else if (scratchAction === DJCi300mk2.kScratchActionSeek) {
        engine.scratchTick(deck,
            interval *  DJCi300mk2.scratchScale *
            DJCi300mk2.scratchShiftMultiplier);
    } else {
        engine.setValue(
            "[Channel" + deck + "]", "jog", interval * DJCi300mk2.bendScale);
    }
};

// Bending on the jog wheel (rotating using the edge)
DJCi300mk2.bendWheel = function(channel, control, value, _status, _group) {
    var interval = DJCi300mk2._convertWheelRotation(value);
    engine.setValue(
        "[Channel" + channel + "]", "jog", interval * DJCi300mk2.bendScale);
};

DJCi300mk2.shutdown = function() {
    midi.sendShortMsg(0xB0, 0x7F, 0x00);
};
