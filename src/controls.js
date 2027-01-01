'use strict';
/* Knobs, option rows and the small DOM helper. Controls are built from a source's schema. */
{
  const {clamp} = DAW;
  /* Gives an element these children. What is there already is not taken out, or it would lose the focus, a knob in somebody's hand and the place it is scrolled to. */
  DAW.arrange = (el, want) => {
    const all = new Set(want);
    for (const x of [...el.children]) if (!all.has(x)) x.remove();
    want.forEach((x, i) => { if (el.children[i] !== x) el.insertBefore(x, el.children[i] ?? null); });
  };
  const h = DAW.h = (tag, props = {}, ...kids) => {
    const e = document.createElement(tag);
    for (const [k, v] of Object.entries(props)) {
      if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
      else if (k in e && k !== 'list') e[k] = v;
      else e.setAttribute(k, v);
    }
    e.append(...kids.flat().filter(k => k != null));
    return e;
  };
  const svg = (tag, attrs) => {
    const e = document.createElementNS('http://www.w3.org/2000/svg', tag);
    for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
    return e;
  };

  DAW.format = (p, v) => {
    const sign = p.bipolar && v > 0 ? '+' : '';
    const n = x => (Math.abs(x) < 10 ? +x.toFixed(1) : Math.round(x)).toString().replace('-', '−');
    if (p.top && v >= p.max) return p.top; // a knob whose highest place means something else
    if (p.none && v <= p.min) return p.none; // or its lowest
    if (p.names) return p.names[Math.round(v)];
    if (p.digits && v < 10) return +v.toFixed(p.digits) + ' ' + p.unit;
    switch (p.unit) {
      case '%': return Math.round(v * 100) + '%';
      case 's': return v < .9995 ? (v < .01 ? +(v * 1000).toFixed(1) : Math.round(v * 1000)) + ' ms' : v.toFixed(2) + ' s';
      case 'Hz': return v >= 1000 ? (v / 1000).toFixed(1) + ' kHz' : n(v) + ' Hz';
      case '°': return sign + Math.round(v).toString().replace('-', '−') + '°';
      case 'ms': return sign + (Math.abs(v) < 10 ? +v.toFixed(2) : +v.toFixed(1)).toString().replace('-', '−') + ' ms';
      case 'm': return v < 1 ? Math.round(v * 100) + ' cm' : v.toFixed(v < 20 ? 1 : 0) + ' m';
      case 'ct': return sign + n(v) + ' ct';
      case 'st': return sign + n(v) + ' st';
      case 'oct': return sign + n(v) + ' oct';
      case 'dB': return sign + n(v) + ' dB';
      case ':1': return +v.toFixed(1) + ':1';
      case 'q': return v.toFixed(v < 10 ? 2 : 1);
      case 'vol': return v <= -60 ? '−∞ dB' : (v > .04 ? '+' : '') + n(Math.abs(v) < .05 ? 0 : v) + ' dB';
      case 'level': return v <= -60 ? '−∞' : (v > .04 ? '+' : '') + n(Math.abs(v) < .05 ? 0 : v); // decibels where there is no room to say so
      case 'side': if (Math.abs(v) < .005) return 'C'; // a pan where there is little room
      case 'pan': return Math.abs(v) < .005 ? 'Center' : `${Math.round(Math.abs(v) * 100)} ${v < 0 ? 'L' : 'R'}`;
      case 'tone': return Math.abs(v) < .005 ? 'Off' : `${v > 0 ? 'Highs' : 'Lows'} ${Math.round(Math.abs(v) * 100)}%`;
      case 'beats': return v < .005 ? 'Off' : +v.toFixed(2) + (Math.abs(v - 1) < .005 ? ' beat' : ' beats');
      case '×': return '×' + (+v.toFixed(1));
      case 'note': return DAW.noteName(v);
      default: return sign + n(v);
    }
  };
  /* Reads what a person types for a value: "2.5k", "-3 dB", "40 ms", "30 L". Null if it is not a number. */
  DAW.parse = (p, text) => {
    if (p.names) { const i = p.names.indexOf(text.trim().toLowerCase()); return i < 0 ? null : i; }
    const t = text.trim().toLowerCase().replace('−', '-').replace(',', '.'), m = t.match(/^([+-]?\d*\.?\d+)\s*(k?)/);
    if (!m) return /^(pan|side)$/.test(p.unit) && t.startsWith('c') ? 0 : null;
    let v = +m[1] * (m[2] ? 1000 : 1);
    if (p.unit === '%') v /= 100;
    if (p.unit === 'm' && /cm/.test(t)) v /= 100;
    if (p.unit === 's' && (/ms/.test(t) || (!/s/.test(t) && v > p.max))) v /= 1000;
    if (/^(pan|side)$/.test(p.unit)) v = Math.abs(v) / 100 * (/l/.test(t) || (v < 0 && !/r/.test(t)) ? -1 : 1);
    if (p.unit === 'tone') v = Math.abs(v) / 100 * (/l/.test(t) || v < 0 ? -1 : 1);
    if (p.step) v = Math.round(v / p.step) * p.step;
    return DAW.clamp(v, p.min, p.max);
  };
  const toPos = (p, v) => p.place ? (p.place(v) - p.place(p.min)) / (p.place(p.max) - p.place(p.min)) : p.curve === 'fader' ? 1 - Math.sqrt((p.max - v) / (p.max - p.min)) : p.curve === 'log' ? Math.log(v / p.min) / Math.log(p.max / p.min) : (v - p.min) / (p.max - p.min);
  const toVal = (p, x) => {
    x = DAW.clamp(x, 0, 1);
    const v = p.place ? p.from(p.place(p.min) + x * (p.place(p.max) - p.place(p.min))) : p.curve === 'fader' ? p.max - (p.max - p.min) * (1 - x) ** 2 : p.curve === 'log' ? p.min * (p.max / p.min) ** x : p.min + x * (p.max - p.min);
    return p.step ? Math.round(v / p.step) * p.step : v;
  };
  const arc = (from, to) => {
    const pt = x => { const a = (x * 270 - 225) * Math.PI / 180; return [28 + 23 * Math.cos(a), 28 + 23 * Math.sin(a)]; };
    const [a, b] = from < to ? [from, to] : [to, from], [x1, y1] = pt(a), [x2, y2] = pt(b);
    return b - a < .002 ? '' : `M${x1} ${y1}A23 23 0 ${(b - a) * 270 > 180 ? 1 : 0} 1 ${x2} ${y2}`;
  };

  Object.assign(DAW, {toPos, toVal,
    VOLUME: {id: 'volume', group: 'Channel', label: 'Volume', def: 0, min: -60, max: 6, curve: 'fader', unit: 'vol'},
    SEND: {id: 'send', group: 'Channel', label: 'Send', def: -12, min: -60, max: 6, curve: 'fader', unit: 'vol'},
    PAN: {id: 'pan', group: 'Channel', label: 'Pan', def: 0, min: -1, max: 1, unit: 'pan', bipolar: true}});

  /* Writes the text of a pan, such as 34R 41R, with its letters apart, as the Mixer shows them lighter. */
  const lettered = (el, text) => { if (el.textContent !== text) el.replaceChildren(...text.split(/(?<=\d ?)([LR])/).filter(Boolean).map(x => /^[LR]$/.test(x) ? h('i', {}, x) : x)); };
  /* A value as text. Double-click it to type another. */
  DAW.readout = (p, get, set) => {
    const read = h('output');
    read.sync = () => { const text = DAW.format(p, get()); if (/^(pan|side)$/.test(p.unit)) lettered(read, text); else read.textContent = text; };
    read.addEventListener('dblclick', () => {
      if (p.unit === 'note') return;
      const box = h('input', {className: 'typed', value: read.textContent, 'aria-label': p.label});
      let open = true;
      const end = keep => { if (!open) return; open = false; const v = keep ? DAW.parse(p, box.value) : null; box.replaceWith(read); if (v !== null && v !== get()) set(v); read.sync(); };
      box.addEventListener('keydown', e => { e.stopPropagation(); if (e.key === 'Enter') end(true); if (e.key === 'Escape') end(false); });
      box.addEventListener('blur', () => end(true));
      read.replaceWith(box);
      box.select();
    });
    return read;
  };
  /* What arrow keys, Page Up and Down, Home and End make of a value. Null for any other key. */
  const byKey = (e, p, v) => {
    const d = {ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 10, PageDown: -10}[e.key];
    return d ? p.step ? DAW.clamp(v + d * p.step, p.min, p.max) : toVal(p, toPos(p, v) + d * .02) : e.key === 'Home' ? p.min : e.key === 'End' ? p.max : null;
  };
  const asSlider = (el, p, v) => { el.setAttribute('aria-valuenow', +v.toFixed(3)); el.setAttribute('aria-valuetext', DAW.format(p, v)); };

  /* A fader. The cap moves with the pointer from wherever it is taken, so a press never makes the level jump.
     Shift is fine, double-click resets, and the arrow keys work. Its height is up to the styles. */
  DAW.fader = (p, get, set) => {
    const cap = h('i'), el = h('div', {className: 'fader', tabIndex: 0, role: 'slider', 'aria-orientation': 'vertical', 'aria-label': `${p.group}: ${p.label}`, 'aria-valuemin': p.min, 'aria-valuemax': p.max}, cap);
    el.sync = () => { const v = get(); cap.style.setProperty('--at', toPos(p, v)); asSlider(el, p, v); };
    const put = v => { if (v !== get()) { set(v); el.sync(); } };
    let d = null;
    el.addEventListener('pointerdown', e => {
      if (e.button) return;
      el.setPointerCapture(e.pointerId);
      d = {y: e.clientY, at: toPos(p, get()), room: el.clientHeight - cap.offsetHeight};
    });
    el.addEventListener('pointermove', e => {
      if (!d) return;
      d.at += (d.y - e.clientY) / Math.max(40, d.room) * (e.shiftKey ? .15 : 1); // kept unclamped, so the cap waits at an end until the pointer returns
      d.y = e.clientY;
      put(toVal(p, d.at));
    });
    for (const n of ['pointerup', 'pointercancel']) el.addEventListener(n, () => { d = null; });
    el.addEventListener('dblclick', () => put(p.def));
    el.addEventListener('keydown', e => { const v = byKey(e, p, get()); if (v !== null) { e.preventDefault(); put(v); } });
    el.sync();
    return el;
  };

  /* Drag up and down (or left and right); arrow keys; double-click resets. */
  DAW.knob = (p, get, set) => {
    const value = svg('path', {class: 'val'}), dot = svg('line', {class: 'hand', x1: 28, y1: 13, x2: 28, y2: 21});
    const pic = svg('svg', {viewBox: '0 0 56 56', 'aria-hidden': 'true'});
    pic.append(svg('path', {class: 'track', d: arc(0, 1)}), value, svg('circle', {class: 'cap', cx: 28, cy: 28, r: 17}), dot);
    const read = DAW.readout(p, get, v => put(v));
    const dial = h('div', {className: 'dial', tabIndex: 0, role: 'slider', 'aria-label': `${p.group}: ${p.label}`, 'aria-valuemin': p.min, 'aria-valuemax': p.max}, pic);
    const el = h('div', {className: 'knob'}, dial, h('span', {}, p.short ?? p.label), read);
    const draw = el.sync = () => {
      const v = get(), x = toPos(p, v);
      value.setAttribute('d', arc(p.bipolar ? toPos(p, 0) : 0, x));
      dot.setAttribute('transform', `rotate(${x * 270 - 135} 28 28)`);
      read.sync();
      asSlider(dial, p, v);
    };
    const put = v => { if (v !== get()) { set(v); draw(); } };
    let drag = null;
    dial.addEventListener('pointerdown', e => {
      if (e.button) return;
      dial.setPointerCapture(e.pointerId);
      drag = {x: e.clientX, y: e.clientY, pos: toPos(p, get())};
    });
    dial.addEventListener('pointermove', e => {
      if (!drag) return;
      drag.pos = DAW.clamp(drag.pos + (drag.y - e.clientY + e.clientX - drag.x) / (e.shiftKey ? 1200 : 180), 0, 1);
      drag.x = e.clientX; drag.y = e.clientY;
      put(toVal(p, drag.pos));
    });
    for (const n of ['pointerup', 'pointercancel']) dial.addEventListener(n, () => { drag = null; });
    dial.addEventListener('dblclick', () => put(p.def));
    dial.addEventListener('keydown', e => {
      const v = byKey(e, p, get());
      if (v !== null) { e.preventDefault(); put(v); }
    });
    draw();
    return el;
  };

  /* Line icons, drawn on a 24 by 24 grid. index.html uses them through data-icon. */
  const ICONS = {
    loop: 'M7 8h9a4 4 0 0 1 0 8H8a4 4 0 0 1-4-4M10 4.5 6.5 8l3.5 3.5', click: 'M8.5 4h7l3.5 16H5zM12 15.5 17.5 6.500M7 15.500h10',
    snap: 'M5 4v8a7 7 0 0 0 14 0V4h-4.500v8a2.5 2.5 0 0 1-5 0V4zM5 8.500h4.500M14.5 8.500H19',
    undo: 'M9 5 4.5 9.5 9 14M5 9.500h9a5 5 0 0 1 0 10h-4', redo: 'M15 5l4.5 4.500L15 14M19 9.500h-9a5 5 0 0 0 0 10h4',
    cut: 'M7.5 8.5 19 18M7.5 15.5 19 6M8.2 6.500a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0zM8.2 17.500a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0z',
    copy: 'M9 9h11v11H9zM15 9V4H4v11h5', paste: 'M8 5.500H5V20h14V5.500h-3M9 3.500h6v4H9zM12 10.500v6M9 13.500h6', trash: 'M4.5 7h15M9.5 7V4h5v3M6.5 7l1 13h9l1-13M10.5 11v5.500M13.5 11v5.5',
    add: 'M12 5v14M5 12h14', close: 'M6 6l12 12M18 6 6 18', fit: 'M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5',
    mono: 'M18.5 12a6.500 6.500 0 1 1-13 0 6.500 6.500 0 0 1 13 0z', stereo: 'M15.5 12a6.500 6.500 0 1 1-13 0 6.500 6.500 0 0 1 13 0zM21.5 12a6.500 6.500 0 1 1-13 0 6.500 6.500 0 0 1 13 0z',
    split: 'M12 4v16M8.500 12a3.500 3.500 0 1 1-7 0 3.500 3.500 0 0 1 7 0zM22.500 12a3.500 3.500 0 1 1-7 0 3.500 3.500 0 0 1 7 0z', ice: 'M12 3v18M4.200 7.500l15.600 9M19.800 7.500l-15.600 9M9.500 4.500 12 7l2.500-2.500M9.500 19.500 12 17l2.500 2.500',
    pointer: 'M6 3.500 18.500 13l-6 .8-3 5.700z', pencil: 'M4.500 19.500l1-4L16 5l3 3L8.500 18.500zM14 7l3 3', eraser: 'M8.500 19.500 4 15 14 4.500l6 6-8.500 9zM9 9.800l6 6M8.500 19.500H20',
    glue: 'M8.500 10.500h7l1.500 10H7zM10 10.500V7.500l2-4 2 4v3', hush: 'M4 9.500h3.500L12 5.500v13l-4.500-4H4zM15.500 9.500l5 5M20.500 9.500l-5 5', fade: 'M3.500 19 20.500 5v14z',
    slip: 'M4 5v14M20 5v14M8 12h8M10.500 9 7.500 12l3 3M13.500 9l3 3-3 3', marquee: 'M4 8V5h3M10.500 5h3M17 5h3v3M20 10.500v3M20 16v3h-3M13.500 19h-3M7 19H4v-3M4 13.500v-3',
    fold: 'M7 10l5 5 5-5', wait: 'M12 4a8 8 0 1 1-8 8',
    lowcut: 'M4 20C4.500 11 7 7 12 7h9', highcut: 'M3 7h9c5 0 7.500 4 8 13', lowshelf: 'M3 7h4c5 0 5 10 10 10h4', highshelf: 'M3 17h4c5 0 5-10 10-10h4',
    lanes: 'M3 17l5-9 5 6 3-4 5-5M3 21h18',
    wide: 'M3 12h18M7 8l-4 4 4 4M17 8l4 4-4 4', high: 'M12 3v18M8 7l4-4 4 4M8 17l4 4 4-4'
  };
  /* Lets the person drag things up and down a list, such as the effects of a chain, or with `across` left and right along a row. The others make
     room as one passes, `scroller` scrolls while the pointer is at its edge and there is more of the list, and Escape puts everything back. `grips` has
     the part of each item that is dragged by. A press without a drag is still a click. `move(from, to)` is called when something was dropped at another place. */
  DAW.reorder = (items, grips, scroller, move, across = false) => {
    if (items.length < 2) return;
    const [client, start, stop_, room, offset, size, scroll, axis] = across ? ['clientX', 'left', 'right', 'clientWidth', 'offsetLeft', 'offsetWidth', 'scrollLeft', 'X'] : ['clientY', 'top', 'bottom', 'clientHeight', 'offsetTop', 'offsetHeight', 'scrollTop', 'Y'];
    items.forEach((item, from) => {
      const grip = grips[from], last = items.length - 1;
      let d = null, dropped = false;
      const place = () => {
        const [a, b] = d.spots[from], by = clamp(d.now - d.at + scroller[scroll] - d.top, d.spots[0][0] - a - 4, d.spots[last][1] - b + 4);
        // it goes past each one whose middle its front edge has reached, since they can differ in size
        d.to = by > 0 ? d.spots.findLastIndex(([x, y], i) => i === from || i > from && b + by > (x + y) / 2) : d.spots.findIndex(([x, y], i) => i === from || i < from && a + by < (x + y) / 2);
        items.forEach((x, i) => { x.style.transform = `translate${axis}(${x === item ? by : i > from && i <= d.to ? -d.step : i < from && i >= d.to ? d.step : 0}px)`; });
      };
      const creep = () => {
        const box = scroller.getBoundingClientRect(), at = scroller[scroll], back = d.now < box[start] + 14 && at > d.first, on = d.now > box[stop_] - 14 && at + scroller[room] < d.end;
        if (back || on) { scroller[scroll] += on ? 3 : -3; place(); }
        d.frame = requestAnimationFrame(creep);
      };
      const stop = () => {
        const was = d;
        d = null;
        cancelAnimationFrame(was.frame);
        removeEventListener('keydown', key, true);
        item.classList.remove('held');
        for (const x of items) x.style.transform = '';
        return was;
      };
      const key = e => { if (e.key !== 'Escape') return; e.preventDefault(); e.stopImmediatePropagation(); stop(); dropped = true; };
      grip.classList.add('grip');
      grip.addEventListener('pointerdown', e => {
        dropped = false;
        if (e.button || DAW.forMenu(e)) return;
        const edge = scroller.getBoundingClientRect()[start], at = scroller[scroll];
        grip.setPointerCapture(e.pointerId);
        d = {at: e[client], now: e[client], top: at, to: from, step: item[size] + items[1][offset] - items[0][offset] - items[0][size], spots: items.map(x => [x[offset], x[offset] + x[size]]), first: items[0].getBoundingClientRect()[start] - edge + at, end: items[last].getBoundingClientRect()[stop_] - edge + at + 5, moved: false};
      });
      grip.addEventListener('pointermove', e => {
        if (!d || (!d.moved && Math.abs(e[client] - d.at) < 5)) return;
        d.now = e[client];
        if (!d.moved) { d.moved = true; item.classList.add('held'); addEventListener('keydown', key, true); creep(); }
        place();
      });
      grip.addEventListener('pointerup', () => { if (!d) return; const {to, moved} = stop(); dropped = moved; if (moved && to !== from) move(from, to); });
      for (const n of ['pointercancel', 'lostpointercapture']) grip.addEventListener(n, () => { if (d) stop(); });
      grip.addEventListener('click', e => { if (dropped && e.detail) { e.preventDefault(); e.stopImmediatePropagation(); } dropped = false; }, true);
    });
  };
  /* Lets the person pick up a strip by its plain surface, anywhere but on its knobs and buttons, and put it down at another place among those of its
     kind: a track, a strip in the Mixer, a drum. A press without a drag still selects. Unlike `DAW.reorder` this is set up once for each strip, and the
     strips may differ in size. `list()` gives what is on show now as [strip, its elements], in order, and `me` is the strip of `grip`. `head()` is how
     much of the scroller's start is covered. Escape puts everything back. Option and an arrow do the same from the keyboard.
     `move(me, to)` puts it there, and can return what should have the focus then. */
  DAW.carry = (grip, {me, list, scroller, move, across = false, head = () => 0}) => {
    const [client, from, till, scroll, axis] = across ? ['clientX', 'left', 'right', 'scrollLeft', 'X'] : ['clientY', 'top', 'bottom', 'scrollTop', 'Y'], root = document.documentElement;
    const plain = e => !e.target.closest('button,select,input:not([readonly]),.knob,.fader,.typed,output');
    let d = null;
    grip.classList.add('carry');
    const begin = () => {
      const items = list().map(([strip, els]) => { const boxes = els.map(x => x.getBoundingClientRect()); return {strip, els, a: Math.min(...boxes.map(b => b[from])), z: Math.max(...boxes.map(b => b[till]))}; });
      const at = items.findIndex(x => x.strip === me);
      if (at < 0 || items.length < 2) return false;
      const mine = items[at];
      Object.assign(d, {items, at, to: at, mine, scrolled: scroller()[scroll], room: mine.z - mine.a + items[1].a - items[0].z, moved: true});
      grip.setPointerCapture(d.id);
      root.classList.add('carrying');
      for (const x of mine.els) x.classList.add('carried');
      creep();
      return true;
    };
    const place = () => {
      const {items, at, mine, room} = d, by = clamp(d.now - d.start + scroller()[scroll] - d.scrolled, items[0].a - mine.a - 4, items.at(-1).z - mine.z + 4), middle = x => (x.a + x.z) / 2;
      d.to = at;
      items.forEach((x, i) => { if (i > at && mine.z + by > middle(x)) d.to = Math.max(d.to, i); if (i < at && mine.a + by < middle(x)) d.to = Math.min(d.to, i); });
      items.forEach((x, i) => { for (const el of x.els) el.style.transform = `translate${axis}(${x === mine ? by : i > at && i <= d.to ? -room : i < at && i >= d.to ? room : 0}px)`; });
    };
    const creep = () => {
      const el = scroller(), box = el.getBoundingClientRect(), gone = el[scroll] - d.scrolled, a = box[from] + head(), z = box[till];
      const back = d.now < a + 20 && d.items[0].a - gone < a, on = d.now > z - 20 && d.items.at(-1).z - gone > z;
      if (back || on) { el[scroll] += (on ? 1 : -1) * clamp(4 + (on ? d.now - z : a - d.now) / 4, 3, 16); place(); }
      d.frame = requestAnimationFrame(creep);
    };
    const stop = () => {
      const was = d;
      d = null;
      removeEventListener('pointermove', go, true); removeEventListener('pointerup', drop, true); removeEventListener('pointercancel', stop, true); removeEventListener('blur', stop); removeEventListener('keydown', key, true);
      if (!was?.moved) return was;
      cancelAnimationFrame(was.frame);
      root.classList.remove('carrying');
      for (const x of was.items) for (const el of x.els) { el.classList.remove('carried'); el.style.transform = ''; }
      // the click that ends a drag is none
      const no = e => { e.preventDefault(); e.stopImmediatePropagation(); };
      addEventListener('click', no, {capture: true, once: true});
      const done = () => setTimeout(() => removeEventListener('click', no, true));
      if (was.up) done(); else addEventListener('pointerup', done, {once: true});
      return was;
    };
    const go = e => {
      if (e.pointerId !== d.id) return;
      d.now = e[client];
      if (!d.moved && (Math.abs(d.now - d.start) < 5 || !begin())) return;
      place();
    };
    const drop = e => {
      if (e.pointerId !== d.id) return;
      d.up = true;
      const was = stop(), now = was.moved && list().map(x => x[0]);
      if (was.moved && was.to !== was.at && now.length === was.items.length && now.every((s, i) => s === was.items[i].strip)) move(me, was.to); // unless the list changed meanwhile
    };
    const key = e => { if (e.key !== 'Escape' || !d?.moved) return; e.preventDefault(); e.stopImmediatePropagation(); stop(); };
    grip.addEventListener('pointerdown', e => {
      if (d || e.button || e.pointerType === 'touch' || DAW.forMenu(e) || DAW.adds(e) || e.shiftKey || !plain(e)) return; // a finger scrolls
      d = {id: e.pointerId, start: e[client], now: e[client], moved: false};
      addEventListener('pointermove', go, true); addEventListener('pointerup', drop, true); addEventListener('pointercancel', stop, true); addEventListener('blur', stop); addEventListener('keydown', key, true);
    });
    grip.addEventListener('keydown', e => {
      const by = e.altKey && !e.metaKey && !e.ctrlKey && (across ? {ArrowLeft: -1, ArrowRight: 1} : {ArrowUp: -1, ArrowDown: 1})[e.key], {target} = e;
      if (!by || e.defaultPrevented || !target.matches('button,input[readonly]')) return;
      e.preventDefault(); e.stopPropagation();
      const all = list().map(x => x[0]), to = all.indexOf(me) + by;
      if (!all[to]) return;
      const el = move(me, to) ?? target;
      el.focus({preventScroll: true}); el.scrollIntoView({block: 'nearest', inline: 'nearest'});
    });
  };
  DAW.iconText = name => ICONS[name];
  DAW.iconPath = name => new Path2D(ICONS[name]); // for a canvas
  DAW.icon = name => {
    const s = svg('svg', {class: 'icon', viewBox: '0 0 24 24', 'aria-hidden': 'true'});
    s.append(svg('path', {d: ICONS[name]}));
    return s;
  };
  for (const el of document.querySelectorAll('[data-icon]')) el.prepend(DAW.icon(el.dataset.icon));

  /* A name that is part of the surface around it until it is double-clicked, so that one click selects the track.
     Return starts and ends the editing too, and Escape puts the old name back. */
  DAW.nameField = (className, label, get, set) => {
    const el = DAW.h('input', {className, value: get(), maxLength: 40, 'aria-label': label, spellcheck: false, readOnly: true});
    el.rename = () => { el.readOnly = false; el.focus(); el.select(); };
    el.sync = () => { if (el.readOnly && el.value !== get()) el.value = get(); };
    el.addEventListener('mousedown', e => { if (el.readOnly) { e.preventDefault(); document.activeElement?.blur(); } });
    el.addEventListener('dblclick', e => { if (el.readOnly && !e.shiftKey && !e.metaKey && !e.ctrlKey) el.rename(); });
    el.addEventListener('blur', () => {
      if (el.readOnly) return;
      const name = el.value.trim();
      el.readOnly = true;
      el.setSelectionRange(0, 0);
      if (name && name !== get()) set(name);
      el.sync();
    });
    el.addEventListener('keydown', e => {
      if (e.isComposing || (e.key !== 'Enter' && (e.key !== 'Escape' || el.readOnly))) return;
      e.preventDefault(); e.stopPropagation();
      if (el.readOnly) { el.rename(); return; }
      if (e.key === 'Escape') el.value = get();
      el.blur();
    });
    return el;
  };

  /* The snowflake of a channel. Plain: it plays live. Half frosted: the DAW plays it from a background recording for now (prints.js), and it can still be
     frozen. Frosted: frozen by hand (freeze.js). While a background recording is being made, a turning circle takes the snowflake's place.
     An audio track cannot be frozen, so it has the button only for the two that come by themselves, and then it cannot be pressed. */
  DAW.viewFreeze = (button, c, project) => {
    const half = !!c.print && !c.frozen, wait = !half && !c.frozen && DAW.prints.making(c), can = !!c.frozen || project.canFreeze(c);
    button.hidden = c.type === 'audio' && !half && !wait;
    button.disabled = !can;
    button.classList.toggle('half', half);
    if (button.classList.toggle('wait', wait) !== (button.dataset.icon === 'wait')) { button.dataset.icon = wait ? 'wait' : 'ice'; button.replaceChildren(DAW.icon(button.dataset.icon)); } // only on a change, or it would never get round
    button.setAttribute('aria-pressed', !!c.frozen);
    button.setAttribute('aria-label', c.frozen ? `Unfreeze ${c.name}` : !half && !wait ? `Freeze ${c.name}` : `${can ? `Freeze ${c.name}, which` : c.name} ${half ? 'plays from a background recording now' : 'is being recorded in the background'}`);
  };
  /* Shows on a button how a strip is set: mono, stereo or split. Pressing it goes to the next of the three. */
  const MODES = {mono: 'Mono', stereo: 'Stereo', split: 'Stereo split'};
  DAW.showMode = (button, strip) => {
    const {mode} = strip;
    if (button.dataset.mode === mode) return;
    button.dataset.mode = mode;
    button.setAttribute('aria-label', `${MODES[mode]}. Press for ${MODES[strip.nextMode].toLowerCase()}.`);
    button.replaceChildren(DAW.icon(mode));
  };

  /* A small slider for zooming: each step changes the size by the same proportion. */
  DAW.slider = (label, min, max, get, set) => {
    const el = h('input', {type: 'range', min: 0, max: 1, step: .005, 'aria-label': label, oninput: () => set(min * (max / min) ** el.value)});
    el.sync = () => { el.value = Math.log(DAW.clamp(get(), min, max) / min) / Math.log(max / min); };
    el.sync();
    return el;
  };

  const SHAPE_PATHS = {
    sine: 'M2 14C8 -4 16 -4 22 14S36 32 42 14', triangle: 'M2 14L12 3L32 25L42 14', sawtooth: 'M2 25L22 3V25L42 3V25', ramp: 'M2 3V25L2 3L22 25V3L42 25',
    square: 'M2 25V3H22V25H42V3', pulse: 'M2 25V3H10V25H22V3H30V25H42',
    steps: 'M2 20H9V6H17V15H25V3H33V24H42',
    white: 'M2 14L4 5L6 21L8 9L10 24L12 3L14 17L16 6L18 25L20 11L22 20L24 4L26 23L28 8L30 18L32 3L34 24L36 10L38 20L40 7L42 14',
    pink: 'M2 16L6 11L9 14L12 6L16 9L19 4L23 13L26 11L30 21L33 18L36 24L39 17L42 19'
  };
  DAW.choice = (p, get, set) => {
    const buttons = p.options.map(([v, label]) => {
      const b = h('button', {type: 'button', role: 'radio', onclick: () => { set(v); el.sync(); }});
      if (p.draw || p.icons) {
        const s = svg('svg', {viewBox: '0 0 44 28', 'aria-hidden': 'true'});
        s.append(svg('path', {d: SHAPE_PATHS[v]}));
        b.append(s);
      }
      if (p.icons) b.setAttribute('aria-label', label); else b.append(label);
      b.value_ = v;
      return b;
    });
    const el = h('div', {className: p.draw ? 'choice shapes' : p.icons ? 'choice icons' : 'choice'},
      p.label === p.group ? null : h('span', {}, p.label),
      h('div', {role: 'radiogroup', 'aria-label': `${p.group}: ${p.label}`}, buttons));
    el.sync = () => { for (const b of buttons) b.setAttribute('aria-checked', b.value_ === get()); };
    el.sync();
    return el;
  };

  /* A pan knob for a stereo channel: one node for each side. Drag a node round the dial to
     place that side; drag the middle up or down to turn both together. */
  DAW.stereoPan = (get, set) => {
    const L = -1, spot = v => { const a = (v * 135 - 90) * Math.PI / 180; return [28 + 23 * Math.cos(a), 28 + 23 * Math.sin(a)]; };
    const span = svg('path', {class: 'val'}), pic = svg('svg', {viewBox: '0 0 56 56', 'aria-hidden': 'true'});
    pic.append(svg('path', {class: 'track', d: arc(0, 1)}), span, svg('circle', {class: 'cap', cx: 28, cy: 28, r: 15}));
    const side = v => Math.abs(v) < .005 ? 'C' : `${Math.round(Math.abs(v) * 100)}${v < 0 ? 'L' : 'R'}`;
    const say = v => Math.abs(v) < .005 ? 'center' : `${Math.round(Math.abs(v) * 100)} ${v < 0 ? 'left' : 'right'}`;
    const read = h('output'), dial = h('div', {className: 'dial both'}, pic);
    const node = (key, name) => {
      const n = h('b', {className: 'node ' + key, tabIndex: 0, role: 'slider', 'aria-label': `Channel: ${name} side position`, 'aria-valuemin': -100, 'aria-valuemax': 100}, name[0]);
      n.addEventListener('keydown', e => {
        const d = {ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1}[e.key];
        if (!d) return;
        e.preventDefault(); e.stopPropagation();
        if (e.shiftKey) turn(d * .02); else put({[key]: get()[key] + d * .02});
      });
      dial.append(n);
      return n;
    };
    const el = h('div', {className: 'knob stereo'}, dial, h('span', {}, 'Pan'), read);
    const nodes = {left: node('left', 'Left'), right: node('right', 'Right')};
    const snap = v => { v = clamp(v, -1, 1); return Math.abs(v) < .012 ? 0 : +v.toFixed(3); };
    const put = c => { for (const k in c) c[k] = snap(c[k]); set(c); el.sync(); };
    const turn = d => { const {left, right} = get(); d = clamp(d, -1 - Math.min(left, right), 1 - Math.max(left, right)); put({left: left + d, right: right + d}); };
    el.sync = () => {
      const {left, right} = get();
      span.setAttribute('d', arc((left + 1) / 2, (right + 1) / 2));
      el.classList.toggle('swapped', left > right);
      for (const k in nodes) {
        const v = get()[k], [x, y] = spot(v);
        nodes[k].style.left = x / 56 * 100 + '%'; nodes[k].style.top = y / 56 * 100 + '%';
        nodes[k].setAttribute('aria-valuenow', Math.round(v * 100)); nodes[k].setAttribute('aria-valuetext', say(v));
      }
      lettered(read, `${side(left)} ${side(right)}`);
    };
    const angle = e => { const r = dial.getBoundingClientRect(); return Math.atan2(e.clientY - r.top - r.height / 2, e.clientX - r.left - r.width / 2) * 180 / Math.PI; };
    let d = null;
    dial.addEventListener('pointerdown', e => {
      if (e.button) return;
      dial.setPointerCapture(e.pointerId);
      const hit = e.target.closest('.node'), {left, right} = get();
      const key = hit && (hit === nodes.left ? 'left' : 'right');
      d = {key, either: key && Math.abs(left - right) < .1, at: angle(e), v: key ? get()[key] : 0, y: e.clientY, x: e.clientX};
      if (hit) hit.focus({preventScroll: true});
      e.preventDefault();
    });
    dial.addEventListener('pointermove', e => {
      if (!d) return;
      const fine = e.shiftKey ? .15 : 1;
      if (!d.key) { turn((d.y - e.clientY + e.clientX - d.x) / 110 * fine); d.y = e.clientY; d.x = e.clientX; return; }
      const a = angle(e);
      let by = a - d.at;
      by = ((by + 540) % 360) - 180; // the short way round
      if (d.either) { // both nodes are in one place: the direction picks which one leaves
        if (Math.abs(by) < 4) return;
        d.key = by < 0 ? 'left' : 'right'; d.either = false; d.v = get()[d.key];
      }
      d.at = a;
      d.v += by / 135 * fine; // kept unclamped, so the node waits at an end until the pointer returns
      put({[d.key]: d.v});
    });
    for (const n of ['pointerup', 'pointercancel']) dial.addEventListener(n, () => { d = null; });
    dial.addEventListener('dblclick', e => {
      const hit = e.target.closest('.node');
      put(hit === nodes.left ? {left: L} : hit === nodes.right ? {right: 1} : {left: L, right: 1});
    });
    el.sync();
    return el;
  };
}
