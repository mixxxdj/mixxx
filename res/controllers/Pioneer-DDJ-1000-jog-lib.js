// Pioneer DDJ-1000 jog-display library for Mixxx.
//
// Pure, side-effect-free protocol code shared by the MIDI mapping (the SysEx
// unlock handshake) and the HID mapping (the jog-screen packet stream). No
// Mixxx API is touched here, so this file also runs under plain Node for the
// self-test at the bottom (`node Pioneer-DDJ-1000-jog-lib.js`).
//
// Provenance: reverse-engineered from the owner's own DDJ-1000 (firmware
// v1.12) and from Windows USBPcap captures of rekordbox 7.2.18. The handshake
// is FNV-1a + XOR with a universal constant -- no per-unit secret -- which is
// what lets open software pass the same cert rekordbox does and unlock the HID
// performance mode where the jog waveform lives. See DDJ1000_JOG_WAVEFORM_SOLVED.md.
//
// Transports (two separate Mixxx controllers for one physical unit):
//   * MIDI SysEx  -> arm poll `50 01`, handshake 0x12/0x13/0x14, keepalive.
//   * HID iface 3 -> 0x21 status, 0x2F beatgrid, 0x2B artwork, 0x2C waveform.

// eslint-disable-next-line no-var
var DDJ1000Jog = (function() {
    "use strict";

    // -----------------------------------------------------------------------
    // Handshake crypto (ported from stage4/ddj_cert.py)
    // -----------------------------------------------------------------------
    var FNV_OFF = 0x811c9dc5;
    var FNV_PRIME = 0x01000193;

    // Universal constant k = FNV1a(~"PioneerD"); identical on every DDJ-1000.
    var K = 0x680131fb;

    // Fixed tag-5 block rekordbox sends in 0x14, unchanged every session. The
    // firmware's checks on it compare against a fixed constant, so one valid
    // block is valid forever. 10 bytes.
    var TAG5 = [0x87, 0xa0, 0x8e, 0xea, 0xc0, 0x90, 0x34, 0x76, 0x0b, 0x90];

    // Pioneer SysEx envelope: F0 00 40 05 00 00 02 00 00 <type><len> <blocks> F7
    var HDR = [0xf0, 0x00, 0x40, 0x05, 0x00, 0x00, 0x02, 0x00, 0x00];

    // 32-bit FNV-1a. Math.imul keeps the multiply inside int32 without losing
    // the low bits to float rounding; `>>> 0` forces the unsigned result.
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

    // big-endian value over nbytes -> one nibble per byte (low 4 bits), MSB first.
    function nibblesOf(bytesArray) {
        var out = [];
        for (var i = 0; i < bytesArray.length; i++) {
            out.push((bytesArray[i] >>> 4) & 0xf);
            out.push(bytesArray[i] & 0xf);
        }
        return out;
    }

    function valueFromNibbles(nb) {
        // Returned as unsigned 32-bit via >>> 0 at the end.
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

    // The arm poll that moves the unit from idle into "cert armed".
    function buildArm() {
        return HDR.concat([0x50, 0x01, 0xf7]);
    }

    // "Report all control positions": the unit answers within ~1 ms with a CC
    // dump of every fader/knob (tempo, trim, EQ, volume) on all four decks and
    // the mixer, as 14-bit MSB/LSB pairs. rekordbox sends this on connect to
    // sync the software to the hardware; the unit does not report positions on
    // its own. Captured from rekordbox: F0 00 40 05 00 00 02 00 00 03 01 F7.
    function buildRequestState() {
        return HDR.concat([0x03, 0x01, 0xf7]);
    }

    // 8-bit data -> 7-bit SysEx bytes as one LSB-first bit stream: the inverse
    // of the unit's unpacker (USB1 FUN_1c091af0).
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

    // With software connected the BEAT FX screen shows what the host sends
    // (USB1 FUN_1c091944 dispatches 00 0a / 00 0b / 00 0c; all three carry a
    // 00 before the type byte):
    //   0x0a  effect name: 00 + 32 ASCII bytes, 7-bit packed, after a
    //         00 <packed+2> 00 <packed> length header ("LOW CUT ECHO").
    //   0x0b  beat value: 5 ASCII bytes, 7-bit packed ("1" = 31 00 00 00 00 00).
    //   0x0c  BPM x 100 as four nibbles, MSB first (03 01 0a 06 = 127.10),
    //         then 00 00. rekordbox sends 120.00 for an empty deck.
    function buildFxName(name) {
        var packed = pack7([0x00].concat(asciiPadded(name, 32)));
        return HDR.concat([0x00, 0x0a, 0x00, packed.length + 2, 0x00, packed.length])
            .concat(packed).concat([0xf7]);
    }

    function buildFxBeat(text) {
        return HDR.concat([0x00, 0x0b]).concat(pack7(asciiPadded(text, 5))).concat([0xf7]);
    }

    // tap: byte 17 non-zero clears the firmware flag that byte 17 = 00 sets
    // (fff87eb2[1]), which picks the label next to the BPM; rekordbox's 00 is
    // AUTO. Sent as 01 while the BPM is tapped (TAP).
    function buildFxBpm(bpm, tap) {
        var v = Math.max(0, Math.min(0xffff, Math.round(bpm * 100)));
        return HDR.concat([0x00, 0x0c, 0x00, 0x00, (v >> 12) & 0xf, (v >> 8) & 0xf,
            (v >> 4) & 0xf, v & 0xf, tap ? 0x01 : 0x00, 0x00, 0xf7]);
    }

    // Post-handshake display-config SysEx (types 0x0a/0x0b/0x0c), captured from
    // rekordbox's init burst. These move the jog from the idle logo into the
    // performance-mode deck view; without them the unit shows a loading spinner
    // after 0x15. Sent once on unlock. (The rest of rekordbox's init burst is
    // LED/pad state, which this mapping already drives from Mixxx.)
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

    // Our answer to the unit nonce r:  FNV1a( BE(r) ++ BE(k ^ r) ).
    function hostAnswer(r) {
        var kr = (K ^ r) >>> 0;
        return fnv1a(be32(r).concat(be32(kr)));
    }

    // What the unit must have placed in 0x13 tag-4 (self-check of the reply):
    //   FNV1a( HC(8 bytes) ++ BE(k ^ r) ).
    function predictUnitAnswer(hostChallenge, r) {
        var kr = (K ^ r) >>> 0;
        return fnv1a(hostChallenge.concat(be32(kr)));
    }

    function buildMsg14(r) {
        var ans = hostAnswer(r);
        var blocks = block(1, strBytes("PioneerDJ"))
            .concat(block(2, strBytes("rekordbox")))
            .concat(block(4, nibblesOf(be32(ans))))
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
    // HID jog-display packets (ported from stage3/tools/ddj_jog.py)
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

    // One 7-byte waveform column. Heights 0..40 px; inner bar drawn over the
    // outer and clamped to it. colOuter/colInner are RGB565; colOuter === 0
    // selects firmware preset colour `preset` (0..7). Little-endian u16s.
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

    // Split 600 columns into the 0x2C packet stream (73 packets).
    //   packet 1 : hdr(6) + flags(1) + data[0:57]
    //   packet n : hdr(6) + data[57 + 58*(n-2) : +58]      (fw offset 58n-59)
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

    // 0x2B artwork (baseline JPEG, 80x80, <= 10240 bytes).
    //   packet 1 : hdr(6) + u16 size + data[0:56]
    //   packet n : hdr(6) + data[58n-60 : +58]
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

    // 0x2F beat grid: u16 LE count, then count x (beatInBar 1..4, posMs u24 LE),
    // chunked over the same header. beats = [{bar: 1..4, ms: <int>}, ...].
    // Packet 1 = count (bytes 6-7) + the first 14 beats (bytes 8-63); packet
    // n >= 2 = 58 bytes at beat-data offset 58n - 60 (LCD_M task_hid '/'
    // handler; rekordbox's packets match). The body is count + beats, so all
    // packets carry 58 bytes of it.
    function beatgridPackets(deck, beats) {
        var body = [beats.length & 0xff, (beats.length >> 8) & 0xff];
        for (var i = 0; i < beats.length; i++) {
            var ms = beats[i].ms | 0;
            body.push(beats[i].bar & 0xff, ms & 0xff, (ms >> 8) & 0xff, (ms >> 16) & 0xff);
        }
        var first = 58, rest = 58; // payload room after the 6-byte header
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

    // Build the regular beat list for a constant-BPM track: a beat every
    // 60000/bpm ms from firstBeatMs to durationMs, bar counter cycling 1..4.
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
    // 0x21 status. Byte layout is only partly decoded (see
    // ddj1000-mixxx-repo/JOG_DISPLAY_PROTOCOL.md), so we start from a captured
    // track-loaded/playing frame proven to render the deck view, and patch in
    // only the fields whose meaning is verified.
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

    // A time as the unit encodes it: minutes, seconds, then milliseconds as a
    // u16 LE (4 bytes), e.g. 0:09.388 = 00 09 84 01.
    function timeBytes(ms) {
        ms = Math.max(0, Math.round(ms));
        var sec = Math.floor(ms / 1000);
        return [Math.min(255, Math.floor(sec / 60)), sec % 60,
            (ms % 1000) & 0xff, ((ms % 1000) >> 8) & 0xff];
    }

    // 0x21 byte 10: the jog CPU's loop label table (LCD_M 1c21af1c), index
    // 0-22: 1 "--", 3 "1/128" ... 8 "1/4", 9 "1/3", 10 "1/2", 11 "3/4",
    // 12 "1", 13 "2" ... 21 "512"; 0, 2 and 22 are empty. rekordbox sent 0x0d
    // for a 2-beat loop, 0x0a for 1/2, 0x08 for 1/4 and 0x06 for 1/16.
    var LOOP_LABELS = [[1 / 128, 3], [1 / 64, 4], [1 / 32, 5], [1 / 16, 6],
        [1 / 8, 7], [1 / 4, 8], [1 / 3, 9], [1 / 2, 10], [3 / 4, 11], [1, 12],
        [2, 13], [4, 14], [8, 15], [16, 16], [32, 17], [64, 18], [128, 19],
        [256, 20], [512, 21]];

    // The label for a loop of `beats` beats: the matching size within 2 %,
    // else "--" (a manual loop that is no beat size).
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

    // opts: { deck, master (bool), trackLoaded (bool), durationMs, elapsedMs,
    //         cueMs, bpm, ratePct, paused, slip, sync }.
    // Returns one 64-byte status report. Fields that are not yet decoded keep
    // the captured template value.
    //
    // Bytes 11-14 = elapsed time, bytes 15-18 = track length, both timeBytes()
    // (min, sec, ms u16 LE). Verified on rekordbox playback captures: elapsed
    // advances 1.0 s per second, ms runs 0..999. (An earlier reading as a
    // 1/256 s counter put frac*256 into the ms field, so the platter only ran
    // 0..255 ms of every second and then jumped.)
    //
    // From the rekordbox cue capture: bytes 31-33 = CUE point in ms (u24 LE),
    // bytes 55-57 = the active cue (same value unless a hot cue was called),
    // byte 58 = cue flags (0x01 cue set, 0x00 none). Bytes 21-22 = BPM as u16 LE
    // ((tenths << 12) | whole), bytes 23-24 = tempo in 0.01 % (s16 LE), bytes
    // 38-39 repeat the BPM.
    function statusPacket(opts) {
        var r = STATUS_TEMPLATE.slice(0);
        r[0] = (opts.deck << 4) & 0xf0;
        if (opts.trackLoaded === false) {
            r[9] = 0x10; // no track
        }
        // byte5 bit7 = MASTER deck: rekordbox sets it on exactly one deck and
        // hands it over when another deck takes master (it stays set on a
        // master at rest). The unit only shows the MASTER icon on it (the jog
        // firmware never reads another deck's data, so there is no phase
        // meter against the master).
        r[5] = (opts.master ? 0x80 : 0x00) | (r[5] & 0x7f);
        // byte5 bits 4-5 = SYNC: the firmware's deck view (gui_draw_deck)
        // swaps the SYNC icon at the bottom left on any non-zero value, as it
        // swaps the MASTER icon at the bottom right on bit 7.
        r[5] = (opts.sync ? 0x10 : 0x00) | (r[5] & ~0x30 & 0xff);
        // byte2 bit1 = deck paused: rekordbox sends 0x1a while the deck is at
        // rest (and while it brakes to a stop), 0x18 while it plays -- incl.
        // a CUE preview from a paused deck. The unit dims the platter on it.
        // The jog CPU (deck view, LCD_M 1c209028) also draws the playhead
        // marker red on it, exactly as for the touch bit below.
        if (opts.paused) {
            r[2] |= 0x02;
        }
        // byte3 bit4 = platter touched and holding the deck: rekordbox sets it
        // for as long as the hand holds the record. The jog CPU draws the
        // playhead marker red while it (or the paused bit) is set, white
        // otherwise, and shows the undimmed platter.
        if (opts.touched) {
            r[3] |= 0x10;
        }
        // byte2 bit0 = SLIP on: rekordbox sends 0x19 (0x1b paused) for as long
        // as SLIP is on; the unit draws the jog screen red.
        if (opts.slip) {
            r[2] |= 0x01;
        }
        // byte3 bit1 = ON AIR: rekordbox sends 0x0a while the channel is
        // audible (fader up), 0x08 when not; the unit dims the jog screen.
        if (typeof opts.onAir === "boolean") {
            r[3] = opts.onAir ? (r[3] | 0x02) : (r[3] & ~0x02);
        }
        // byte4 bit0 = jog ring lit: rekordbox clears it on and off to blink
        // the ring near the end of a track (0x11 lit, 0x10 dark).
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
        // Loop (jog CPU '!' parser, LCD_M 1c20e604, and the rekordbox cue
        // capture decoded4 at 121.7 s and 163-164 s): byte 9 bit 3 = the
        // loop fields are valid (rekordbox sets it with the first loop and
        // keeps it); bytes 25-27 = loop in, 28-30 = loop out, both u24 LE ms;
        // bit 7 of byte 27 = loop off (a left loop keeps both points);
        // byte 10 = loop length label, loopSizeIndex(). While the loop runs
        // the deck view draws the label in place of the time readout and the
        // loop over the beat grid. opts.loop = {inMs, outMs, active, beats}
        // or null (no loop: the template's 0x800000 / 0).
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
        // byte60 = key code (keyCode(); the template's 0x02 is Am), bit 7
        // kept; byte61 = key shift + 13 (0x0d = none). rekordbox's captures
        // show byte 60 changing with the track (02 10 06 08 0f ...) and byte
        // 61 at 0d, 0e, 0f, 11 while keys were shifted.
        if (typeof opts.keyCode === "number") {
            r[60] = (r[60] & 0x80) | (opts.keyCode & 0x1f);
        }
        if (typeof opts.keyShift === "number") {
            r[61] = 13 + clamp(Math.round(opts.keyShift), -12, 12);
        }
        // Byte 4 bits 4-6 = TEMPO RANGE index + 1, read by the jog CPU's '!'
        // parser (LCD_M 1c20e604) only while byte 9 bit 4 (tempo valid) is
        // set; gui_draw_deck (1c200e20) draws one of four labels next to the
        // tempo for index 0-3: +-6, +-10, +-16, WIDE. opts.tempoRange is the
        // Mixxx rateRange (0.06, 0.10, 0.16, 1.00).
        if (typeof opts.tempoRange === "number") {
            r[4] = (r[4] & 0x8f) | ((tempoRangeIndex(opts.tempoRange) + 1) << 4);
        }
        return r;
    }

    // Mixxx rateRange to the jog screen's tempo-range index (0 +-6 %,
    // 1 +-10 %, 2 +-16 %, 3 WIDE): the nearest range at or above it.
    function tempoRangeIndex(range) {
        var limits = [0.06, 0.10, 0.16];
        for (var i = 0; i < limits.length; i++) {
            if (range <= limits[i] + 1e-6) {
                return i;
            }
        }
        return 3;
    }

    // Mixxx key number (1-12 C..B major, 13-24 Cm..Bm) to the unit's key code
    // (odd = major, even = minor, each minor next to its relative major), as
    // the jog screen and the MIDI key display take it; 0 = no key.
    function keyCode(key) {
        var k = Math.round(key);
        if (k >= 1 && k <= 12) {
            return 2 * k - 1;
        }
        if (k >= 13 && k <= 24) {
            // Minor keys sit next to their relative major, three semitones up.
            return 2 * ((k - 13 + 3) % 12) + 2;
        }
        return 0;
    }

    // -----------------------------------------------------------------------
    // Colours. Pads and the jog screen share one palette: 1-63 bright
    // colours along a hue wheel (64-127 the same colours dim), 127 white.
    // PALETTE_HUES are the hues of steps 1-61, the steps between are in
    // between; rekordbox's green hot cue is 22.
    // -----------------------------------------------------------------------
    var COLOR_WHITE = 127;
    var COLOR_ORANGE = 37;
    var PALETTE_HUES = [
        [1, 240], [5, 228], [9, 216], [13, 200], [17, 180], [21, 120], [25, 85],
        [29, 60], [33, 45], [37, 30], [41, 0], [45, 350], [49, 340], [53, 330],
        [57, 300], [61, 275],
    ];
    // Every step 1-61 with its hue. The hues fall from 240 (blue) through 0
    // (red) to 275 (purple), so they are unwrapped below 0 to interpolate.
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

    // rekordbox's 16 hot cue colours as the pad LED number (captured from
    // rekordbox 7.2.19, REKORDBOX_LEDS.md in the ddj1000-mixxx notes). The jog
    // screen's hot-cue list (0x30) uses its own number for three of them:
    // pad 34 -> 32, 37 -> 36, 39 -> 38; the rest are equal.
    var HOTCUE_PAD_COLORS = [1, 5, 9, 14, 18, 22, 26, 30, 34, 37, 39, 42, 45, 49, 56, 60];
    var JOG_HOTCUE_COLORS = {34: 32, 37: 36, 39: 38};

    // The number the jog screen's hot-cue list takes for a pad colour.
    function jogCueColor(padColour) {
        return JOG_HOTCUE_COLORS.hasOwnProperty(padColour) ? JOG_HOTCUE_COLORS[padColour] : padColour;
    }

    // The rekordbox hot cue colour (pad number) nearest to a palette step;
    // white (greys) stays white.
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

    // The colour a hot cue lights in, on pads (the jog list converts it with
    // jogCueColor): a saved loop (Mixxx type 4) orange, as in rekordbox;
    // anything else the nearest of rekordbox's 16 hot cue colours, except that
    // orange is kept for loops: a hot cue that lands on it lights amber (34)
    // or red-orange (39) instead.
    function hotCueColor(type, rgb) {
        if (type === 4) {
            return COLOR_ORANGE;
        }
        var step = padColorFor(rgb);
        var colour = nearestHotCueColor(step);
        if (colour === COLOR_ORANGE) {
            return step <= COLOR_ORANGE ? 34 : 39;
        }
        return colour;
    }

    // Colours given to new hot cues set from the pads: rekordbox's hot cue
    // colours minus orange (kept for loops) and sky blue.
    var NEW_HOTCUE_COLORS = [
        0x28E214, 0x305AFF, 0xE62828, 0xC3AF04, 0xAA42FF, 0xFF127B, 0x10B176,
    ];
    var lastNewHotCue = -1;

    // A random one of them for each new hot cue, never the same twice in a
    // row. random (optional, for tests) returns a number in [0, 1).
    function newHotCueRgb(random) {
        var pick = random || Math.random;
        var i = Math.floor(pick() * (NEW_HOTCUE_COLORS.length - 1));
        if (lastNewHotCue >= 0 && i >= lastNewHotCue) {
            i++; // skip the last colour
        } else if (lastNewHotCue < 0) {
            i = Math.floor(pick() * NEW_HOTCUE_COLORS.length);
        }
        lastNewHotCue = i;
        return NEW_HOTCUE_COLORS[i];
    }

    // Split a transfer body over 64-byte reports: hdr(6) + 58 payload bytes each.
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

    // 0x30 hot-cue list, sent by rekordbox after the beat grid on every load and
    // again whenever a hot cue changes: track length, then 16 slots of
    // [type 0x01][colour][timeBytes(ms)]; empty slots are zero. Colour is the
    // unit's colour number (rekordbox's default green is 0x16). cues' color
    // is the PAD colour (hotCueColor); it is converted here with jogCueColor.
    // cues = [{slot: 0..15, ms, color}, ...].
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

    // 0x2D, sent right after 0x30: track length, then a block that is identical
    // in every rekordbox capture (meaning not decoded; replayed verbatim).
    function cueInfoPackets(deck, durationMs) {
        var body = timeBytes(durationMs).concat([0x0a, 0x00]);
        for (var i = 0; i < 10; i++) {
            body = body.concat([0x9e, 0x2f, 0x27, 0x01, 0x00]);
        }
        return chunked(deck, 0x2d, body);
    }

    // Retarget a prebuilt report (byte0 high nibble) to another deck.
    function retarget(report, deck) {
        var out = report.slice(0);
        out[0] = ((deck << 4) & 0xf0) | (out[0] & 0x0f);
        return out;
    }

    // -----------------------------------------------------------------------
    // Placeholder waveform patterns, until Mixxx exposes real overview data.
    // -----------------------------------------------------------------------
    function patternPoints(name) {
        var pts = [];
        var i, x, h, inner, col;
        for (i = 0; i < WAVE_POINTS; i++) {
            x = i / WAVE_POINTS;
            if (name === "square") {
                var on = (Math.floor(i / 25) % 2) === 0;
                h = on ? WAVE_MAX_H : 3;
                inner = on ? h * 0.5 : 1;
                col = on ? rgb565(0, 255, 140) : rgb565(30, 30, 70);
                pts.push(wavePoint(h, inner, col, rgb565(255, 255, 255)));
            } else if (name === "sine") {
                h = 20 + 18 * Math.sin(2 * Math.PI * 4 * x);
                col = rgb565(Math.round(127 + 127 * Math.sin(2 * Math.PI * x)), 80,
                    Math.round(127 - 127 * Math.sin(2 * Math.PI * x)));
                pts.push(wavePoint(h, h * 0.5, col, rgb565(255, 255, 255)));
            } else if (name === "empty") {
                // Draws nothing; replaces the previous track's waveform.
                pts.push(wavePoint(0, 0, 0, 0));
            } else if (name === "ramp") {
                pts.push(wavePoint(x * 40, x * 20, rgb565(0, 160, 255), rgb565(255, 255, 255)));
            } else { // flat/quiet
                pts.push(wavePoint(2, 1, rgb565(60, 60, 80), rgb565(200, 200, 200)));
            }
        }
        return pts;
    }

    // Map the engine's analysed overview (array of [all, low, mid, high], each
    // 0..255, from engine.getWaveformSummary) to 600 waveform columns. Outer
    // bar height = overall amplitude; inner bar = low-band (bass) amplitude.
    // Colour mixes the three bands: low->red, mid->green, high->blue, the
    // convention Mixxx's own RGB waveform uses. Each band is first normalized
    // to its own track peak (bass otherwise dominates and everything is red),
    // then the hue is drawn at full saturation the way rekordbox does: outer
    // bar brightest channel = 189, inner bar the same hue at 255.
    // WAVE_SATURATION pulls the common (grey) part out of the mix so similar
    // band levels still give a visible hue instead of a pastel/white column.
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
        var n = summary.length;
        if (!n) {
            return null;
        }
        // Normalize to the track's peak so the loudest part fills the full
        // column height, as rekordbox does -- Mixxx's raw overview samples
        // rarely approach 255, so a fixed /255 scale looks too short.
        var peak = [1, 1, 1, 1];
        for (var j = 0; j < n; j++) {
            for (var k = 0; k < 4; k++) {
                var a = summary[j] ? (summary[j][k] & 0xff) : 0;
                if (a > peak[k]) {
                    peak[k] = a;
                }
            }
        }
        var scale = WAVE_MAX_H / peak[0];
        var pts = [];
        for (var i = 0; i < WAVE_POINTS; i++) {
            var col = summary[Math.floor(i * n / WAVE_POINTS)] || [0, 0, 0, 0];
            var all = col[0] & 0xff;
            var r = (col[1] & 0xff) / peak[1];
            var g = (col[2] & 0xff) / peak[2];
            var b = (col[3] & 0xff) / peak[3];
            pts.push(wavePoint(all * scale, all * scale * WAVE_INNER_FRAC,
                hueColour(r, g, b, WAVE_OUTER_BRIGHT),
                hueColour(r, g, b, WAVE_INNER_BRIGHT)));
        }
        return pts;
    }

    // -----------------------------------------------------------------------
    // helpers that tolerate Array / ArrayBuffer / Uint8Array inputs
    // -----------------------------------------------------------------------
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

    function kConst() { // recompute k, to show it is not a magic number
        var s = strBytes("PioneerDJ").slice(0, 8);
        for (var i = 0; i < s.length; i++) {
            s[i] = (~s[i]) & 0xff;
        }
        return fnv1a(s);
    }

    // The automatic MASTER deck (0x21 byte 5 bit 7; lit under SHIFT on BEAT
    // SYNC), as rekordbox: the master passes to a playing deck only when it
    // stops (wasPlaying: it played at the last check) or is unloaded, so a
    // master picked by hand (SHIFT + BEAT SYNC) on a paused deck stays.
    // decks: [{deck, loaded, playing}]; 0 = none (nothing loaded).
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
        // handshake
        K: K, fnv1a: fnv1a, kConst: kConst,
        buildArm: buildArm, buildRequestState: buildRequestState,
        pack7: pack7, buildFxName: buildFxName, buildFxBeat: buildFxBeat, buildFxBpm: buildFxBpm,
        buildMsg12: buildMsg12, buildMsg14: buildMsg14,
        deckViewSysex: deckViewSysex,
        parse13: parse13, predictUnitAnswer: predictUnitAnswer, hostAnswer: hostAnswer,
        isReady: isReady, isAccept: isAccept, msgType: msgType,
        // HID packets
        REPORT_LEN: REPORT_LEN, WAVE_POINTS: WAVE_POINTS, WAVE_MAX_H: WAVE_MAX_H,
        ART_MAX: ART_MAX,
        rgb565: rgb565, wavePoint: wavePoint, wavePackets: wavePackets,
        artPackets: artPackets, beatgridPackets: beatgridPackets, makeBeats: makeBeats,
        statusPacket: statusPacket, tempoRangeIndex: tempoRangeIndex, loopSizeIndex: loopSizeIndex, retarget: retarget, patternPoints: patternPoints,
        timeBytes: timeBytes, hotCuePackets: hotCuePackets, cueInfoPackets: cueInfoPackets,
        padColorFor: padColorFor, hotCueColor: hotCueColor, jogCueColor: jogCueColor,
        HOTCUE_PAD_COLORS: HOTCUE_PAD_COLORS, PALETTE_STEPS: PALETTE_STEPS,
        keyCode: keyCode,
        newHotCueRgb: newHotCueRgb,
        wavePointsFromSummary: wavePointsFromSummary,
        pickMaster: pickMaster,
    };
})();

// Node/CommonJS export + self-test (no-op inside Mixxx's engine).
if (typeof module !== "undefined" && module.exports) {
    module.exports = DDJ1000Jog;
    if (require.main === module) {
        var J = DDJ1000Jog;
        var assert = function(c, m) {
            if (!c) {
                throw new Error("FAIL: " + m);
            }
        };
        assert(J.kConst() === J.K, "k recompute (" + J.kConst().toString(16) + ")");
        // Handshake values must match stage4/ddj_cert.py byte-for-byte.
        var hc = [1, 2, 3, 4, 5, 6, 7, 8];
        var r = 0x11223344;
        var hex = function(a) {
            return a.map(function(b) {
                return ("0" + (b & 0xff).toString(16)).slice(-2);
            }).join("");
        };
        assert((J.predictUnitAnswer(hc, r) >>> 0) === 0x065e44e6, "predict vs python");
        assert((J.hostAnswer(r) >>> 0) === 0xe6558896, "hostAnswer vs python");
        var m12 = J.buildMsg12(hc);
        assert(hex(m12) === "f00040050000020000122a010b50696f6e656572444a020b72656b6f7264626" +
            "f78031200010002000300040005000600070008f7", "0x12 vs python");
        var m14 = J.buildMsg14(r);
        assert(hex(m14) === "f000400500000200001438010b50696f6e656572444a020b72656b6f7264626" +
            "f78040a0e06050508080906051608070a00080e0e0a0c00090003040706000b0900f7", "0x14 vs python");
        // parse13 inverse of the encoding.
        var fake13 = [0xf0, 0x00, 0x40, 0x05, 0x00, 0x00, 0x02, 0x00, 0x00, 0x13, 0x02]
            .concat([3, 2 + 8].concat([1, 1, 2, 2, 3, 3, 4, 4]))
            .concat([4, 2 + 8].concat([0xa, 0xb, 0xc, 0xd, 0xe, 0xf, 0, 1]))
            .concat([0xf7]);
        var p = J.parse13(fake13);
        assert((p.r >>> 0) === 0x11223344, "parse13 r (" + (p.r >>> 0).toString(16) + ")");
        assert((p.unitAnswer >>> 0) === 0xabcdef01, "parse13 answer");
        // Waveform packetisation: 600 columns -> 73 x 64-byte packets.
        var pts = J.patternPoints("square");
        var wp = J.wavePackets(1, pts, false, true);
        assert(wp.length === 73, "wave 73 packets (got " + wp.length + ")");
        assert(wp[0][1] === 0x2c && wp[0][6] === 0x80, "wave header+flags");
        wp.forEach(function(pk, i) {
            assert(pk.length === 64, "wave packet " + i + " length");
        });
        // Beatgrid round trips its byte count.
        var beats = J.makeBeats(135.0, 10000, 0);
        var bg = J.beatgridPackets(1, beats);
        assert(bg[0][1] === 0x2f, "beatgrid type");
        var cnt = bg[0][6] | (bg[0][7] << 8);
        // Byte-exact against rekordbox's 0x2F (decoded, 277.97 s, deck 1):
        // 305 beats -> 22 packets, beats 1-14 in packet 1, beat 15 opens
        // packet 2.
        var rb = [[1, 0x19], [2, 0x205], [3, 0x3f1], [4, 0x5dd]];
        var rbBeats = [];
        for (var bi = 0; bi < 305; bi++) {
            rbBeats.push({bar: (bi % 4) + 1, ms: bi < 4 ? rb[bi][1] : 0x19 + bi * 492});
        }
        var rbp = J.beatgridPackets(1, rbBeats);
        assert(rbp.length === 22 && rbp[0][4] === 22 && rbp[0][6] === 0x31 && rbp[0][7] === 0x01,
            "beatgrid packet count");
        assert(hex(rbp[0].slice(8, 20)) === "011900000205020003f10300", "beatgrid packet 1 beats");
        assert(rbp[1][6] === 3 && (rbp[1][7] | (rbp[1][8] << 8)) === 0x19 + 14 * 492 &&
            rbp[0][60] === 2 && (rbp[0][61] | (rbp[0][62] << 8)) === 0x19 + 13 * 492,
            "beatgrid packet 2 starts at beat 15");
        assert(cnt === beats.length, "beatgrid count (" + cnt + " vs " + beats.length + ")");
        // Hot cue colours: rekordbox's 16 pad numbers, and the three the jog list writes differently.
        J.HOTCUE_PAD_COLORS.forEach(function(c) {
            var jog = J.jogCueColor(c);
            assert(c === 34 ? jog === 32 : c === 37 ? jog === 36 : c === 39 ? jog === 38 : jog === c,
                "jog colour for pad " + c);
        });
        assert(J.hotCueColor(4, 0x123456) === 37, "loops stay orange");
        assert(J.HOTCUE_PAD_COLORS.indexOf(J.hotCueColor(0, 0x28E214)) >= 0, "green hot cue is a rekordbox colour");
        assert(J.hotCueColor(0, 0x28E214) === 22, "green hot cue is 22");
        [0x305AFF, 0xE62828, 0xC3AF04, 0xAA42FF, 0xFF127B, 0x10B176, 0xFF8800].forEach(function(rgb) {
            var c = J.hotCueColor(0, rgb);
            assert(J.HOTCUE_PAD_COLORS.indexOf(c) >= 0 && c !== 37, "hot cue colour " + rgb.toString(16) + " -> " + c);
        });
        var hp = J.hotCuePackets(1, 60000, [{slot: 0, ms: 1000, color: 37}, {slot: 1, ms: 2000, color: 22}]);
        assert(hp[0][6 + 4 + 1] === 36 && hp[0][6 + 4 + 6 + 1] === 22, "0x30 list writes the jog numbers");
        // Status.
        var st = J.statusPacket({deck: 2, master: true, trackLoaded: true, durationMs: 211201});
        assert(st.length === 64 && st[0] === 0x20 && st[1] === 0x21, "status header");
        assert((st[5] & 0x80) !== 0 && st[9] === 0xb4, "status master+loaded");
        assert((st[5] & 0x30) === 0, "status sync off");
        assert((J.statusPacket({deck: 1, sync: true, trackLoaded: true})[5] & 0x30) === 0x10, "status sync on");
        var dk = function(deck, loaded, playing) {
            return {deck: deck, loaded: loaded, playing: playing};
        };
        assert(J.pickMaster(0, [dk(1, true, false), dk(2, true, true)]) === 2, "master: first playing");
        assert(J.pickMaster(2, [dk(1, true, true), dk(2, true, true)]) === 2, "master: stays while playing");
        assert(J.pickMaster(2, [dk(1, true, true), dk(2, true, false)], true) === 1, "master: passes when stopped");
        assert(J.pickMaster(2, [dk(1, true, true), dk(2, true, false)], false) === 2, "master: picked paused deck stays");
        assert(J.pickMaster(2, [dk(1, true, true), dk(2, false, false)], false) === 1, "master: passes when unloaded");
        assert(J.pickMaster(2, [dk(1, true, false), dk(2, true, false)]) === 2, "master: stays when all stop");
        assert(J.pickMaster(1, [dk(1, false, false), dk(2, false, false)]) === 0, "master: none loaded");
        // Byte-exact against captured rekordbox FX screen SysEx (decoded3: name
        // LOW CUT ECHO, beat 1, BPM 121.80; decoded: 127.10).
        var fn = J.buildFxName("LOW CUT ECHO");
        assert(hex(fn) === "f00040050000020000000a0028002600183d3a0564502a5440141a046913" +
            "0000000000000000000000000000000000000000000000f7", "fx name 0x0a " + hex(fn));
        assert(hex(J.buildFxBeat("1")) === "f00040050000020000000b310000000000f7", "fx beat 0x0b");
        assert(hex(J.buildFxBpm(127.1)) === "f00040050000020000000c000003010a060000f7", "fx bpm 127.10");
        assert(hex(J.buildFxBpm(121.8)) === "f00040050000020000000c0000020f09040000f7", "fx bpm 121.80");
        // 211201 ms = 3:31.201 -> 03 1f c9 00.
        assert(st[15] === 0x03 && st[16] === 0x1f && st[17] === 0xc9 && st[18] === 0x00, "status length");
        // Captured rekordbox frame: elapsed 0:09.388 = 00 09 84 01.
        var se = J.statusPacket({deck: 1, elapsedMs: 9388});
        assert(hex(se.slice(11, 15)) === "00098401", "status elapsed " + hex(se.slice(11, 15)));
        // Byte-exact against captured rekordbox 0x30 / 0x2D (decoded4, deck 1,
        // track 2:39.169, hot cues A/B at 3.063 s / 3.932 s).
        var hc2 = J.hotCuePackets(1, 159169, [{slot: 0, ms: 3063}, {slot: 1, ms: 3932}]);
        assert(hc2.length === 2 && hex(hc2[0]).indexOf("1030010002000227a900011600033f00011600" +
            "03a40300") === 0, "hotcue 0x30 " + hex(hc2[0]));
        assert(hex(hc2[1]) === "103002000200" + "00".repeat(58), "hotcue 0x30 pkt2");
        var ci = J.cueInfoPackets(1, 159169);
        assert(hex(ci[0]) === "102d010001000227a9000a00" + "9e2f270100".repeat(10) + "0000",
            "cue info 0x2d " + hex(ci[0]));
        // Cue/BPM/tempo encodings, checked against captured rekordbox frames.
        var sc = J.statusPacket({deck: 1, cueMs: 9149, bpm: 126.6, ratePct: -1.06});
        assert(sc[31] === 0xbd && sc[32] === 0x23 && sc[55] === 0xbd && sc[56] === 0x23 &&
            sc[58] === 0x01, "status cue");
        assert(sc[21] === 0x7e && sc[22] === 0x60 && sc[23] === 0x96 && sc[24] === 0xff, "status bpm/tempo");
        assert(sc[61] === 0x0d, "status tail aligned");
        assert(J.statusPacket({deck: 1, paused: true})[2] === 0x1a &&
            J.statusPacket({deck: 1, paused: false})[2] === 0x18, "status paused flag");
        // Loop, byte-exact against rekordbox (decoded4, deck 1, 138 BPM): a
        // running 2-beat loop 9149-10019 ms, then a left 1/2-beat loop.
        var lp = J.statusPacket({deck: 1, loop: {inMs: 9149, outMs: 10019, active: true, beats: 2}});
        assert(lp[9] === 0xbc && lp[10] === 0x0d && hex(lp.slice(25, 31)) === "bd2300232700",
            "status loop on " + hex(lp.slice(9, 31)));
        var lo = J.statusPacket({deck: 1, loop: {inMs: 27827, outMs: 28044, active: false, beats: 0.5}});
        assert(lo[9] === 0xbc && lo[10] === 0x00 && hex(lo.slice(25, 31)) === "b36c808c6d00",
            "status loop off " + hex(lo.slice(9, 31)));
        assert(J.loopSizeIndex(1 / 16) === 0x06 && J.loopSizeIndex(0.25) === 0x08 &&
            J.loopSizeIndex(0.5) === 0x0a && J.loopSizeIndex(512) === 0x15 &&
            J.loopSizeIndex(2.7) === 0x01, "loop size labels");
        assert(J.statusPacket({deck: 1, loop: null})[9] === 0xb4, "status no loop");
        assert(J.statusPacket({deck: 1, tempoRange: 0.06})[4] === 0x11 &&
            J.statusPacket({deck: 1, tempoRange: 0.10})[4] === 0x21 &&
            J.statusPacket({deck: 1, tempoRange: 0.16})[4] === 0x31 &&
            J.statusPacket({deck: 1, tempoRange: 1.00, ringLit: false})[4] === 0x40, "status tempo range");
        assert(J.statusPacket({deck: 1, touched: true})[3] === 0x1a &&
            J.statusPacket({deck: 1})[3] === 0x0a, "status touched flag");
        // eslint-disable-next-line no-console
        console.log("self-test OK: k=" + J.K.toString(16) +
            ", wave=" + wp.length + " pkts, beatgrid=" + bg.length +
            " pkts (" + beats.length + " beats), status len=" + st.length);
    }
}
