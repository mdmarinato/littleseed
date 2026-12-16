// A turn describes the programmed rhythm. The halo uses the engine's real
// triggers, including skipped hits, timing offsets and per-track transport.
const $ = (id) => document.getElementById(id);
const hit = (t, i) => ((i < 32 ? t.stepsLow : t.stepsHigh) >>> i % 32) & 1;
const tau = 2 * Math.PI;
const pad = (n) => String(n).padStart(2, '0');
const gcd = (a, b) => (b ? gcd(b, a % b) : a);

export function rhythmLength(t) {
    if (!t.stepsLow && !t.stepsHigh) return t.cycle;
    for (let n = 1; n < t.cycle; ++n) {
        if (t.cycle % n) continue;
        let i = n;
        for (; i < t.cycle; ++i) if (hit(t, i) !== hit(t, i % n)) break;
        if (i === t.cycle) return n;
    }
    return t.cycle;
}

export function commonPeriod(lengths) {
    // Include the 4/4 bar. This describes repetition, not simultaneous notes.
    return lengths.reduce((a, b) => (a / gcd(a, b)) * b, 16) / 16;
}

export function mountOrbit({ command, colors, label, id }) {
    const canvas = $('sky'),
        ctx = canvas.getContext('2d');
    const list = $('orbit-list'),
        panel = $('orbit');
    const reduced = matchMedia('(prefers-reduced-motion: reduce)');
    let state,
        stamp,
        raf,
        pinned = '',
        signature,
        rows = [],
        layout = [];
    let moving = !reduced.matches,
        fold = true;
    const pulses = new Map();
    const visible = () => $('studio').dataset.page === 'orbit' && !$('studio').hidden && !document.hidden;
    const request = () => {
        if (state && !raf && visible()) raf = requestAnimationFrame(draw);
    };
    function motion(enabled) {
        moving = enabled;
        $('orbit-motion').setAttribute('aria-pressed', moving);
        request();
    }
    motion(moving);
    reduced.addEventListener('change', () => motion(!reduced.matches));
    $('orbit-motion').onclick = () => motion(!moving);
    $('fold').onclick = () => {
        fold = !fold;
        $('fold').setAttribute('aria-pressed', fold);
        $('orbit-explainer').textContent =
            (fold ? 'One turn per repeating rhythm.' : 'One turn per full track cycle.') +
            ' Tap a name to highlight it.';
        refresh();
    };
    function focus(key) {
        pinned = key === pinned ? '' : key;
        refresh();
    }
    function makeRow(t) {
        const row = document.createElement('div');
        const key = id(t);
        const select = document.createElement('button'),
            mute = document.createElement('button');
        const name = document.createElement('span'),
            length = document.createElement('small');
        name.textContent = label(t);
        select.append(name, length);
        select.onclick = () => focus(key);
        select.setAttribute('aria-label', 'Highlight ' + label(t));
        mute.textContent = 'M';
        mute.setAttribute('aria-label', 'Orbit mute ' + label(t));
        mute.onclick = () =>
            command(key + (mute.getAttribute('aria-pressed') === 'true' ? ' unmute' : ' mute'));
        row.style.setProperty('--track', colors[t.channel - 1]);
        row.append(select, mute);
        list.append(row);
        return (data) => {
            select.setAttribute('aria-pressed', pinned === key);
            mute.setAttribute('aria-pressed', !data.t.performanceTarget);
            row.classList.toggle('quiet', data.quiet);
            length.textContent = data.n + (data.n === 1 ? ' step' : ' steps');
        };
    }
    function refresh() {
        if (!state || !visible()) return;
        const tracks = state.mixer.channels;
        const kick = tracks.find((t) => t.name === 'kick');
        const solo = tracks.some((t) => t.solo);
        const order = kick ? [kick, ...tracks.filter((t) => t !== kick)] : tracks;
        const next = order.map((t) => id(t) + ':' + t.channel).join('/');
        if (signature !== next) {
            signature = next;
            if (!order.some((t) => id(t) === pinned)) pinned = '';
            list.replaceChildren();
            rows = order.map(makeRow);
            if (!rows.length) list.textContent = 'Add a track in SEQ to see its rhythm.';
        }
        layout = order.map((t) => ({
            t,
            key: id(t),
            color: colors[t.channel - 1],
            center: t === kick,
            quiet: !t.level || !t.monitor || !t.performanceGain || !!t.transport || (solo && !t.solo),
            n: fold ? rhythmLength(t) : t.cycle,
        }));
        rows.forEach((render, i) => render(layout[i]));
        const bars = commonPeriod(layout.filter((d) => !d.t.transport).map((d) => d.n));
        $('orbit-span').textContent = layout.some((d) => !d.t.transport)
            ? bars.toLocaleString('en-US') + (bars === 1 ? ' bar' : ' bars')
            : '—';
        $('orbit-count').textContent = pad(order.length) + ' TRACK' + (order.length === 1 ? '' : 'S');
        $('orbit-position').textContent = 'BAR ' + pad(state.bar) + '  /  BEAT ' + state.beat;
        request();
    }
    $('pages').addEventListener('click', refresh);
    document.addEventListener('visibilitychange', refresh);
    new ResizeObserver(request).observe(panel);
    canvas.onclick = (event) => {
        const bounds = canvas.getBoundingClientRect();
        const r =
            (Math.hypot(event.offsetX - bounds.width / 2, event.offsetY - bounds.height / 2) /
                Math.min(bounds.width, bounds.height)) *
            600;
        const nearest = layout.find((d) => Math.abs(d.radius - r) < 13 || (d.center && r < d.radius));
        focus(nearest?.key || '');
    };
    function circle(x, y, r, color, fill = true) {
        ctx.beginPath();
        ctx.arc(x, y, r, 0, tau);
        if (fill) {
            ctx.fillStyle = color;
            ctx.fill();
        } else {
            ctx.strokeStyle = color;
            ctx.stroke();
        }
    }
    function draw(now) {
        raf = 0;
        if (!visible()) return;
        const w = canvas.clientWidth,
            h = canvas.clientHeight;
        if (!w || !h) return;
        const ratio = Math.min(2, devicePixelRatio);
        if (canvas.width !== Math.round(w * ratio) || canvas.height !== Math.round(h * ratio)) {
            canvas.width = Math.round(w * ratio);
            canvas.height = Math.round(h * ratio);
        }
        const scale = Math.min(canvas.width, canvas.height) / 600;
        ctx.setTransform(scale, 0, 0, scale, canvas.width / 2, canvas.height / 2);
        ctx.clearRect(
            -canvas.width / scale / 2,
            -canvas.height / scale / 2,
            canvas.width / scale,
            canvas.height / scale
        );
        for (let i = 0; i < 64; ++i) {
            ctx.rotate(tau / 64);
            ctx.fillStyle = i % 16 ? (i % 4 ? '#384548' : '#68777c') : '#cbdbd9';
            ctx.fillRect(-1, 269, 2, i % 16 ? (i % 4 ? 3 : 6) : 11);
        }
        const play = moving && state.running && !state.paused;
        const elapsed = play ? (Math.max(0, Math.min(90, now - stamp)) * state.bpm) / 15000 : 0;
        const part = moving ? (state.fraction || 0) + elapsed : 0;
        const outer = layout.filter((d) => !d.center);
        let index = 0;
        const center = layout.find((d) => d.center);
        for (const d of layout) {
            const { t, n, key, color, quiet } = d;
            const r = (d.radius = d.center ? 55 : 79 + 166 * (++index / outer.length));
            const phase = moving ? (t.step - 1 + (t.transport ? 0 : part)) / n : 0;
            const flash = play && !quiet ? Math.max(0, 1 - (now - (pulses.get(key) ?? -Infinity)) / 180) : 0;
            ctx.save();
            ctx.globalAlpha = (quiet ? 0.26 : 1) * (pinned && pinned !== key ? 0.24 : 1);
            ctx.lineWidth = pinned === key ? 2.4 : 1.25;
            circle(0, 0, r, color + (pinned === key ? 'b0' : '52'), false);
            for (let i = 0; i < n; ++i) {
                const a = (tau * i) / n;
                const active = hit(t, i);
                circle(Math.sin(a) * r, -Math.cos(a) * r, active ? 3.9 : 1.6, active ? color : '#596064');
            }
            if (moving && n > 1) {
                ctx.beginPath();
                ctx.arc(0, 0, r, tau * (phase - 0.344), tau * (phase - 0.25));
                ctx.strokeStyle = color + '91';
                ctx.lineWidth = 2.5;
                ctx.stroke();
            }
            const x = r * Math.sin(tau * phase),
                y = -r * Math.cos(tau * phase);
            circle(x, y, 13 + 5 * flash, color + '22');
            ctx.shadowColor = color;
            ctx.shadowBlur = 14 * scale;
            circle(x, y, 8 + 2 * flash, color);
            circle(x - 2, y - 2, 3, '#ffffffad');
            if (d.center) {
                circle(0, 0, 35 + 12 * flash, color + '44');
                circle(0, 0, 30 + 5 * flash, color);
            }
            ctx.restore();
        }
        if (!center) circle(0, 0, 30, '#243432');
        ctx.textAlign = 'center';
        ctx.font = 'bold 15px monospace';
        ctx.fillStyle = center && !center.quiet && (!pinned || pinned === center.key) ? '#231916' : '#ffffff';
        ctx.fillText(center ? 'KICK' : '4/4', 0, 5);
        if (play) request();
    }
    return {
        update(next) {
            if (state !== next) {
                stamp = performance.now();
                if (!next.running) pulses.clear();
                for (const t of next.mixer.channels)
                    if (next.fired & (1 << (t.channel - 1))) pulses.set(id(t), stamp);
            }
            state = next;
            refresh();
        },
    };
}
