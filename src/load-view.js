'use strict';
/* The load meter beside the clock, and the window it opens: what the project asks of this computer, dropouts and why they
   happened, and which tracks are the heaviest. See load.js and prints.js. */
{
  const {h} = DAW, percent = x => `${Math.round(x * 100)}%`, size = bytes => bytes < 1e9 ? `${Math.round(bytes / 1e6)} MB` : `${(bytes / 1e9).toFixed(1)} GB`;
  const FULL = .85; // of a core: more than this hardly ever plays without dropouts
  const SHOWN = 8;  // tracks listed

  /* `button` holds a bar, `box` is the window. `buffer` is 'small' or 'large'. `on` keeps the two choices. */
  DAW.loadView = ({button, box, load, prints, buffer, on}) => {
    let {transport, project} = load, mix = true; // `mix` is false in Mastering, which has a load of its own
    const bar = button.querySelector('i');
    const need = h('b'), why = h('p', {className: 'why'}), what = h('span', {}, 'This project'), limiter = h('p', {hidden: true}), list = h('ul', {className: 'costs'}), state = h('p', {}), frost = h('span', {className: 'ice half'}, DAW.icon('ice')), memory = h('p', {});
    const use = h('input', {type: 'checkbox', id: 'prints-on', checked: prints.on, onchange: () => { prints.on = use.checked; prints.full = false; on.prints(use.checked); prints.check(); draw(); }});
    const note = h('p', {}), frames = h('select', {id: 'buffer', onchange: () => { on.buffer(frames.value); told(); }}, h('option', {value: 'small'}, 'Small'), h('option', {value: 'large'}, 'Large'));
    const told = () => { note.textContent = (frames.value === 'large' ? 'Large means fewer dropouts, but keys you play sound a little late.' : 'Small answers at once when you play keys.') + (frames.value === buffer ? '' : ' Reload the DAW to use it.'); };
    frames.value = buffer; told();
    const only = h('div', {className: 'only'}, h('h3', {}, 'Heaviest tracks'), list, h('label', {className: 'tick'}, use, 'Play heavy tracks from background recordings'), state, h('label', {className: 'tick'}, 'Audio buffer', frames), note); // about the mix alone
    box.replaceChildren(
      h('h2', {id: 'load-title'}, 'Load'),
      h('p', {}, what, ' needs ', need, ' of the time one processor core has.'), why,
      only, memory, limiter);

    /* What stood in the way, in words. */
    const reason = total => {
      const lost = load.dropouts.length, late = transport.gaps;
      if (!lost && !late) return total > FULL ? 'That is too much to play without gaps in the sound.' : 'No dropouts so far.';
      const times = n => n === 1 ? 'once' : `${n} times`;
      if (late > lost) return `The sound dropped out ${times(late)}, because the disk was too slow.`;
      return `The sound dropped out ${times(lost)}, ${total > .6 ? 'because the processor was too busy.' : 'most likely because something else kept this computer busy.'}${mix && frames.value === 'small' ? ' A large audio buffer can help.' : ''}`;
    };
    const rows = new Map(); // strip -> its line, kept so that the list does not flicker
    const row = strip => {
      if (!rows.has(strip)) { const name = h('span', {className: 'name'}), i = h('i'), much = h('span', {className: 'much'}), how = h('span', {className: 'how'}); rows.set(strip, {el: h('li', {}, name, h('div', {className: 'bar'}, i), much, how), name, i, much, how}); }
      return rows.get(strip);
    };
    const draw = () => {
      const all = load.list(), total = all.reduce((sum, x) => sum + x.cost, 0);
      bar.style.width = percent(Math.min(1, total));
      button.classList.toggle('hot', total > FULL || load.recent(10) > 0);
      button.setAttribute('aria-label', `Load ${percent(total)}`);
      if (!box.matches(':popover-open')) return;
      need.textContent = percent(total);
      why.textContent = reason(total);
      const top = all.filter(x => x.state !== 'rest').sort((a, b) => b.own - a.own).slice(0, SHOWN), most = Math.max(.05, ...top.map(x => x.own));
      list.replaceChildren(...top.map(({strip, own, state, cost}) => {
        const r = row(strip);
        r.name.textContent = strip.name;
        r.i.style.width = percent(own / most);
        r.el.classList.toggle('printed', state === 'print');
        r.much.textContent = own < .01 ? '<1%' : percent(own);
        r.how.textContent = state === 'print' ? 'recorded' : prints.jobs.has(strip) ? `recording, ${percent(prints.jobs.get(strip).part)}` : '';
        return r.el;
      }));
      for (const s of rows.keys()) if (!all.some(x => x.strip === s)) rows.delete(s);
      const printed = project.channels.filter(c => c.print).length, left = prints.queue?.length ?? 0;
      const words = prints.full ? 'There is no room to store recordings, so every track plays live.' : !prints.on ? 'Every track plays live.'
        : printed || left ? `${printed} ${printed === 1 ? 'track plays' : 'tracks play'} from recordings${left ? `, ${left} to go${prints.strained ? ', waiting until you stop' : ''}` : ''}. The selected track, exports, volume and pan are always live.` : 'Not needed now. Every track plays live.';
      state.replaceChildren(...printed && prints.on && !prints.full ? [frost] : [], words); // the mark those tracks have
      let held = 0;
      for (const f of project.pool.items.values()) if (f.buffer instanceof AudioBuffer) held += f.buffer.length * f.buffer.numberOfChannels * 4;
      memory.textContent = `Sound in memory: ${size(held + DAW.Reel.held)}. Recordings on disk: ${size(prints.have ? prints.bytes : 0)}.`;
    };
    box.addEventListener('toggle', e => { button.setAttribute('aria-expanded', e.newState === 'open'); if (e.newState === 'open') { const r = button.getBoundingClientRect(); box.style.top = r.bottom + 6 + 'px'; box.style.right = Math.max(8, innerWidth - r.right - 60) + 'px'; draw(); } });
    /* Shows the load of Mastering, or with the first one again that of the mix. */
    const show = other => {
      mix = other === first; load = other; ({transport, project} = other);
      what.textContent = mix ? 'This project' : 'Mastering'; only.hidden = !mix;
      watch(); draw();
    };
    const first = load, watch = () => { const l = load; transport.onstart = () => { if (!l.recent(30)) l.forget(); }; };
    watch();
    setInterval(draw, 500);
    draw();
    return {draw, use: show, tell: text => { limiter.textContent = text; limiter.hidden = !text; }};
  };
}
