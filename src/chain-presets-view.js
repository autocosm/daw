'use strict';
/* The two windows for chain presets in Mastering: one to look through them and use one, and one to save the chain as it is.
   DAW.chainPresets({mastering, host, say, use}) returns {chains, browse(), keep()}. `use(chain, goal)` loads one; `goal` is null to leave the Maximizer as it was saved. */
{
  const {h} = DAW, $ = id => document.getElementById(id);
  /* The settings of an effect in a few words, where it has no preset. */
  const told = e => {
    const p = e.params, C = DAW.effects[e.type], choice = id => C.schema.find(s => s.id === id).options.find(o => o[0] === p[id])?.[1], dB = v => `${v < 0 ? '−' : ''}${Math.abs(+v.toFixed(1))} dB`, some = n => `${n} ${n === 1 ? 'band' : 'bands'}`;
    return {
      eq: () => some(e.bands.filter(b => b.on && (!C.hasGain(b) || Math.abs(b.gain) > .01 || b.duck > 0)).length),
      gain: () => dB(p.gain), compressor: () => `${choice('flavor')}, ${+p.ratio.toFixed(1)}:1 from ${dB(p.threshold)}`, saturation: () => `${choice('kind')}, drive ${dB(p.drive)}`,
      multiband: () => some(C.has(p).length), width: () => some(p.bands), maximizer: () => `${choice('kind')}, ceiling ${dB(p.ceiling)}`
    }[e.type]?.() ?? 'Your own setting';
  };
  DAW.chainPresets = ({mastering, host, say, use}) => {
    const chains = new DAW.Chains(), box = $('chains'), list = $('chains-list'), about = $('chains-about'), note = $('chains-note'), saving = $('chain-save'), field = $('chain-name');
    const main = () => mastering.desk.chain, mine = c => chains.list.includes(c), goalText = DAW.Goal.text;
    let picked = null, sets = true, goal = DAW.Goal.DEF; // `sets`: the Maximizer is set to `goal` after loading
    const aim = DAW.goalButton(() => goal, v => { goal = v; }), asIs = h('span', {}, 'The Maximizer stays as it was saved.');
    const wants = DAW.choice({id: 'sets', label: 'Set the loudness', group: 'Set the loudness', options: [[false, 'Off'], [true, 'On']]}, () => sets, v => { sets = v; ask(); });
    const ask = () => { wants.sync(); aim.sync(); aim.hidden = !sets; asIs.hidden = sets; };
    $('chains-goal').append(wants, aim, asIs);

    // ---------- to look through them
    const loud = c => c.effects.at(-1)?.type === 'maximizer';
    function show(c) {
      picked = c;
      for (const b of list.querySelectorAll('button')) { const on = b.chain === c; b.setAttribute('aria-selected', on); b.tabIndex = on ? 0 : -1; if (on) b.scrollIntoView({block: 'nearest'}); }
      $('chains-go').disabled = !c;
      about.hidden = !c;
      if (!c) return;
      $('chains-name').textContent = c.name;
      $('chains-text').textContent = c.text ?? `${typeof c.goal === 'number' ? `Saved with the goal ${goalText(c.goal)}` : 'One of yours'}${c.at === null ? '.' : `, for a song that comes in at ${c.at.toFixed(1).replace('-', '−')} LUFS.`}`;
      $('chains-effects').replaceChildren(...c.effects.map((e, i) => h('li', {}, h('b', {}, DAW.effects[e.type].label), h('span', {}, [e.on === false && 'Off', c.does?.[i] ?? (e.preset || told(e))].filter(Boolean).join(', ')))));
      $('chains-goal').parentElement.hidden = !loud(c);
      sets = c.goal !== 'keep'; goal = typeof c.goal === 'number' ? c.goal : mastering.goal; ask();
      $('chains-own').hidden = !mine(c);
    }
    function fill(want) {
      const now = chains.match(main().effects), row = c => { const b = h('button', {type: 'button', role: 'option', onclick: () => show(c), ondblclick: () => go()}, c.name); b.chain = c; if (c === now) b.append(h('small', {}, 'Loaded')); return b; };
      const {list: own, built} = chains;
      list.replaceChildren(h('h3', {}, 'Yours'), ...own.length ? own.map(row) : [h('p', {}, 'Nothing saved yet. Save keeps the chain you have now.')], h('h3', {}, 'Ready-made'), ...built.map(row));
      show(want && chains.find(want) || now || own[0] || built[1]);
    }
    list.addEventListener('keydown', e => {
      if (e.key === 'Enter' && e.target.chain) { e.preventDefault(); show(e.target.chain); go(); return; }
      const all = [...list.querySelectorAll('button')], at = all.indexOf(document.activeElement), to = {ArrowDown: at + 1, ArrowUp: at - 1, Home: 0, End: all.length - 1}[e.key];
      if (to === undefined || e.metaKey || e.ctrlKey || e.altKey) return;
      e.preventDefault();
      if (all[to]) { show(all[to].chain); all[to].focus(); }
    });
    async function browse() {
      await chains.read();
      const n = main().effects.length;
      $('chains-lost').textContent = n ? `It replaces the ${n === 1 ? 'effect' : `${n} effects`} on the master. One Undo brings ${n === 1 ? 'it' : 'them'} back.` : '';
      note.textContent = '';
      fill(); box.showModal();
      list.querySelector('[aria-selected=true]')?.focus({preventScroll: true});
    }
    function go() { if (!picked) return; const c = picked; box.close(); use(c, loud(c) && sets ? goal : null); }
    $('chains-form').addEventListener('submit', e => { e.preventDefault(); go(); });
    $('chains-close').onclick = () => box.close();
    $('chains-delete').onclick = async () => {
      const {name} = picked;
      $('sure-title').textContent = `Are you sure you want to delete the chain ${name}?`; $('sure-lost').textContent = 'Undo does not bring it back. Songs that use it keep their effects.';
      if (await host.answer($('sure')) !== 'yes') return;
      note.textContent = await chains.remove(name) ? `Deleted ${name}.` : 'It could not be deleted.';
      fill();
    };
    $('chains-out').onclick = async () => {
      const {name} = picked;
      try { note.textContent = (await DAW.desktop.save(`${name.replace(/[^\p{L}\p{N} _-]+/gu, ' ').trim() || 'Mastering'} chain.json`, new TextEncoder().encode(chains.toFile(picked)))).text; }
      catch (e) { note.textContent = e.message; }
    };
    $('chains-file').onchange = async e => {
      const [file] = e.target.files;
      e.target.value = '';
      if (!file) return;
      const c = file.size < 1e6 ? chains.fromFile(await file.text().catch(() => '')) : null;
      if (!c) { note.textContent = `${file.name} is not a chain saved from here.`; return; }
      const {name} = c; // one with the same name stays
      for (let i = 2; chains.find(c.name); i++) c.name = `${name} ${i}`;
      const kept = await chains.save(c);
      if (!kept) { note.textContent = 'This browser window keeps no files, so the chain could not be added.'; return; }
      fill(c.name); note.textContent = `Added ${c.name}.`;
    };

    // ---------- to save the one there is
    const name = () => field.value.trim(), taken = () => chains.built.some(c => c.name.toLowerCase() === name().toLowerCase());
    function check() {
      const had = !taken() && name() ? chains.find(name()) : null, n = main().effects.length;
      $('chain-go').disabled = !name() || taken();
      $('chain-go').textContent = had ? 'Replace' : 'Save';
      $('chain-note').textContent = taken() ? 'That is the name of a ready-made chain. Choose another one.' : had ? `This replaces your chain ${had.name}.` : `Saves the ${n === 1 ? 'effect' : `${n} effects`} on the master with all settings, and the goal ${goalText(mastering.goal)}, for all your songs in this browser.${mastering.stems.some(c => c.effects.length) ? ' Effects on single stems are not part of it.' : ''}`;
    }
    async function keep() {
      if (!main().effects.length) { say('There are no effects on the master to save yet.'); return; }
      await chains.read();
      const now = chains.match(main().effects);
      field.value = !now ? `${mastering.project.name || 'My'} master`.slice(0, 60) : mine(now) ? now.name : `My ${now.name[0].toLowerCase()}${now.name.slice(1)}`;
      check(); saving.showModal(); field.select();
    }
    field.addEventListener('input', check);
    $('chain-close').onclick = () => saving.close();
    $('chain-form').addEventListener('submit', async e => {
      e.preventDefault();
      if (!name() || taken()) return;
      const called = name();
      $('chain-go').disabled = true;
      const at = await mastering.plain(() => false).catch(() => NaN);
      const kept = await chains.save({name: called, at: Number.isFinite(at) ? at : null, goal: mastering.goal, effects: main().effects.map(e => e.toJSON())});
      if (!kept) { $('chain-note').textContent = 'This browser window keeps no files, so the chain could not be saved. It stays in this project.'; $('chain-go').disabled = false; return; }
      saving.close();
      say(`Saved ${called}. It is under Yours in Presets.`);
    });
    return {chains, browse, keep};
  };
}
