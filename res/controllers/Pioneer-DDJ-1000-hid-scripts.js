// Pioneer DDJ-1000 jog screens (HID). The MIDI mapping handles the controls
// and the handshake that unlocks the HID performance mode; this mapping
// streams the deck status and, per loaded track, the beat grid, hot cues,
// cover art and overview waveform.

/* global DDJ1000Jog */

// eslint-disable-next-line no-var
var PioneerDDJ1000HID = {};

PioneerDDJ1000HID.config = {
    // Status stream period (rekordbox: ~120 Hz).
    tickMs: 8,
    // Time from sending a status report until the jog screen shows it. An
    // estimate: raise it if the platter lags the sound, lower it if it leads.
    displayLatencyMs: 10,
    // Keeps the SLIP screen red through the MIDI mapping's slip-return gap.
    slipHoldMs: 150,
    // The jog ring blinks in the last seconds of a playing track, faster
    // towards the end.
    endWarningSeconds: 30,
    endWarningSlowMs: 1000,
    endWarningFastMs: 200,
    burstChunk: 3,          // queued packets sent per tick
    idleDeckEvery: 125,     // keepalive period of an empty deck, in ticks
    slewGain: 0.05,         // share of the error corrected per engine position
    snapMs: 30,             // larger errors jump at once (scaled up with the speed)
    staleMs: 150,           // longest to run on without a new engine position
    ringSettleMs: 150,      // the outer ring draws the platter until this long after it stops
    ringSnapMs: 150,        // like snapMs, while the outer ring draws the platter
    renderDelayMs: 120,     // wait after a load before sending the track data
    artRetryMs: 500,        // re-check for the cover art
    artTries: 20,           // cover art checks before giving up
};

// The left jog shows deck 1 or 3, the right one deck 2 or 4.
PioneerDDJ1000HID.decks = [1, 2, 3, 4];

PioneerDDJ1000HID.group = function(deck) {
    return "[Channel" + deck + "]";
};

// All reports share report ID 0, so multi-packet transfers must use the
// non-skipping output queue. It holds 32 reports, so long transfers are queued
// here and sent a few packets per tick.
PioneerDDJ1000HID.sendReport = function(report) {
    controller.send(report, report.length, 0, true);
};

PioneerDDJ1000HID.pending = [];
PioneerDDJ1000HID.sendBurst = function(packets) {
    for (let i = 0; i < packets.length; i++) {
        PioneerDDJ1000HID.pending.push(packets[i]);
    }
};

PioneerDDJ1000HID.tickCount = 0;
PioneerDDJ1000HID.tick = function() {
    const cfg = PioneerDDJ1000HID.config;
    const pending = PioneerDDJ1000HID.pending;
    const idleTick = (PioneerDDJ1000HID.tickCount++ % cfg.idleDeckEvery) === 0;
    // Status every tick, then a few queued packets. An empty deck gets a slow
    // "no track" keepalive, but only while the other deck on its jog is empty
    // too: otherwise it makes that deck's platter stutter.
    const master = PioneerDDJ1000HID.masterDeck();
    PioneerDDJ1000HID.decks.forEach((deck) => {
        const st = PioneerDDJ1000HID.state[deck];
        if (!st) {
            return;
        }
        if (!st.loaded) {
            const partner = PioneerDDJ1000HID.state[deck > 2 ? deck - 2 : deck + 2];
            if (!idleTick || (partner && partner.loaded)) {
                return;
            }
        }
        if (!st.loaded) {
            PioneerDDJ1000HID.sendReport(DDJ1000Jog.statusPacket({
                deck: deck,
                master: false,
                trackLoaded: false,
            }));
            return;
        }
        const group = PioneerDDJ1000HID.group(deck);
        const durationMs = Math.round(engine.getValue(group, "duration") * 1000) || st.durationMs;
        const elapsedMs = PioneerDDJ1000HID.smoothElapsedMs(deck, group,
            PioneerDDJ1000HID.estimateElapsedMs(deck, group, durationMs), durationMs);
        const ratio = engine.getValue(group, "rate_ratio") || 1;
        const bpm = engine.getValue(group, "bpm");
        const cue = engine.getValue(group, "cue_point");
        const loopStart = engine.getValue(group, "loop_start_position");
        const loopEnd = engine.getValue(group, "loop_end_position");
        PioneerDDJ1000HID.sendReport(DDJ1000Jog.statusPacket({
            deck: deck,
            master: deck === master,
            sync: engine.getValue(group, "sync_enabled") > 0,
            // The playhead is white only while playing.
            paused: !st.playing,
            touched: engine.getValue("[ControllerShared]", `jog_touch_${deck}`) > 0 ||
                (PioneerDDJ1000HID.scratching(group) && !PioneerDDJ1000HID.ringTurning(deck)),
            slip: PioneerDDJ1000HID.slipping(deck, group),
            onAir: PioneerDDJ1000HID.onAir(group),
            ringLit: PioneerDDJ1000HID.ringLit(deck, st.playing, durationMs - elapsedMs),
            trackLoaded: true,
            durationMs: durationMs,
            elapsedMs: elapsedMs,
            cueMs: cue >= 0 ? PioneerDDJ1000HID.samplesToMs(group, cue) : -1,
            bpm: bpm,
            ratePct: (ratio - 1) * 100,
            tempoRange: engine.getValue(group, "rateRange"),
            keyCode: DDJ1000Jog.keyCode(engine.getValue(group, "key")),
            keyShift: engine.getValue(group, "pitch"),
            loop: loopStart >= 0 && loopEnd > loopStart ? {
                inMs: PioneerDDJ1000HID.samplesToMs(group, loopStart),
                outMs: PioneerDDJ1000HID.samplesToMs(group, loopEnd),
                active: engine.getValue(group, "loop_enabled") > 0,
                beats: PioneerDDJ1000HID.loopBeats(group, loopStart, loopEnd),
            } : null,
        }));
    });
    const n = Math.min(cfg.burstChunk, pending.length);
    for (let i = 0; i < n; i++) {
        PioneerDDJ1000HID.sendReport(pending.shift());
    }
};

// The loop's length in beats, for the loop label.
PioneerDDJ1000HID.loopBeats = function(group, start, end) {
    const grid = PioneerDDJ1000HID.gridOf(group);
    const bpm = engine.getValue(group, "file_bpm");
    const period = grid ? grid.period : (bpm > 0 ? 60000 / bpm : 0);
    if (!(period > 0)) {
        return 0;
    }
    return (PioneerDDJ1000HID.samplesToMs(group, end) - PioneerDDJ1000HID.samplesToMs(group, start)) / period;
};

// The MASTER deck, picked by the MIDI mapping (0 = none).
PioneerDDJ1000HID.masterDeck = function() {
    return engine.getValue("[ControllerShared]", "master_deck");
};

// SLIP turns the jog screen red. The red is held through the MIDI mapping's
// short slip-return gap. SLIP REVERSE alone does not turn it red.
PioneerDDJ1000HID.slipping = function(deck, group) {
    const st = PioneerDDJ1000HID.state[deck];
    const now = Date.now();
    const hold = PioneerDDJ1000HID.config.slipHoldMs;
    const held = () => now - (st.slipSeenAt || 0) < hold;
    if (engine.getValue(group, "reverseroll") > 0) {
        if (!st.rolling) {
            st.rolling = true;
            st.rollRed = held();
        }
        st.rollSeenAt = now;
        if (st.rollRed) {
            st.slipSeenAt = now;
        }
        return st.rollRed;
    }
    st.rolling = false;
    if (engine.getValue(group, "slip_enabled") > 0) {
        if (st.rollRed || now - (st.rollSeenAt || 0) >= hold) {
            st.slipSeenAt = now;
            return true;
        }
        return false;
    }
    return held();
};

PioneerDDJ1000HID.ringLit = function(deck, playing, leftMs) {
    const cfg = PioneerDDJ1000HID.config;
    const st = PioneerDDJ1000HID.state[deck];
    const now = Date.now();
    const near = Math.max(0, Math.min(1, leftMs / (cfg.endWarningSeconds * 1000)));
    let lit = true;
    if (playing && near < 1) {
        lit = st.ringLit === false ? false : true;
        const stepMs = cfg.endWarningFastMs + (cfg.endWarningSlowMs - cfg.endWarningFastMs) * near;
        if (now - (st.ringAt || 0) >= stepMs) {
            lit = !lit;
        }
    }
    if (lit !== (st.ringLit !== false)) {
        st.ringAt = now;
    }
    st.ringLit = lit;
    return lit;
};

// The jog screen is dimmed while the channel fader or crossfader mutes the deck.
PioneerDDJ1000HID.onAir = function(group) {
    if (engine.getValue(group, "volume") <= 0) {
        return false;
    }
    const xfader = engine.getValue("[Master]", "crossfader");
    const orientation = engine.getValue(group, "orientation");
    return !((orientation === 0 && xfader >= 0.99) || (orientation === 2 && xfader <= -0.99));
};

// engine.isScratching() only sees this script's scratches; the MIDI mapping
// starts them.
PioneerDDJ1000HID.scratching = function(group) {
    return engine.getValue(group, "scratch2_enable") > 0;
};

// The outer ring is moving the paused deck; the MIDI mapping does that with
// "scratch2" too.
PioneerDDJ1000HID.ringTurning = function(deck) {
    return engine.getValue("[ControllerShared]", `jog_touch_${deck}`) < 0;
};

// The shown position runs on its own clock at the playing speed and is
// steered towards the engine position, so the platter spins without judder.
// A position that only changes once per audio buffer is out of date between
// changes, so it is compared only when it is new.
PioneerDDJ1000HID.smoothElapsedMs = function(deck, group, target, durationMs) {
    const cfg = PioneerDDJ1000HID.config;
    const st = PioneerDDJ1000HID.state[deck];
    const now = Date.now();
    const playing = engine.getValue(group, "play") > 0;
    const bend = engine.getValue(group, "wheel"); // set by the outer ring
    const scratching = PioneerDDJ1000HID.scratching(group);
    const ring = !playing && PioneerDDJ1000HID.ringTurning(deck);
    const moving = playing && !scratching;
    const clock = st.clock;
    const fresh = !clock || target !== clock.target;
    const freshAt = fresh ? now : clock.freshAt;
    const speed = ring ? engine.getValue(group, "scratch2") :
        ((playing ? engine.getValue(group, "rate_ratio") || 1 : 0) + bend) *
        (engine.getValue(group, "reverse") ? -1 : 1);
    let ringAt = clock ? clock.ringAt : 0;
    if (ring && speed !== 0) {
        ringAt = now;
    }
    let ms = target;
    if (clock && !playing && (ring || !scratching) && now - ringAt < cfg.ringSettleMs) {
        // A paused deck turned by the ring: draw the ring's own movement. The
        // engine follows it only once per audio buffer, too coarse to draw.
        const predicted = clock.ms + (now - clock.at) * (clock.speed + speed) / 2;
        const err = target - predicted;
        if (Math.abs(err) <= cfg.ringSnapMs * Math.max(1, Math.abs(speed), Math.abs(clock.speed))) {
            // Once the ring rests, glide the last bit to the engine position.
            ms = predicted + (speed === 0 ? err * Math.min(1, (now - ringAt) / cfg.ringSettleMs) * 0.3 : 0);
        }
    } else if (moving && clock) {
        const predicted = clock.ms + (now - clock.at) * speed;
        const err = target - predicted;
        if (!fresh && now - freshAt <= cfg.staleMs) {
            ms = predicted;
        } else if (fresh && Math.abs(err) <= cfg.snapMs * Math.max(1, Math.abs(speed))) {
            ms = predicted + err * cfg.slewGain;
        }
    }
    ms = Math.min(Math.max(ms, 0), durationMs);
    st.clock = {ms: ms, at: now, target: target, freshAt: freshAt, speed: speed, ringAt: ringAt};
    return ms;
};

PioneerDDJ1000HID.samplesToMs = function(group, samples) {
    return samples * 1000 / ((engine.getValue(group, "track_samplerate") || 44100) * 2);
};

PioneerDDJ1000HID.hotCuePackets = function(deck) {
    const group = PioneerDDJ1000HID.group(deck);
    const cues = [];
    for (let n = 1; n <= 16; n++) {
        const pos = engine.getValue(group, `hotcue_${n}_position`);
        if (engine.getValue(group, `hotcue_${n}_status`) > 0 && pos >= 0) {
            cues.push({
                slot: n - 1,
                ms: PioneerDDJ1000HID.samplesToMs(group, pos),
                color: DDJ1000Jog.hotCueColor(engine.getValue(group, `hotcue_${n}_type`),
                    engine.getValue(group, `hotcue_${n}_color`)),
            });
        }
    }
    return DDJ1000Jog.hotCuePackets(deck, PioneerDDJ1000HID.state[deck].durationMs, cues);
};

// The position when the screen shows it, else playposition (15 Hz) advanced at the playing speed.
PioneerDDJ1000HID.estimateElapsedMs = function(deck, group, durationMs) {
    if (typeof engine.getPlayPositionAt === "function") {
        const pos = engine.getPlayPositionAt(group, PioneerDDJ1000HID.config.displayLatencyMs);
        if (pos >= 0) {
            return Math.min(pos, 1) * durationMs;
        }
    }
    const sample = PioneerDDJ1000HID.state[deck].position;
    let pos = engine.getValue(group, "playposition");
    if (!(pos >= 0)) {
        pos = 0;
    }
    const reported = Math.min(pos, 1) * durationMs;
    if (!sample || !engine.getValue(group, "play") || PioneerDDJ1000HID.scratching(group) || durationMs <= 0) {
        return reported;
    }
    const speed = (engine.getValue(group, "rate_ratio") || 1) * (engine.getValue(group, "reverse") ? -1 : 1);
    const ms = Math.min(100, Date.now() - sample.at);
    const estimate = Math.min(Math.max(sample.value, 0), 1) * durationMs + ms * speed;
    return Math.min(Math.max(estimate, 0), durationMs);
};

// ---------------------------------------------------------------------------
// Per-deck state and engine wiring
// ---------------------------------------------------------------------------
PioneerDDJ1000HID.state = {};
PioneerDDJ1000HID.connections = [];
PioneerDDJ1000HID.unlocked = false;
PioneerDDJ1000HID.statusTimer = 0;

PioneerDDJ1000HID.newState = function() {
    return {loaded: false, playing: false, durationMs: 0, grid: null, loadTimer: 0,
        artTimer: 0, artTries: 0, blankWave: false, player: null, position: null, clock: null, cueTimer: 0
    };
};

PioneerDDJ1000HID.init = function() {
    if (typeof DDJ1000Jog === "undefined") {
        engine.log("DDJ-1000 HID: jog-lib not loaded; jog screens disabled");
        return;
    }
    PioneerDDJ1000HID.decks.forEach((deck) => {
        const group = PioneerDDJ1000HID.group(deck);
        PioneerDDJ1000HID.state[deck] = PioneerDDJ1000HID.newState();
        PioneerDDJ1000HID.connect(group, "track_loaded", (v) => PioneerDDJ1000HID.onLoad(deck, v));
        ["file_bpm", "beat_next"].forEach((key) => {
            PioneerDDJ1000HID.connect(group, key, () => PioneerDDJ1000HID.gridChanged(deck));
        });
        PioneerDDJ1000HID.connect(group, "play", (v) => {
            PioneerDDJ1000HID.state[deck].playing = v > 0.5;
        });
        PioneerDDJ1000HID.connect(group, "playposition", (v) => {
            PioneerDDJ1000HID.state[deck].position = {value: v, at: Date.now()};
        });
        for (let n = 1; n <= 16; n++) {
            ["status", "position", "type", "color"].forEach((key) => {
                PioneerDDJ1000HID.connect(group, `hotcue_${n}_${key}`, () => PioneerDDJ1000HID.cuesChanged(deck));
            });
        }
        PioneerDDJ1000HID.connectWave(deck);
        if (engine.getValue(group, "track_loaded") > 0.5) {
            PioneerDDJ1000HID.onLoad(deck, 1);
        }
    });
    PioneerDDJ1000HID.statusTimer = engine.beginTimer(
        PioneerDDJ1000HID.config.tickMs, PioneerDDJ1000HID.tick);
};

PioneerDDJ1000HID.shutdown = function() {
    if (PioneerDDJ1000HID.statusTimer) {
        engine.stopTimer(PioneerDDJ1000HID.statusTimer);
        PioneerDDJ1000HID.statusTimer = 0;
    }
    PioneerDDJ1000HID.decks.forEach((deck) => {
        const st = PioneerDDJ1000HID.state[deck];
        if (st && st.loadTimer) {
            engine.stopTimer(st.loadTimer);
        }
        if (st && st.artTimer) {
            engine.stopTimer(st.artTimer);
        }
        if (st && st.cueTimer) {
            engine.stopTimer(st.cueTimer);
        }
    });
    // Without the stream the unit leaves performance mode on its own.
    PioneerDDJ1000HID.pending = [];
    PioneerDDJ1000HID.connections.forEach((c) => c.disconnect());
    PioneerDDJ1000HID.connections = [];
};

PioneerDDJ1000HID.connect = function(group, key, cb) {
    const c = engine.makeConnection(group, key, cb);
    if (c) {
        PioneerDDJ1000HID.connections.push(c);
    }
    return c;
};

// ---------------------------------------------------------------------------
// Track data
// ---------------------------------------------------------------------------
PioneerDDJ1000HID.onLoad = function(deck, loaded) {
    const st = PioneerDDJ1000HID.state[deck];
    st.loaded = loaded > 0.5;
    if (st.loadTimer) {
        engine.stopTimer(st.loadTimer);
        st.loadTimer = 0;
    }
    if (st.artTimer) {
        engine.stopTimer(st.artTimer);
        st.artTimer = 0;
    }
    if (!st.loaded) {
        return;
    }
    st.artTries = 0;
    st.gridSent = false;
    st.durationMs = 0;
    st.blankWave = false;
    st.artSent = false;
    st.artCleared = false;
    st.cuesSent = false;
    // duration and bpm may not be set yet when track_loaded fires.
    st.loadTimer = engine.beginTimer(PioneerDDJ1000HID.config.renderDelayMs, () => {
        st.loadTimer = 0;
        PioneerDDJ1000HID.renderContext(deck);
    }, true);
};

// Scripts cannot read the beats, so the grid is rebuilt as a constant one:
// the period from file_bpm (beat_next - beat_prev without it), the phase
// from beat_next.
PioneerDDJ1000HID.gridOf = function(group) {
    const prev = engine.getValue(group, "beat_prev");
    const next = engine.getValue(group, "beat_next");
    const bpm = engine.getValue(group, "file_bpm");
    let period = bpm > 0 ? 60000 / bpm : 0;
    if (!(period > 0) && prev >= 0 && next > prev) {
        period = PioneerDDJ1000HID.samplesToMs(group, next - prev);
    }
    const anchor = next >= 0 ? next : prev;
    if (!(period > 0) || !(anchor >= 0)) {
        return null;
    }
    const anchorMs = PioneerDDJ1000HID.samplesToMs(group, anchor);
    const firstMs = ((anchorMs % period) + period) % period;
    return {bpm: 60000 / period, firstMs: firstMs, period: period};
};

PioneerDDJ1000HID.sendGrid = function(deck) {
    const st = PioneerDDJ1000HID.state[deck];
    const grid = PioneerDDJ1000HID.gridOf(PioneerDDJ1000HID.group(deck));
    if (!grid || !(st.durationMs > 0)) {
        return;
    }
    const beats = DDJ1000Jog.makeBeats(grid.bpm, st.durationMs, grid.firstMs);
    PioneerDDJ1000HID.sendBurst(DDJ1000Jog.beatgridPackets(deck, beats));
    st.gridSent = true;
    st.grid = grid;
};

// Whether a grid moved more than 5 ms anywhere in the track. Resending blanks
// the beat ruler for a moment.
PioneerDDJ1000HID.gridMoved = function(a, b, durationMs) {
    if (!a || !b) {
        return true;
    }
    const beats = (durationMs || 0) / a.period;
    if (Math.abs(a.period - b.period) * Math.max(beats, 1) > 5) {
        return true;
    }
    const d = Math.abs(a.firstMs - b.firstMs) % a.period;
    return Math.min(d, a.period - d) > 5;
};

// beat_next changes on every beat, so only a moved grid is resent.
PioneerDDJ1000HID.gridChanged = function(deck) {
    const st = PioneerDDJ1000HID.state[deck];
    if (!st || !st.loaded) {
        return;
    }
    const grid = PioneerDDJ1000HID.gridOf(PioneerDDJ1000HID.group(deck));
    if (grid && PioneerDDJ1000HID.gridMoved(grid, st.gridSent ? st.grid : null, st.durationMs)) {
        PioneerDDJ1000HID.sendGrid(deck);
    }
};

PioneerDDJ1000HID.cuesChanged = function(deck) {
    const st = PioneerDDJ1000HID.state[deck];
    if (!st || !st.loaded || !st.cuesSent || st.cueTimer) {
        return;
    }
    st.cueTimer = engine.beginTimer(50, () => {
        st.cueTimer = 0;
        if (st.loaded) {
            PioneerDDJ1000HID.sendBurst(PioneerDDJ1000HID.hotCuePackets(deck));
            PioneerDDJ1000HID.sendBurst(DDJ1000Jog.cueInfoPackets(deck, st.durationMs));
        }
    }, true);
};

// Sends a loaded track's data once, in rekordbox's order: beat grid, hot cues,
// cover art, waveform. The waveform goes out at most twice (empty, then the
// analysed one): every resend redraws the screen and slows the stream.
PioneerDDJ1000HID.renderContext = function(deck) {
    const group = PioneerDDJ1000HID.group(deck);
    const st = PioneerDDJ1000HID.state[deck];
    const durationS = engine.getValue(group, "duration");
    st.durationMs = Math.round((durationS || 0) * 1000);

    if (!st.gridSent) {
        PioneerDDJ1000HID.sendGrid(deck);
    }

    if (!st.cuesSent && st.durationMs > 0) {
        PioneerDDJ1000HID.sendBurst(PioneerDDJ1000HID.hotCuePackets(deck));
        PioneerDDJ1000HID.sendBurst(DDJ1000Jog.cueInfoPackets(deck, st.durationMs));
        st.cuesSent = true;
    }

    PioneerDDJ1000HID.sendArt(deck);
    PioneerDDJ1000HID.sendWave(deck);
};

// getCoverArt returns nothing until the cover is loaded, so try a few times.
PioneerDDJ1000HID.sendArt = function(deck) {
    const cfg = PioneerDDJ1000HID.config;
    const st = PioneerDDJ1000HID.state[deck];
    if (st.artSent || st.artTimer || st.artTries >= cfg.artTries || typeof engine.getCoverArt !== "function") {
        return;
    }
    st.artTries++;
    const art = engine.getCoverArt(PioneerDDJ1000HID.group(deck), 80, DDJ1000Jog.ART_MAX);
    if (art && art.length > 0) {
        PioneerDDJ1000HID.sendBurst(DDJ1000Jog.artPackets(deck, art));
        st.artSent = true;
        return;
    }
    if (!st.artCleared) {
        // The unit keeps the previous artwork until it is cleared.
        PioneerDDJ1000HID.sendBurst(DDJ1000Jog.artPackets(deck, []));
        st.artCleared = true;
    }
    st.artTimer = engine.beginTimer(cfg.artRetryMs, () => {
        st.artTimer = 0;
        PioneerDDJ1000HID.sendArt(deck);
    }, true);
};

// Mixxx reports the waveform when a track is loaded, analysed or cleared.
// Without getWaveformSummary() (older Mixxx) the waveform stays blank.
PioneerDDJ1000HID.connectWave = function(deck) {
    const player = engine.getPlayer(PioneerDDJ1000HID.group(deck));
    if (!player || typeof player.getWaveformSummary !== "function") {
        return;
    }
    const st = PioneerDDJ1000HID.state[deck];
    // Also keeps the player, and with it the connection, alive.
    st.player = player;
    player.waveformSummaryChanged.connect(() => {
        // While loadTimer runs, renderContext is about to send the waveform.
        if (st.loaded && !st.loadTimer) {
            PioneerDDJ1000HID.sendWave(deck);
        }
    });
};

// Sends the waveform, or once a blank one while there is none.
PioneerDDJ1000HID.sendWave = function(deck) {
    const st = PioneerDDJ1000HID.state[deck];
    const points = st.player ?
        DDJ1000Jog.wavePointsFromSummary(st.player.getWaveformSummary(DDJ1000Jog.WAVE_POINTS)) : null;
    if (!points && st.blankWave) {
        return;
    }
    st.blankWave = !points;
    PioneerDDJ1000HID.sendBurst(DDJ1000Jog.wavePackets(
        deck, points || DDJ1000Jog.emptyWavePoints(), false, true));
};

// ---------------------------------------------------------------------------
// Input reports start with 00 20 in performance mode: resend the track data
// then, as the unit ignores it before.
// ---------------------------------------------------------------------------
PioneerDDJ1000HID.incomingData = function(data) {
    const bytes = (data instanceof ArrayBuffer) ? new Uint8Array(data) : data;
    if (!bytes || bytes.length < 2) {
        return;
    }
    const performance = bytes[0] === 0x00 && (bytes[1] & 0x20) !== 0;
    if (performance && !PioneerDDJ1000HID.unlocked) {
        PioneerDDJ1000HID.unlocked = true;
        engine.log("DDJ-1000 HID: unit in performance mode; pushing render context");
        PioneerDDJ1000HID.decks.forEach((deck) => {
            if (PioneerDDJ1000HID.state[deck] && PioneerDDJ1000HID.state[deck].loaded) {
                PioneerDDJ1000HID.renderContext(deck);
            }
        });
    } else if (!performance && PioneerDDJ1000HID.unlocked && bytes[0] === 0x00) {
        PioneerDDJ1000HID.unlocked = false;
    }
};
