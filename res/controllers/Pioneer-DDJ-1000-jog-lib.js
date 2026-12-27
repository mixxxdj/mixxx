// Pioneer DDJ-1000 jog-display protocol, shared by the MIDI mapping (SysEx
// handshake that unlocks the HID performance mode) and the HID mapping (jog
// screen packets). Pure functions, no Mixxx API.
//
//   MIDI SysEx: arm poll 50 01, handshake 0x12/0x13/0x14.
//   HID:        0x21 status, 0x2F beat grid, 0x2B artwork, 0x2C waveform,
//               0x30/0x2D hot cues.

// eslint-disable-next-line no-var
var DDJ1000Jog = (function() {
    "use strict";

    // -----------------------------------------------------------------------
    // Handshake
    // -----------------------------------------------------------------------
    var FNV_OFF = 0x811c9dc5;
    var FNV_PRIME = 0x01000193;

    // k = FNV1a(~"PioneerD"), the same on every unit.
    var K = 0x680131fb;

    // Fixed tag-5 block of 0x14; the unit checks it against a constant.
    var TAG5 = [0x87, 0xa0, 0x8e, 0xea, 0xc0, 0x90, 0x34, 0x76, 0x0b, 0x90];

    // Pioneer SysEx envelope: F0 00 40 05 00 00 02 00 00 <type><len> <blocks> F7
    var HDR = [0xf0, 0x00, 0x40, 0x05, 0x00, 0x00, 0x02, 0x00, 0x00];

    function fnv1a(bytes) {
        var h = FNV_OFF;
        for (var i = 0; i < bytes.length; i++) {
            h = Math.imul(h ^ (bytes[i] & 0xff), FNV_PRIME) >>> 0;
        }
        return h >>> 0;
    }

    function be32(value) {
        value = value >>> 0;
        return [(value >>> 24) & 0xff, (value >>> 16) & 0xff,
            (value >>> 8) & 0xff, value & 0xff];
    }

    // One nibble per byte, MSB first.
    function nibblesOf(bytesArray) {
        var out = [];
        for (var i = 0; i < bytesArray.length; i++) {
            out.push((bytesArray[i] >>> 4) & 0xf);
            out.push(bytesArray[i] & 0xf);
        }
        return out;
    }

    function valueFromNibbles(nb) {
        var v = 0;
        for (var i = 0; i < nb.length; i++) {
            v = ((v << 4) | (nb[i] & 0xf)) >>> 0;
        }
        return v >>> 0;
    }

    function block(tag, data) {
        return [tag, data.length + 2].concat(data);
    }

    function wrap(msgType, blocks) {
        var payload = [msgType, 2 + blocks.length].concat(blocks);
        return HDR.concat(payload).concat([0xf7]);
    }

    // Arms the unit for the handshake.
    function buildArm() {
        return HDR.concat([0x50, 0x01, 0xf7]);
    }

    // Asks the unit to report every fader and knob position (14-bit CCs on
    // all decks and the mixer).
    function buildRequestState() {
        return HDR.concat([0x03, 0x01, 0xf7]);
    }

    // 8-bit data as 7-bit SysEx bytes, one LSB-first bit stream.
    function pack7(data) {
        var out = [];
        var acc = 0;
        var bits = 0;
        for (var i = 0; i < data.length; i++) {
            acc |= (data[i] & 0xff) << bits;
            bits += 8;
            while (bits >= 7) {
                out.push(acc & 0x7f);
                acc >>>= 7;
                bits -= 7;
            }
        }
        if (bits > 0) {
            out.push(acc & 0x7f);
        }
        return out;
    }

    function asciiPadded(text, length) {
        var out = [];
        for (var i = 0; i < length; i++) {
            out.push(i < text.length ? text.charCodeAt(i) & 0x7f : 0);
        }
        return out;
    }

    // BEAT FX screen, shown while software is connected:
    //   0x0a effect name: 00 + 32 ASCII bytes, 7-bit packed.
    //   0x0b beat value: 5 ASCII bytes, 7-bit packed.
    //   0x0c BPM x 100 as four nibbles, MSB first.
    function buildFxName(name) {
        var packed = pack7([0x00].concat(asciiPadded(name, 32)));
        return HDR.concat([0x00, 0x0a, 0x00, packed.length + 2, 0x00, packed.length])
            .concat(packed).concat([0xf7]);
    }

    function buildFxBeat(text) {
        return HDR.concat([0x00, 0x0b]).concat(pack7(asciiPadded(text, 5))).concat([0xf7]);
    }

    // tap: hides the AUTO label next to the BPM.
    function buildFxBpm(bpm, tap) {
        var v = Math.max(0, Math.min(0xffff, Math.round(bpm * 100)));
        return HDR.concat([0x00, 0x0c, 0x00, 0x00, (v >> 12) & 0xf, (v >> 8) & 0xf,
            (v >> 4) & 0xf, v & 0xf, tap ? 0x01 : 0x00, 0x00, 0xf7]);
    }

    // FX screen defaults sent once after the handshake.
    var DECK_VIEW_HEX = [
        "f00040050000020000000a0028002600183d3a0564502a5440141a0469130000000000000000000000000000000000000000000000f7",
        "f00040050000020000000b310000000000f7",
        "f00040050000020000000c0000020e0e000000f7",
    ];

    function hexToBytes(h) {
        var out = [];
        for (var i = 0; i + 1 < h.length; i += 2) {
            out.push(parseInt(h.substr(i, 2), 16));
        }
        return out;
    }

    function deckViewSysex() {
        return DECK_VIEW_HEX.map(hexToBytes);
    }

    // Host challenge: 8 bytes (not all-00, not all-FF).
    function buildMsg12(hostChallenge) {
        var blocks = block(1, strBytes("PioneerDJ"))
            .concat(block(2, strBytes("rekordbox")))
            .concat(block(3, nibblesOf(hostChallenge)));
        return wrap(0x12, blocks);
    }

    // FNV1a(BE(r) ++ BE(k ^ r)).
    function hostAnswer(r) {
        var kr = (K ^ r) >>> 0;
        return fnv1a(be32(r).concat(be32(kr)));
    }

    // The unit's expected 0x13 tag-4 answer: FNV1a(challenge ++ BE(k ^ r)).
    function predictUnitAnswer(hostChallenge, r) {
        var kr = (K ^ r) >>> 0;
        return fnv1a(hostChallenge.concat(be32(kr)));
    }

    function buildMsg14(r) {
        const answer = hostAnswer(r);
        var blocks = block(1, strBytes("PioneerDJ"))
            .concat(block(2, strBytes("rekordbox")))
            .concat(block(4, nibblesOf(be32(answer))))
            .concat(block(5, nibblesOf(TAG5)));
        return wrap(0x14, blocks);
    }

    // Validate envelope, return the [type][len][blocks] payload, or null.
    function strip(sysex) {
        var s = toBytes(sysex);
        if (s.length < 12 || s[0] !== 0xf0 || s[s.length - 1] !== 0xf7) {
            return null;
        }
        if (s[1] !== 0x00 || s[2] !== 0x40 || s[3] !== 0x05 ||
            s[4] !== 0x00 || s[5] !== 0x00 || s[6] !== 0x02 || s[7] !== 0x00) {
            return null;
        }
        return s.slice(9, s.length - 1);
    }

    function tlv(blocks) {
        var out = {};
        var i = 0;
        while (i + 1 < blocks.length) {
            var tag = blocks[i];
            var blen = blocks[i + 1];
            if (blen < 2) {
                break;
            }
            out[tag] = blocks.slice(i + 2, i + blen);
            i += blen;
        }
        return out;
    }

    function msgType(sysex) {
        var body = strip(sysex);
        return body === null ? null : body[0];
    }

    function isReady(sysex) {
        return msgType(sysex) === 0x11;
    }

    function isAccept(sysex) {
        return msgType(sysex) === 0x15;
    }

    // Parse the unit's 0x13 reply -> { r, unitAnswer }, or null.
    function parse13(sysex) {
        var body = strip(sysex);
        if (body === null || body[0] !== 0x13) {
            return null;
        }
        var fields = tlv(body.slice(2));
        return {
            r: fields[3] ? valueFromNibbles(fields[3]) : null,
            unitAnswer: fields[4] ? valueFromNibbles(fields[4]) : null,
        };
    }

    // -----------------------------------------------------------------------
    // HID jog-display packets
    // -----------------------------------------------------------------------
    var REPORT_LEN = 64;
    var MSG_STATUS = 0x21, MSG_ART = 0x2b, MSG_WAVE = 0x2c, MSG_BEATGRID = 0x2f;
    var WAVE_POINTS = 600, WAVE_POINT_LEN = 7, WAVE_MAX_H = 40;
    var WAVE_BYTES = WAVE_POINTS * WAVE_POINT_LEN; // 4200
    var ART_MAX = 0x2800; // 10240

    function rgb565(r, g, b) {
        return (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)) & 0xffff;
    }

    function clamp(v, lo, hi) {
        v = Math.round(v);
        return v < lo ? lo : (v > hi ? hi : v);
    }

    // One 7-byte waveform column: RGB565 colours, heights 0..40 px. The inner
    // bar is drawn over the outer one; colOuter 0 selects preset colour 0..7.
    function wavePoint(hOuter, hInner, colOuter, colInner, preset) {
        preset = preset || 0;
        var ho = clamp(hOuter, 0, WAVE_MAX_H);
        var hi = clamp(hInner, 0, ho);
        return [colOuter & 0xff, (colOuter >> 8) & 0xff,
            colInner & 0xff, (colInner >> 8) & 0xff,
            ho, hi, preset & 7];
    }

    function hdr(deck, msg, idx, total) {
        return [(deck << 4) & 0xf0, msg, idx & 0xff, (idx >> 8) & 0xff,
            total & 0xff, (total >> 8) & 0xff];
    }

    function padTo(arr, n) {
        var out = arr.slice(0);
        while (out.length < n) {
            out.push(0);
        }
        return out;
    }

    // 600 columns as 0x2C packets: packet 1 = header + flags + 57 data bytes,
    // then 58 data bytes per packet.
    function wavePackets(deck, points, centered, enable) {
        var data = [];
        for (var p = 0; p < points.length; p++) {
            data = data.concat(points[p]);
        }
        if (data.length !== WAVE_BYTES) {
            throw new Error("need exactly " + WAVE_POINTS + " columns");
        }
        var first = 57, rest = 58;
        var total = 1 + Math.ceil((data.length - first) / rest);
        var flags = (enable === false ? 0 : 0x80) | (centered ? 0x40 : 0);
        var pkts = [padTo(hdr(deck, MSG_WAVE, 1, total)
            .concat([flags]).concat(data.slice(0, first)), REPORT_LEN)];
        for (var n = 2; n <= total; n++) {
            var off = rest * n - 59;
            pkts.push(padTo(hdr(deck, MSG_WAVE, n, total)
                .concat(data.slice(off, off + rest)), REPORT_LEN));
        }
        return pkts;
    }

    // 0x2B artwork, a baseline 80x80 JPEG of at most ART_MAX bytes: packet 1 =
    // header + u16 size + 56 bytes, then 58 bytes per packet. An empty blob
    // (one packet, size 0) clears the artwork, as rekordbox does.
    function artPackets(deck, blob) {
        if (blob.length > ART_MAX) {
            throw new Error("artwork must be <= " + ART_MAX + " bytes");
        }
        var first = 56, rest = 58;
        var total = 1 + Math.max(0, Math.ceil((blob.length - first) / rest));
        var pkts = [padTo(hdr(deck, MSG_ART, 1, total)
            .concat([blob.length & 0xff, (blob.length >> 8) & 0xff])
            .concat(blob.slice(0, first)), REPORT_LEN)];
        for (var n = 2; n <= total; n++) {
            var off = rest * n - 60;
            pkts.push(padTo(hdr(deck, MSG_ART, n, total)
                .concat(blob.slice(off, off + rest)), REPORT_LEN));
        }
        return pkts;
    }

    // 0x2F beat grid: u16 LE count, then per beat its bar position (1..4) and
    // time (u24 LE ms), 58 bytes per packet. beats = [{bar, ms}, ...].
    function beatgridPackets(deck, beats) {
        var body = [beats.length & 0xff, (beats.length >> 8) & 0xff];
        for (var i = 0; i < beats.length; i++) {
            var ms = beats[i].ms | 0;
            body.push(beats[i].bar & 0xff, ms & 0xff, (ms >> 8) & 0xff, (ms >> 16) & 0xff);
        }
        const first = 58, rest = 58;
        var total = 1 + Math.max(0, Math.ceil((body.length - first) / rest));
        var pkts = [padTo(hdr(deck, MSG_BEATGRID, 1, total)
            .concat(body.slice(0, first)), REPORT_LEN)];
        for (var n = 2; n <= total; n++) {
            var off = first + rest * (n - 2);
            pkts.push(padTo(hdr(deck, MSG_BEATGRID, n, total)
                .concat(body.slice(off, off + rest)), REPORT_LEN));
        }
        return pkts;
    }

    // A constant-tempo beat list from firstBeatMs to durationMs.
    function makeBeats(bpm, durationMs, firstBeatMs) {
        if (!(bpm > 0) || !(durationMs > 0)) {
            return [];
        }
        var period = 60000.0 / bpm;
        var beats = [];
        var bar = 1;
        for (var t = firstBeatMs || 0; t < durationMs; t += period) {
            beats.push({bar: bar, ms: Math.round(t)});
            bar = bar >= 4 ? 1 : bar + 1;
        }
        return beats;
    }

    // -----------------------------------------------------------------------
    // 0x21 status: a captured frame with the known fields patched in.
    // -----------------------------------------------------------------------
    var STATUS_TEMPLATE = [
        0x10, 0x21, 0x18, 0x0a, 0x11, 0x81, 0x00, 0x00, 0x00, 0xb4,
        0x00, 0x00, 0x00, 0x15, 0x00, 0x02, 0x01, 0x39, 0x03, 0x00,
        0x00, 0x86, 0x40, 0xd3, 0xff, 0x00, 0x00, 0x80, 0x00, 0x00,
        0x00, 0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x86, 0x40,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x15, 0x00, 0x00, 0x01, 0x00,
        0x02, 0x0d, 0x00, 0x00];

    function putU24le(r, at, v) {
        r[at] = v & 0xff;
        r[at + 1] = (v >> 8) & 0xff;
        r[at + 2] = (v >> 16) & 0xff;
    }

    // Minutes, seconds, milliseconds (u16 LE): 0:09.388 = 00 09 84 01.
    function timeBytes(ms) {
        ms = Math.max(0, Math.round(ms));
        var sec = Math.floor(ms / 1000);
        return [Math.min(255, Math.floor(sec / 60)), sec % 60,
            (ms % 1000) & 0xff, ((ms % 1000) >> 8) & 0xff];
    }

    // Loop length label indexes (0x21 byte 10); 1 is "--".
    var LOOP_LABELS = [[1 / 128, 3], [1 / 64, 4], [1 / 32, 5], [1 / 16, 6],
        [1 / 8, 7], [1 / 4, 8], [1 / 3, 9], [1 / 2, 10], [3 / 4, 11], [1, 12],
        [2, 13], [4, 14], [8, 15], [16, 16], [32, 17], [64, 18], [128, 19],
        [256, 20], [512, 21]];

    // The label for a loop of `beats` beats (within 2 %), else "--".
    function loopSizeIndex(beats) {
        if (beats > 0) {
            for (var i = 0; i < LOOP_LABELS.length; i++) {
                if (Math.abs(beats / LOOP_LABELS[i][0] - 1) < 0.02) {
                    return LOOP_LABELS[i][1];
                }
            }
        }
        return 0x01;
    }

    // One 64-byte status report. opts: {deck, trackLoaded, master, sync,
    // paused, touched, slip, onAir, ringLit, durationMs, elapsedMs, cueMs,
    // bpm, ratePct, loop, keyCode, keyShift, tempoRange}; missing fields keep
    // the template value.
    //
    //   2      bit0 SLIP (red screen), bit1 paused (dim platter, red playhead)
    //   3      bit1 on air (bright screen), bit4 touched (red playhead)
    //   4      bit0 jog ring lit, bits 4-6 tempo range index + 1
    //   5      bit7 MASTER icon, bits 4-5 SYNC icon
    //   9      0x10 no track, bit3 loop fields valid
    //   10     loop length label
    //   11-14  elapsed, 15-18 track length (timeBytes)
    //   21-22  BPM u16 LE ((tenths << 12) | whole), repeated at 38-39
    //   23-24  tempo in 0.01 % (s16 LE)
    //   25-27  loop in, 28-30 loop out (u24 LE ms; bit 23 of loop in = off)
    //   31-33  CUE, 55-57 active cue (u24 LE ms), 58 cue set
    //   60     key code, 61 key shift + 13
    function statusPacket(opts) {
        var r = STATUS_TEMPLATE.slice(0);
        r[0] = (opts.deck << 4) & 0xf0;
        if (opts.trackLoaded === false) {
            r[9] = 0x10;
        }
        r[5] = (opts.master ? 0x80 : 0x00) | (r[5] & 0x7f);
        r[5] = (opts.sync ? 0x10 : 0x00) | (r[5] & ~0x30 & 0xff);
        if (opts.paused) {
            r[2] |= 0x02;
        }
        if (opts.touched) {
            r[3] |= 0x10;
        }
        if (opts.slip) {
            r[2] |= 0x01;
        }
        if (typeof opts.onAir === "boolean") {
            r[3] = opts.onAir ? (r[3] | 0x02) : (r[3] & ~0x02);
        }
        if (opts.ringLit === false) {
            r[4] &= ~0x01;
        }
        var i;
        if (typeof opts.elapsedMs === "number" && opts.elapsedMs >= 0) {
            var e = timeBytes(opts.elapsedMs);
            for (i = 0; i < 4; i++) {
                r[11 + i] = e[i];
            }
        }
        if (typeof opts.durationMs === "number" && opts.durationMs > 0) {
            var d = timeBytes(opts.durationMs);
            for (i = 0; i < 4; i++) {
                r[15 + i] = d[i];
            }
        }
        if (typeof opts.cueMs === "number") {
            if (opts.cueMs >= 0) {
                var c = Math.round(opts.cueMs);
                putU24le(r, 31, c);
                putU24le(r, 55, c);
                r[58] = 0x01;
            } else {
                putU24le(r, 31, 0);
                putU24le(r, 55, 0);
                r[58] = 0x00;
            }
        }
        if (typeof opts.bpm === "number" && opts.bpm > 0) {
            var t = Math.round(opts.bpm * 10);
            var v = (((t % 10) << 12) | (Math.floor(t / 10) & 0xfff)) & 0xffff;
            r[21] = r[38] = v & 0xff;
            r[22] = r[39] = (v >> 8) & 0xff;
        }
        if (typeof opts.ratePct === "number") {
            var p = clamp(opts.ratePct * 100, -32768, 32767) & 0xffff;
            r[23] = p & 0xff;
            r[24] = (p >> 8) & 0xff;
        }
        // opts.loop = {inMs, outMs, active, beats}, or null for no loop.
        if (opts.loop && opts.loop.inMs >= 0 && opts.loop.outMs > opts.loop.inMs) {
            var lin = Math.round(opts.loop.inMs) & 0x7fffff;
            r[9] |= 0x08;
            putU24le(r, 25, opts.loop.active ? lin : lin | 0x800000);
            putU24le(r, 28, Math.round(opts.loop.outMs) & 0x7fffff);
            r[10] = opts.loop.active ? loopSizeIndex(opts.loop.beats) : 0x00;
        } else if (opts.loop === null) {
            putU24le(r, 25, 0x800000);
            putU24le(r, 28, 0);
            r[10] = 0x00;
        }
        if (typeof opts.keyCode === "number") {
            r[60] = (r[60] & 0x80) | (opts.keyCode & 0x1f);
        }
        if (typeof opts.keyShift === "number") {
            r[61] = 13 + clamp(Math.round(opts.keyShift), -12, 12);
        }
        if (typeof opts.tempoRange === "number") {
            r[4] = (r[4] & 0x8f) | ((tempoRangeIndex(opts.tempoRange) + 1) << 4);
        }
        return r;
    }

    // Mixxx rateRange to the tempo range label: 0 +-6 %, 1 +-10 %, 2 +-16 %,
    // 3 WIDE.
    function tempoRangeIndex(range) {
        var limits = [0.06, 0.10, 0.16];
        for (var i = 0; i < limits.length; i++) {
            if (range <= limits[i] + 1e-6) {
                return i;
            }
        }
        return 3;
    }

    // Mixxx key (1-12 major, 13-24 minor) to the unit's key code: odd major,
    // even minor next to its relative major, 0 none.
    function keyCode(key) {
        var k = Math.round(key);
        if (k >= 1 && k <= 12) {
            return 2 * k - 1;
        }
        if (k >= 13 && k <= 24) {
            return 2 * ((k - 13 + 3) % 12) + 2;
        }
        return 0;
    }

    // -----------------------------------------------------------------------
    // Colours: pads and jog screen share a palette of 1-63 along the hue
    // wheel, 127 white.
    // -----------------------------------------------------------------------
    var COLOR_WHITE = 127;
    var COLOR_ORANGE = 37;
    var PALETTE_HUES = [
        [1, 240], [5, 228], [9, 216], [13, 200], [17, 180], [21, 120], [25, 85],
        [29, 60], [33, 45], [37, 30], [41, 0], [45, 350], [49, 340], [53, 330],
        [57, 300], [61, 275],
    ];
    // Steps 1-61 with their hue, interpolated between PALETTE_HUES.
    var PALETTE_STEPS = (function() {
        var last = Infinity;
        var anchors = PALETTE_HUES.map(function(a) {
            var hue = a[1];
            while (hue > last) {
                hue -= 360;
            }
            last = hue;
            return [a[0], hue];
        });
        var steps = [];
        for (var i = 1; i < anchors.length; i++) {
            var v0 = anchors[i - 1][0], h0 = anchors[i - 1][1];
            var v1 = anchors[i][0], h1 = anchors[i][1];
            for (var v = v0; v < v1 || (i === anchors.length - 1 && v === v1); v++) {
                steps.push([v, ((h0 + (h1 - h0) * (v - v0) / (v1 - v0)) % 360 + 360) % 360]);
            }
        }
        return steps;
    })();

    // The bright palette step nearest in hue to an RGB colour; greys and pale
    // colours give white.
    function padColorFor(rgb) {
        var r = ((rgb >> 16) & 0xff) / 255;
        var g = ((rgb >> 8) & 0xff) / 255;
        var b = (rgb & 0xff) / 255;
        var max = Math.max(r, g, b);
        var range = max - Math.min(r, g, b);
        if (max === 0 || range / max < 0.25) {
            return COLOR_WHITE;
        }
        var hue;
        if (max === r) {
            hue = ((g - b) / range) % 6;
        } else if (max === g) {
            hue = (b - r) / range + 2;
        } else {
            hue = (r - g) / range + 4;
        }
        hue = (hue * 60 + 360) % 360;
        var best = COLOR_WHITE;
        var bestDistance = Infinity;
        PALETTE_STEPS.forEach(function(step) {
            var d = Math.abs(step[1] - hue);
            var distance = Math.min(d, 360 - d);
            if (distance < bestDistance) {
                best = step[0];
                bestDistance = distance;
            }
        });
        return best;
    }

    // rekordbox's 16 hot cue colours as pad colour numbers. The jog screen
    // numbers a few differently. 37 is the orange of saved loops.
    var HOTCUE_PAD_COLORS = [1, 5, 9, 14, 18, 22, 26, 30, 34, 39, 42, 45, 49, 56, 60, 62];
    var JOG_HOTCUE_COLORS = {34: 32, 37: 36, 39: 38};

    function jogCueColor(padColour) {
        return JOG_HOTCUE_COLORS.hasOwnProperty(padColour) ? JOG_HOTCUE_COLORS[padColour] : padColour;
    }

    function nearestHotCueColor(step) {
        if (step === COLOR_WHITE) {
            return COLOR_WHITE;
        }
        var best = HOTCUE_PAD_COLORS[0];
        HOTCUE_PAD_COLORS.forEach(function(c) {
            if (Math.abs(c - step) < Math.abs(best - step)) {
                best = c;
            }
        });
        return best;
    }

    // Pad colour of a hot cue: saved loops (type 4) orange, others the nearest
    // rekordbox hot cue colour.
    function hotCueColor(type, rgb) {
        if (type === 4) {
            return COLOR_ORANGE;
        }
        return nearestHotCueColor(padColorFor(rgb));
    }

    // Colours for hot cues set from the pads.
    var NEW_HOTCUE_COLORS = [
        0x28E214, 0x305AFF, 0xE62828, 0xC3AF04, 0xAA42FF, 0xFF127B, 0x10B176,
    ];
    var lastNewHotCue = -1;

    // A random one, never the same twice in a row.
    function newHotCueRgb(random) {
        var pick = random || Math.random;
        var i = Math.floor(pick() * (NEW_HOTCUE_COLORS.length - 1));
        if (lastNewHotCue >= 0 && i >= lastNewHotCue) {
            i++;
        } else if (lastNewHotCue < 0) {
            i = Math.floor(pick() * NEW_HOTCUE_COLORS.length);
        }
        lastNewHotCue = i;
        return NEW_HOTCUE_COLORS[i];
    }

    function chunked(deck, msg, body) {
        var room = REPORT_LEN - 6;
        var total = Math.max(1, Math.ceil(body.length / room));
        var pkts = [];
        for (var n = 1; n <= total; n++) {
            pkts.push(padTo(hdr(deck, msg, n, total)
                .concat(body.slice((n - 1) * room, n * room)), REPORT_LEN));
        }
        return pkts;
    }

    // 0x30 hot cue list: track length, then 16 slots of [01][colour][time].
    // cues = [{slot: 0..15, ms, color (pad colour)}, ...].
    var HOTCUE_SLOTS = 16;
    function hotCuePackets(deck, durationMs, cues) {
        var body = timeBytes(durationMs);
        var slots = [];
        var i;
        for (i = 0; i < HOTCUE_SLOTS; i++) {
            slots.push([0, 0, 0, 0, 0, 0]);
        }
        for (i = 0; i < (cues || []).length; i++) {
            var c = cues[i];
            if (c.slot >= 0 && c.slot < HOTCUE_SLOTS && c.ms >= 0) {
                slots[c.slot] = [0x01, (c.color === undefined ? 0x16 : jogCueColor(c.color)) & 0xff]
                    .concat(timeBytes(c.ms));
            }
        }
        for (i = 0; i < HOTCUE_SLOTS; i++) {
            body = body.concat(slots[i]);
        }
        return chunked(deck, 0x30, body);
    }

    // 0x2D, sent after 0x30: track length and a constant block.
    function cueInfoPackets(deck, durationMs) {
        var body = timeBytes(durationMs).concat([0x0a, 0x00]);
        for (var i = 0; i < 10; i++) {
            body = body.concat([0x9e, 0x2f, 0x27, 0x01, 0x00]);
        }
        return chunked(deck, 0x2d, body);
    }

    /**
     * An empty waveform, shown until the track is analysed.
     * @returns {number[][]} WAVE_POINTS blank columns
     */
    const emptyWavePoints = function() {
        const pts = [];
        for (let i = 0; i < WAVE_POINTS; i++) {
            pts.push(wavePoint(0, 0, 0, 0));
        }
        return pts;
    };

    // The player's waveformSummary (an ArrayBuffer with 4 bytes per entry: all,
    // low, mid, high; left and right channel alternating) as 600
    // waveform columns. Height follows the overall amplitude, normalized to
    // the track peak; colour mixes the bands (low red, mid green, high blue),
    // each normalized to its own peak and saturated.
    var WAVE_OUTER_BRIGHT = 189, WAVE_INNER_BRIGHT = 255, WAVE_INNER_FRAC = 0.5;
    var WAVE_SATURATION = 0.6;

    function hueColour(r, g, b, bright) {
        var grey = Math.min(r, g, b) * WAVE_SATURATION;
        r -= grey;
        g -= grey;
        b -= grey;
        var m = Math.max(r, g, b);
        if (m <= 0) {
            return rgb565(bright, bright, bright);
        }
        return rgb565(r * bright / m, g * bright / m, b * bright / m);
    }

    function wavePointsFromSummary(summary) {
        // Empty without a waveform; Qt may throw when viewing an empty buffer.
        if (!summary || summary.byteLength < 4) {
            return null;
        }
        const bytes = new Uint8Array(summary);
        const n = Math.floor(bytes.length / 4);
        // Each column takes the peaks of the entries it covers.
        const cols = [];
        var peak = [1, 1, 1, 1];
        for (let c = 0; c < WAVE_POINTS; c++) {
            const start = Math.floor(c * n / WAVE_POINTS);
            const end = Math.max(start + 1, Math.floor((c + 1) * n / WAVE_POINTS));
            const col = [0, 0, 0, 0];
            for (let j = start; j < end; j++) {
                for (let k = 0; k < 4; k++) {
                    col[k] = Math.max(col[k], bytes[j * 4 + k]);
                }
            }
            for (let m = 0; m < 4; m++) {
                peak[m] = Math.max(peak[m], col[m]);
            }
            cols.push(col);
        }
        var scale = WAVE_MAX_H / peak[0];
        return cols.map(function(col) {
            const height = col[0] * scale;
            const r = col[1] / peak[1];
            const g = col[2] / peak[2];
            const b = col[3] / peak[3];
            return wavePoint(height, height * WAVE_INNER_FRAC,
                hueColour(r, g, b, WAVE_OUTER_BRIGHT),
                hueColour(r, g, b, WAVE_INNER_BRIGHT));
        });
    }

    function toBytes(x) {
        if (x instanceof Array) {
            return x;
        }
        if (typeof ArrayBuffer !== "undefined" && x instanceof ArrayBuffer) {
            x = new Uint8Array(x);
        }
        var out = [];
        for (var i = 0; i < x.length; i++) {
            out.push(x[i] & 0xff);
        }
        return out;
    }

    function strBytes(s) {
        var out = [];
        for (var i = 0; i < s.length; i++) {
            out.push(s.charCodeAt(i) & 0xff);
        }
        return out;
    }

    // The automatic MASTER deck: it passes to a playing deck only when the
    // current one stops (wasPlaying) or is unloaded, so a master picked by
    // hand on a paused deck stays. decks = [{deck, loaded, playing}]; 0 = none.
    function pickMaster(prev, decks, wasPlaying) {
        var loaded = decks.filter(function(d) { return d.loaded; });
        var current = loaded.filter(function(d) { return d.deck === prev; })[0];
        var playing = loaded.filter(function(d) { return d.playing; });
        if (current && (current.playing || !wasPlaying || playing.length === 0)) {
            return current.deck;
        }
        return playing.length ? playing[0].deck : (loaded.length ? loaded[0].deck : 0);
    }

    return {
        K: K, fnv1a: fnv1a,
        buildArm: buildArm, buildRequestState: buildRequestState,
        pack7: pack7, buildFxName: buildFxName, buildFxBeat: buildFxBeat, buildFxBpm: buildFxBpm,
        buildMsg12: buildMsg12, buildMsg14: buildMsg14,
        deckViewSysex: deckViewSysex,
        parse13: parse13, predictUnitAnswer: predictUnitAnswer, hostAnswer: hostAnswer,
        isReady: isReady, isAccept: isAccept, msgType: msgType,
        REPORT_LEN: REPORT_LEN, WAVE_POINTS: WAVE_POINTS, WAVE_MAX_H: WAVE_MAX_H,
        ART_MAX: ART_MAX,
        rgb565: rgb565, wavePoint: wavePoint, wavePackets: wavePackets,
        artPackets: artPackets, beatgridPackets: beatgridPackets, makeBeats: makeBeats,
        statusPacket: statusPacket, tempoRangeIndex: tempoRangeIndex, loopSizeIndex: loopSizeIndex, emptyWavePoints: emptyWavePoints,
        timeBytes: timeBytes, hotCuePackets: hotCuePackets, cueInfoPackets: cueInfoPackets,
        padColorFor: padColorFor, hotCueColor: hotCueColor, jogCueColor: jogCueColor,
        HOTCUE_PAD_COLORS: HOTCUE_PAD_COLORS, PALETTE_STEPS: PALETTE_STEPS,
        keyCode: keyCode,
        newHotCueRgb: newHotCueRgb,
        wavePointsFromSummary: wavePointsFromSummary,
        pickMaster: pickMaster,
    };
})();
