'use strict';
/* The interface: transport, importing, module panel, preset library, keyboard. */
{
  const {h, noteName, clamp} = DAW, $ = id => document.getElementById(id);
  const UI = 'daw-ui', USER = 'daw-presets', FIRST = 'daw-sources'; // FIRST: what the first version saved
  const load = k => { try { return JSON.parse(localStorage.getItem(k)) ?? {}; } catch { return {}; } };
  // a large audio buffer outlasts busy moments, a small one answers at once to keys. It cannot be changed later
  const engine = DAW.engine = new DAW.Engine(new AudioContext({latencyHint: load(UI).buffer === 'large' ? .05 : 'interactive'})), {ctx} = engine;
  const project = DAW.project = new DAW.Project(engine), auto = DAW.auto = new DAW.Automation(engine, project), transport = DAW.transport = new DAW.Transport(engine, project), rest = DAW.rest = new DAW.Rest(engine, project, transport);
  const stunts = DAW.stuntPlay = new DAW.StuntPlay(engine, project, transport);
  const gauge = DAW.load = new DAW.Load(engine, project, transport), prints = DAW.prints = new DAW.Prints(engine, project, transport, gauge);
  const ORDER = ['audio', 'midi', 'waveform', 'synth', 'additive', 'strings', 'sampler', 'drums'];
  const keep = (k, v) => { try { localStorage.setItem(k, JSON.stringify(v)); } catch { /* storage blocked */ } };
  const log = $('log');
  const say = DAW.sampler.tell = text => { log.textContent = text; if (mastering.on) $('mastering-log').textContent = text; };
  /* Mastering has a second engine, project and transport for the bounced song, and the header works on whichever is open (see mastering.js). */
  const mastering = DAW.mastering = new DAW.Mastering({project, engine, transport, load: gauge, prints});
  const live = () => mastering.on ? mastering.desk : DAW;

  // ---------- state
  const mine = load(USER), first = load(FIRST);
  const ui = {channel: '', octave: 4, velocity: 100, master: .8, pps: 40, snap: true, click: false, count: false, panel: 0, fxPanel: 0, rollPanel: 0, project: true, row: 66, rollKey: 12, bend: 2, lanes: false, view: 'sound', synth: 'graph', ...first.ui, ...load(UI), typing: false};
  delete ui.hues; // the Field's own colors, before tracks had one
  let saveTimer, ready = false;
  const save = () => {
    if (!ready) return; // never write over a project that is still being read
    clearTimeout(saveTimer);
    saveTimer = setTimeout(() => { ui.pps = timeline.pps; ui.row = timeline.row; keep(UI, ui); }, 200);
    project.save();
    files?.soon();
  };
  let warned = false, files = null; // files: the project's name, saving and opening, see project-view.js
  project.onsavefail = () => { if (!warned) say('This window can’t keep your project: it will be lost when you close it.'); warned = true; };
  /* The selected strip: a channel, or a bus picked in the Mixer. A bus has no source, notes or clips, so `channel` is null then. */
  const strip = () => project.strip(ui.channel) ?? project.channels[0] ?? project.buses[0];
  /* For a single drum it is the drum machine that has it. `oneDrum` is the drum. */
  const oneDrum = () => { const s = strip(); return s?.type === 'drum' ? s : null; };
  const channel = () => { const s = strip(); return s?.type === 'bus' ? null : s?.host ?? s; }, source = () => channel()?.source;
  const wake = () => { const {ctx} = live().engine; if (ctx.state !== 'running') ctx.resume(); };
  addEventListener('pointerdown', wake, true);
  addEventListener('keydown', wake, true);

  // ---------- timeline
  const timeline = DAW.timeline = new DAW.Timeline(project, transport, {
    select, say, selected: strip, snapping: () => ui.snap, save: () => { mixer.dirty = true; save(); },
    clip: () => { editButtons(); mixer.dirty = true; if (seen() === 'notes') drawRoll(); else if (seen() === 'sound' && channel()?.type === 'drums') drawEditor(); }, source: setSource, loop: setLoop, fold: open => { ui.project = open; save(); },
    dye: (c, e) => dyeMenu(c, e), menu: (kind, what, e) => menus[kind](what, e),
    close: c => deleteStrip(c), freeze: c => freeze(c), cold: c => cold(c), open: k => { if (!timeline.chosen.has(k.id)) timeline.choose(k.id); const c = project.find(k.id).channel; if (c.type === 'drums' && k.kind === 'notes') DAW.Play.open('drums', k); else if (k.kind === 'notes') show('notes'); else if (!cold(c)) tools.settings(k.id); },
    place, folded: () => { mixer.dirty = true; if (seen() === 'mixer') mixer.build(); if (!project.strip(ui.channel)) ui.channel = strip()?.id ?? ''; save(); }, pattern: k => DAW.Play.open('drums', k)
  });
  timeline.pps = ui.pps;
  const tools = DAW.tools = new DAW.Tools(timeline, project, transport, {say, select, save, cold: c => cold(c), keep: (tool, too) => { Object.assign(ui, {tool, too}); save(); }}, ui);
  /* An undo step, and the source left behind keeps its settings, so a wrong choice costs nothing. */
  function setSource(c, type) {
    releaseAll();
    project.edit(() => c.setSource(type));
    select(c); if (!ui.low) show('sound');
    say(`${c.name} now plays from ${DAW.types[type].label}. Undo changes it back.`);
  }
  /* A strip was dragged to another place among its kind. Tracks and the Mixer show the same order. */
  function place(s, to) { project.edit(() => engine.place(s, to)); say(`Moved ${s.name}. Undo puts it back.`); }
  function select(c) {
    if (ui.view === 'master') { ui.view = 'effects'; adding = false; if (c.id === ui.channel) render(); }
    if (c.id === ui.channel) return;
    releaseAll();
    adding = false;
    ui.channel = c.id;
    if (c.type === 'drum') c.source.now = c.pad.id;
    if (c.type === 'bus' && ui.view === 'notes' || ui.view === 'effects' && c.mix && c.effects.length === 1) ui.view = 'sound'; // a bus has no notes, and that of a Room no effects of its own
    timeline.sync(); render(); save();
  }
  function editButtons() {
    const on = tools.any, sum = timeline.chosen.size + tools.lane.chosen.size, blocks = tools.area ? 'the marquee' : sum > 1 ? `${sum} blocks` : 'block', c = project.strip(timeline.picked), notes = inRoll();
    $('split').disabled = !on;
    $('split').setAttribute('aria-label', tools.area ? 'Split at the edges of the marquee' : 'Split at the playhead');
    const many = timeline.marked.size, tracks = project.channels.filter(c => timeline.marked.has(c.id)).length;
    $('copy').disabled = notes ? !roll.picked.size : !on && !tracks;
    $('copy').setAttribute('aria-label', notes ? 'Duplicate notes' : on ? `Duplicate ${blocks}` : tracks > 1 ? `Duplicate ${tracks} tracks` : tracks ? 'Duplicate track' : 'Duplicate');
    $('paste').disabled = !board;
    $('paste').setAttribute('aria-label', board ? `Paste ${boardText()}` : 'Paste');
    $('remove').disabled = notes ? !roll.picked.size : !on && !c;
    $('remove').setAttribute('aria-label', notes ? 'Delete notes' : on ? `Delete ${blocks}` : c ? c.type === 'bus' ? 'Delete bus' : 'Delete track' : 'Delete');
    const {past, future} = live().project;
    $('undo').disabled = !past.length;
    $('redo').disabled = !future.length;
    const name = `Bus ${many} ${many === tracks ? 'tracks' : 'strips'}`;
    const pair = many === 2 && tracks === 2 && project.channels.every(c => !timeline.marked.has(c.id) || c.type === 'audio');
    $('bus-them').hidden = many < 2 || many !== tracks;
    $('consolidate').hidden = $('bus-them').hidden || pair; $('join').hidden = !pair;
    $('consolidate').textContent = `Consolidate ${many} tracks`;
    $('bus-them').textContent = name;
    $('timeline').classList.toggle('marking', !$('bus-them').hidden);
  }
  let heard = '';
  const heardNow = () => JSON.stringify([project.bpm, project.meter.list, project.channels.map(c => [c.id, c.type, c.clips, c.frozen]).sort((a, b) => a[0] < b[0] ? -1 : 1)]); // in any order they sound the same
  project.onchange = () => {
    tools.tidy();
    if ([...timeline.chosen].some(id => !project.find(id))) timeline.chooseAll([...timeline.chosen].filter(id => project.find(id)));
    if ([...timeline.marked].some(id => !project.strip(id))) timeline.pick(null);
    if (!project.strip(ui.channel)) ui.channel = strip()?.id ?? '';
    $('bpm').value = project.bpm;
    $('empty').hidden = !!project.clips.length;
    const now = heardNow();
    if (now !== heard) transport.refresh(); // an undo that only turned an EQ knob plays straight on
    heard = now;
    timeline.build(); render(); editButtons(); save(); songs.draw();
  };
  project.onthaw = c => { say(`The frozen sound of ${c.name} is no longer stored, so it plays its notes again.`); timeline.build(); render(); transport.refresh(); save(); };
  project.pool.onload = () => { project.revision++; timeline.dirty = true; transport.refresh(); };
  prints.working = () => [channel()?.id ?? ui.channel];
  prints.on = ui.prints !== false;
  prints.onchange = c => { const r = timeline.rows.get(c.id); if (r) DAW.viewFreeze(r.ice, c, project); play.sync(); };
  const loads = DAW.loadView({button: $('load'), box: $('load-box'), load: gauge, prints, buffer: ui.buffer ?? 'small', on: {prints: v => { ui.prints = v; save(); }, buffer: v => { ui.buffer = v; save(); }}});

  // ---------- transport
  const states = () => {
    const {playing, recording} = live().transport;
    $('play').classList.toggle('lit', playing);
    $('play').setAttribute('aria-label', playing ? 'Pause' : 'Play'); // the picture follows in styles.css
    $('record').classList.toggle('lit', !!recording || stunts.recording && !mastering.on);
    if (!playing) releaseNotes();
  };
  transport.onstate = states;
  /* `merged`: no notes, but the pedal and the wheels, which are in the blocks that were there now. */
  transport.onrecorded = (clip, merged) => {
    if (clip) {
      const more = Object.keys(clip.ctl ?? {}).map(k => DAW.Ctl.KINDS[k].label.toLowerCase());
      timeline.build(); timeline.choose(clip.id);
      say(`Recorded ${count(clip.notes.length, 'note')}${more.length ? ` with ${new Intl.ListFormat('en').format(more)}` : ''}`);
    } else if (!merged) say('Nothing was played, so nothing was recorded.');
  };
  /* In Play > Stunts, Record keeps the stunts that are played. It takes no notes then, and the song plays on when it goes off. */
  const record = () => {
    if (stunts.recording || play.on && play.now === 'stunts' && !transport.recording) {
      stunts.record(!stunts.recording);
      say(stunts.recording ? 'Recording. Each stunt you play becomes a block on the Stunts lane in Arrange.' : 'Record is off. Stunts are only played now.');
      return;
    }
    if (!channel()) { if (strip()) say(QUIET); return; }
    if (!transport.recording && !ui.typing) $('typing').click(); // so the computer keyboard works straight away
    if (!transport.recording && cold(channel())) return;
    transport.record(channel());
    if (transport.recording) say(`Recording on ${channel().name}${transport.counting ? ' after the count-in' : ''}. Play some notes.`);
  };
  const QUIET = 'A bus has no sound of its own to play. Select a track first.';
  // ---------- automation (see automation.js for what it does and automation-view.js for how it looks)
  const lanes = DAW.lanes = new DAW.LanesView(timeline, auto, {
    select: s => { if (s !== engine.main) select(s); }, selected: () => channel() ?? strip(), say, cold: c => cold(c), bend: () => ui.bend,
    changed: (c, inBlocks) => { if (inBlocks) { heard = heardNow(); if (seen() === 'notes') drawRoll(); } lanes.refresh(c); timeline.dirty = true; editButtons(); save(); }
  });
  const showLanes = on => { ui.lanes = on; $('lanes').setAttribute('aria-pressed', on); $('lanes').setAttribute('aria-label', on ? 'Hide automation' : 'Show automation'); lanes.toggle(on); save(); };
  $('lanes').onclick = () => showLanes(!ui.lanes);
  $('write').onclick = () => {
    auto.writing = !auto.writing;
    if (!auto.writing) { for (const take of [...auto.takes.values()]) auto.release(take); transport.finishSteering(transport.heard); }
    else if (!ui.lanes) { mainView('tracks'); showLanes(true); } // so that what is recorded can be seen
    $('write').setAttribute('aria-pressed', auto.writing);
    say(auto.writing ? 'Press Play, then turn any knob, fader or wheel to record how it moves.' : 'Knobs and faders are no longer recorded.');
  };
  auto.onlanes = c => { lanes.refresh(c); editButtons(); save(); };
  auto.onrefuse = (c, p) => { auto.news.add(c); say(`${p.text} on ${c.name} follows its automation. Record it again with Write automation on, or change its lane.`); };
  project.onsteer = c => { heard = heardNow(); lanes.refresh(c); timeline.dirty = true; if (seen() === 'notes') drawRoll(); editButtons(); save(); say(`Recorded the pedal and wheels into the blocks on ${c.name}.`); };
  addEventListener('pointerdown', () => { auto.down = live().auto.down = true; }, true);
  for (const n of ['pointerup', 'pointercancel']) addEventListener(n, () => { auto.lift(); if (mastering.on) mastering.desk.auto.lift(); });
  /* Knobs, faders and pictures follow what moves by itself, a few times a second. */
  let synced = 0;
  function follow(now) {
    if (!auto.news.size || now - synced < 60) return;
    synced = now;
    const {news} = auto;
    auto.news = new Set();
    for (const r of timeline.rows.values()) if (news.has(r.channel)) for (const k of [r.pan, r.sides, r.volume]) if (!k.hidden) k.sync();
    for (const [d, r] of timeline.drums) if (news.has(d.host)) { r.pan.sync(); r.volume.sync(); }
    if (seen() === 'mixer') mixer.follow(news);
    if (news.has(engine.main)) showMaster();
    if (open && news.has(rack().host ?? rack())) open.view.sync();
    if (seen() === 'sound' && news.has(channel()) && !channel().frozen) { if (channel().type === 'drums') drums.follow(); else for (const c of controls) c.sync(); }
    if (seen() === 'sound' && strip()?.type === 'bus') for (const c of controls) c.sync(); // the sends to it
  }
  /* Stops where it is. When it has stopped already, goes back to the beginning. */
  const halt = () => { const {transport} = live(), again = !transport.playing; transport.stop(); if (again && !mastering.on) $('scroller').scrollLeft = 0; };
  const rewind = () => { song.stop(); song.leave(); transport.pause(); halt(); };
  const playPause = () => { const {transport} = live(); if (transport.playing) transport.pause(); else transport.start(); };
  $('play').onclick = playPause;
  $('stop').onclick = halt;
  $('record').onclick = record;
  $('bpm').addEventListener('change', () => {
    const v = clamp(+$('bpm').value || project.bpm, 20, 300);
    if (v === project.bpm) { $('bpm').value = v; return; }
    const iced = project.channels.filter(c => c.frozen);
    project.edit(() => project.setBpm(v));
    if (iced.length) say(`${names(iced)} ${iced.length === 1 ? 'was' : 'were'} frozen at the old tempo, so ${iced.length === 1 ? 'it plays its' : 'they play their'} notes again.`);
  });
  const toggle = (id, key, apply) => {
    const show = () => { $(id).setAttribute('aria-pressed', ui[key]); apply?.(ui[key]); };
    $(id).onclick = () => { ui[key] = !ui[key]; show(); save(); };
    show();
  };
  toggle('click', 'click', v => { transport.click = v; });
  toggle('count', 'count', v => { transport.countIn = v; });
  toggle('snap', 'snap');
  /* Turns the loop on or off. The first time, it goes round the selected clip, or four bars from the playhead. */
  function setLoop(on) {
    if (mastering.on) { song.setLoop(on); return; }
    const l = project.loop, {meter} = project;
    if (on && !(l.end > l.start)) {
      const at = tools.span;
      l.start = at?.from ?? meter.where(transport.heard).start;
      l.end = at?.to ?? meter.timeOf(meter.barNear(l.start) + 4);
    }
    l.on = on;
    if (transport.playing) { if (on && transport.position >= l.end) transport.seek(l.start); else transport.refresh(); }
    showLoop(); save();
  }
  const showLoop = () => { $('loop-on').setAttribute('aria-pressed', live().project.loop.on); timeline.placeLoop(); };
  $('loop-on').onclick = () => setLoop(!live().project.loop.on);
  $('fit').onclick = () => timeline.fitAll();
  $('signature').onclick = () => timeline.globals.editHere($('signature'));

  // ---------- editing
  const undo = redo => { const {project} = live(); if (transport.recording) transport.pause(); if (redo ? project.redo() : project.undo()) say(redo ? 'Redone' : 'Undone'); };
  const names = list => new Intl.ListFormat('en').format(list.map(c => c.name));
  /* Whether a channel is frozen, in which case it says why its blocks cannot be changed. */
  const cold = c => { if (c?.frozen) say(`${c.name} is frozen. Unfreeze it to change its notes.`); return !!c?.frozen; };
  const split = () => { if (tools.any) tools.split(); };
  const duplicate = () => {
    if (inRoll()) roll.duplicate();
    else if (tools.any) tools.duplicate();
    else if (markedTracks().length) addCopies(markedTracks().map(c => structuredClone(project.channelJSON(c))), 'Duplicated');
  };
  /* `close` has what comes after deleted blocks move up. */
  const remove = close => { if (inRoll()) roll.remove(); else if (tools.any) tools.remove(close === true); };

  // ---------- copy, cut and paste
  /* What was copied last: {kind: 'notes', at, notes}, {kind: 'blocks', items, start, length} (see Tools.copied) or {kind: 'tracks', list}. It lasts while the window is open. */
  let board = null;
  const markedTracks = () => project.channels.filter(c => timeline.marked.has(c.id));
  const count = (n, what) => `${n} ${what}${n === 1 ? '' : 's'}`;
  const boardText = () => board.kind === 'notes' ? count(board.notes.length, 'note') : board.kind === 'blocks' ? board.items.length + board.tricks.length === 1 ? 'block' : count(board.items.length + board.tricks.length, 'block') : board.list.length === 1 ? 'track' : count(board.list.length, 'track');
  const setBoard = b => { board = b; editButtons(); };
  /* Copies the selected notes, blocks or tracks, whichever was worked with last. Returns whether there was anything. */
  function copy() {
    if (inRoll()) { const got = roll.copy(); if (got) { setBoard({kind: 'notes', ...got}); say(`Copied ${boardText()}.`); } return !!got; }
    const got = tools.copied(), list = markedTracks();
    if (got) {
      const {items, tricks} = got, one = items.every(x => x.from === items[0].from), n = items.length + tricks.length;
      setBoard({kind: 'blocks', ...got});
      say(`Copied ${n > 1 ? boardText() : items[0]?.clip.name ?? tools.named(tricks[0])}. Paste puts ${n === 1 ? 'it' : 'them'} at the playhead${!items.length ? ', on the Stunts lane' : one ? ', on the selected track' : ', on the same tracks'}.`);
      return true;
    }
    if (tools.area) { say('There is no block inside the marquee.'); return false; }
    if (list.length) copyTracks(list);
    return !!list.length;
  }
  const copyTracks = list => { setBoard({kind: 'tracks', list: list.map(c => structuredClone(project.channelJSON(c)))}); say(`Copied ${names(list)}. Paste adds ${list.length === 1 ? 'it' : 'them'} as new.`); };
  /* Notes and blocks are cut. A track is not, since deleting one is asked about first. */
  function cut() {
    if (!inRoll() && !tools.any) { if (markedTracks().length) say('Tracks can be copied, but not cut.'); return; }
    if (!inRoll() && !tools.ready()) return;
    if (copy()) remove();
  }
  /* Adds channels made from saved ones below the last of the marked ones, or below the selected one. */
  function addCopies(list, did) {
    const after = markedTracks().at(-1) ?? channel(), at = after ? project.channels.indexOf(after) + 1 : project.channels.length;
    releaseAll();
    const made = project.edit(() => list.map((x, i) => project.addCopy(x, at + i)));
    timeline.pick(made[0].id); for (const c of made.slice(1)) timeline.pickMore(c.id);
    select(made[0]);
    timeline.reveal(made[0]);
    say(`${did} ${count(made.length, 'track')}: ${names(made)}.`);
  }
  /* Pastes notes into the open block, blocks on the selected track or their own, or tracks below it. `time` is the playhead unless given. */
  function paste(time) {
    if (!board) { say('Nothing has been copied yet.'); return; }
    if (board.kind === 'tracks') { addCopies(board.list, 'Pasted'); return; }
    if (board.kind === 'notes') {
      if (channel()?.frozen) { cold(channel()); return; }
      if (seen() !== 'notes' || !roll.clip) { say('Open a block in the piano roll, then paste the notes there.'); return; }
      roll.paste(board, time);
      return;
    }
    if (!channel() && board.items.length) { say('A bus holds no blocks. Select a track first.'); return; }
    const after = tools.paste(board, channel(), time ?? transport.heard);
    if (after !== null && time === undefined && !transport.playing) transport.seek(after); // so that another paste goes after it
  }
  $('paste').onclick = () => paste();
  // a whole channel goes only after a question, from its X or from the Delete button with its header selected
  const removePicked = () => {
    const c = project.strip(timeline.picked);
    if (inRoll() || tools.any || !c) remove(); else deleteStrip(c);
  };
  async function deleteStrip(c) {
    if (c.type === 'drum') { drums.show(c.host, drums.clip); drums.remove(c.pad); return; }
    const n = c.clips?.length, alone = c.type === 'bus' ? c.drums.map(x => ({name: x.pad.name, main: x.main, strip: x.strip})) : [], lone = alone.filter(x => x.main), fed = c.feeds ?? [], sent = c.type === 'bus' ? [...c.senders, ...alone.filter(x => !x.main)] : [], on = engine.bus(c.to)?.name ?? 'the master';
    $('sure-title').textContent = `Are you sure you want to delete ${c.name}?`;
    $('sure-lost').textContent = `${c.type === 'bus' ? `Its effects go too.${fed.length ? ` ${fed.length === 1 ? `${fed[0].name} stays and plays` : `Its ${fed.length} tracks stay and play`} straight into ${on}.` : ''}${lone.length ? ` ${listed(lone)} ${lone.length === 1 ? 'plays' : 'play'} ${engine.bus(c.to) ? `into ${on}` : `in ${listed([...new Set(lone.map(x => x.strip))])}`} again.` : ''}${sent.length ? ` ${listed(sent)} no longer ${sent.length === 1 ? 'sends' : 'send'} to it.` : ''}`
      : n ? `Its ${n === 1 ? 'block' : `${n} blocks`} and effects go too.` : 'The track is empty.'} Undo can bring it back until you close the app.`;
    if (await answer($('sure')) !== 'yes' || !project.strip(c.id)) return;
    if (transport.recording) transport.pause();
    releaseAll();
    project.edit(() => engine.remove(c));
    say(`Deleted ${c.name}. Undo brings it back.`);
  }
  /* Turns the marked MIDI tracks into one. Asks first when something of theirs would be lost. */
  $('consolidate').onclick = async () => {
    const list = project.channels.filter(c => timeline.marked.has(c.id)), other = list.filter(c => c.type !== 'midi');
    if (other.length) { say(`Only MIDI tracks can be consolidated. ${names(other)} ${other.length === 1 ? 'is not one' : 'are not'}.`); return; }
    if (list.some(cold)) return;
    const moving = list.filter(c => c.lanes.length || c.clips.some(k => k.ctl?.mod)), wet = list.filter(c => c.effects.some(e => e.active)), hushed = list.filter(c => c.strip.mute), places = new Set(list.map(({mode, strip: {pan, left, right, trimL, trimR}}) => JSON.stringify(mode === 'mono' ? pan : mode === 'stereo' ? [left, right] : [left, right, trimL, trimR])));
    const lost = [
      wet.length ? `Effects on ${names(wet)} are left behind. The new track starts with its own empty effects chain.` : '',
      places.size > 1 ? 'These tracks are panned differently. The new track starts in the center.' : '',
      new Set(list.map(c => c.to)).size > 1 ? 'These tracks play into different buses. The new track plays into the master.' : '',
      new Set(list.map(c => JSON.stringify(c.sends))).size > 1 ? 'These tracks have different sends. The new track starts without any.' : '',
      moving.length ? `Automation and mod wheel moves on ${names(moving)} are left behind. Pedal and pitch bend stay in the notes.` : '',
      hushed.length && hushed.length < list.length ? `${names(hushed)} ${hushed.length === 1 ? 'is' : 'are'} muted now, but will play on the new track.` : ''
    ].filter(Boolean);
    if (lost.length) {
      $('merge-title').textContent = `Consolidate ${list.length} tracks?`;
      $('merge-lost').replaceChildren(...lost.map(t => h('p', {}, t)));
      if (await answer($('merge')) !== 'yes') return;
    }
    if (transport.recording) transport.pause();
    releaseAll();
    const made = project.edit(() => project.consolidate(list));
    timeline.pick(made[0].id);
    select(made[0]); if (!ui.low) show('sound');
    say(made.length === 1 ? `${list.length} tracks are now ${made[0].name}. Undo brings them back.` : `There were more than 16 instruments, so they are now ${made.length} tracks. Undo brings them back.`);
  };
  /* Turns two marked audio tracks into one stereo track. */
  $('join').onclick = async () => {
    const list = project.channels.filter(c => timeline.marked.has(c.id)), why = project.unlike(...list);
    if (why) { say(why); return; }
    let left = list[DAW.findSides(list.map(c => c.name))[0]?.left ?? DAW.findSides(list.map(c => c.clips[0].name))[0]?.left ?? 0];
    const lost = () => { const r = list.find(c => c !== left); $('sides-text').textContent = `The new track has one pan, volume and effects chain. It starts with the effects${left.sends.length ? ' and sends' : ''} of ${left.name}.${r.effects.some(e => e.active) ? ` Those on ${r.name} are left behind.` : ''}${list.some(c => c.lanes.length) ? ' Automation of volume and pan is left behind.' : ''}`; };
    const pick = DAW.choice({id: 'left', label: 'Left side', group: 'Join', options: list.map(c => [c, c.name])}, () => left, c => { left = c; lost(); });
    lost();
    $('sides-title').textContent = 'Join two tracks as left and right?';
    $('sides-options').replaceChildren(pick);
    $('sides-no').textContent = 'Keep them separate';
    if (await answer($('sides')) !== 'yes') return;
    const right = list.find(c => c !== left);
    say(`Joining ${left.name} and ${right.name}…`);
    try {
      const made = await project.joined(left, right), gone = [left, right].some(c => !project.channels.includes(c));
      if (gone || project.unlike(left, right)) return;
      if (transport.recording) transport.pause();
      releaseAll();
      const text = names([left, right]), c = project.edit(() => project.join(left, right, made));
      project.trim();
      timeline.pick(c.id); select(c);
      say(`${text} are now one stereo track, ${c.name}.${c.strip.split ? ' They were not equally loud, so the Mixer shows a fader for each side.' : ''} Undo brings them back.`);
    } catch (e) { say(e.message); }
  };

  // ---------- right-click menus
  /* Gives strips a color: the one asked about, and with it the others marked along with it. */
  const dyeing = c => c.type !== 'drum' && timeline.marked.has(c.id) ? engine.strips.filter(s => timeline.marked.has(s.id) && !s.fx) : [c];
  const dye = (c, color) => { project.edit(() => { for (const x of dyeing(c)) x.color = color; }); say(`${names(dyeing(c))}: ${DAW.colorName(color)}.`); };
  const colors = c => ({colors: c.color, pick: v => dye(c, v)});
  function dyeMenu(c, e) { DAW.menu(e, [colors(c)], `Color of ${c.name}`); }
  const rename = input => input.rename();
  /* What can be done to a track, the same on its header, in the Mixer and in the Field. */
  const trackItems = (c, input) => {
    const list = dyeing(c), n = list.length, some = n > 1 ? `${n} tracks` : 'track', open = view => () => { select(c); show(view); }, put = change => () => { list.forEach(x => x.setStrip(change)); timeline.sync(); mixer.dirty = true; save(); };
    return [
      {text: 'Rename', run: () => rename(input), off: !input},
      {text: `Duplicate ${some}`, key: '⌘D', run: () => addCopies(list.map(x => structuredClone(project.channelJSON(x))), 'Duplicated')},
      {text: `Copy ${some}`, key: '⌘C', run: () => copyTracks(list)},
      {text: board ? `Paste ${boardText()}` : 'Paste', key: '⌘V', off: !board || board.kind === 'notes', run: () => { select(c); paste(); }}, '-',
      colors(c), '-',
      {text: 'Mute', on: c.strip.mute, run: put({mute: !c.strip.mute})}, {text: 'Solo', on: c.strip.solo, run: put({solo: !c.strip.solo})}, '-',
      {text: 'Show sound', run: open('sound')}, c.type !== 'audio' && {text: 'Show piano roll', run: open('notes')}, {text: 'Show effects', run: open('effects')}, '-',
      c.type !== 'audio' && {text: `${c.frozen ? 'Unfreeze' : 'Freeze'} ${some}`, off: !c.frozen && !project.canFreeze(c), run: () => freeze(c)},
      c.frozen && {text: 'Accept the freeze', run: () => acceptFreeze(c)},
      {text: n > 1 ? `New bus for ${some}` : 'New bus for this track', run: () => newBus(list)}, ...sendItems(list), '-',
      n > 1 ? null : {text: 'Delete track…', run: () => deleteStrip(c)}
    ];
  };
  /* A line for each effects bus, ticked when all of `list` send to it. */
  const sendItems = list => project.buses.filter(b => b.fx && (!b.mix || list.some(s => s.sendTo(b.id))) && list.every(s => engine.canSend(s, b.id))).map(b => {
    const on = list.every(s => s.sendTo(b.id));
    return {text: `Send to ${b.name}`, on, run: () => { if (on) unsend(list, b); else { project.edit(() => list.forEach(s => project.addSend(s, b.id))); say(`${listed(list)} now ${list.length === 1 ? 'sends' : 'send'} to ${b.name}.`); } }};
  });
  const drumMenu = (d, e, input) => { select(d); drums.show(d.host, drums.clip?.id && d.host.clips.includes(drums.clip) ? drums.clip : blockOf(d.host)); drums.menu(e, d.pad, {rename: input ? () => rename(input) : null, colors: colors(d), open: v => show(v)}); };
  const menus = {
    strip: (c, e) => c.type === 'drum' ? drumMenu(c, e, timeline.drums.get(c)?.name) : DAW.menu(e, trackItems(c, timeline.rows.get(c.id)?.name), c.name),
    desk: (s, e, r) => {
      if (s === engine.main) { DAW.menu(e, [{text: 'Show effects', run: () => show('master')}, {text: 'Export the mix…', run: () => $('export-open').click()}], 'Master'); return; }
      if (s.type === 'drum') { drumMenu(s, e, r.name.rename && r.name); return; }
      if (s.type !== 'bus') { DAW.menu(e, trackItems(s, r.name), s.name); return; }
      const put = change => () => { s.setStrip(change); timeline.sync(); mixer.dirty = true; save(); };
      DAW.menu(e, [r.name && {text: 'Rename', run: () => rename(r.name)}, s.mix ? {text: `Open ${s.mix.constructor.label} in Mix`, run: () => openEffect(s, s.mix)} : {text: 'Show effects', run: () => { select(s); show('effects'); }}, '-', ...s.fx ? [] : [colors(s), '-'], {text: 'Mute', on: s.strip.mute, run: put({mute: !s.strip.mute})}, {text: 'Solo', on: s.strip.solo, run: put({solo: !s.strip.solo})}, '-', ...sendItems([s]), '-', {text: 'New bus', run: () => newBus()}, {text: 'Delete bus…', run: () => deleteStrip(s)}], s.name);
    },
    clip: (id, e) => {
      const {clip, channel: c} = project.find(id);
      select(c);
      if (!timeline.chosen.has(id)) timeline.choose(id);
      const n = timeline.chosen.size, off = project.blocks(timeline.chosen).every(x => x.channel.frozen);
      DAW.menu(e, [
        {text: 'Cut', key: '⌘X', off, run: () => { leaveRoll(); cut(); }}, {text: 'Copy', key: '⌘C', run: () => { leaveRoll(); copy(); }},
        {text: board ? `Paste ${boardText()} at the playhead` : 'Paste', key: '⌘V', off: !board || board.kind === 'notes', run: () => paste()},
        {text: 'Duplicate', key: '⌘D', off, run: () => { leaveRoll(); duplicate(); }}, '-',
        clip.kind === 'notes' && n === 1 && c.type === 'drums' && {text: 'Open in Play', run: () => DAW.Play.open('drums', clip)},
        clip.kind === 'notes' && n === 1 && {text: 'Open in the piano roll', off, run: () => show('notes')},
        ...tools.items(id), '-',
        {text: 'Delete', key: '⌫', off, run: () => { leaveRoll(); remove(); }}, {text: 'Delete and close the gap', key: '⇧⌫', off, run: () => { leaveRoll(); remove(true); }}
      ], n > 1 ? `${n} blocks` : clip.name);
    },
    stunt: (id, e) => {
      const n = timeline.chosen.size + tools.lane.chosen.size;
      DAW.menu(e, [
        {text: 'Cut', key: '⌘X', run: () => { leaveRoll(); cut(); }}, {text: 'Copy', key: '⌘C', run: () => { leaveRoll(); copy(); }},
        {text: board ? `Paste ${boardText()} at the playhead` : 'Paste', key: '⌘V', off: !board || board.kind === 'notes', run: () => paste()},
        {text: 'Duplicate', key: '⌘D', run: () => { leaveRoll(); duplicate(); }}, '-',
        n === 1 && {text: 'Open in Play', run: () => tools.lane.play(id)},
        ...tools.trickItems(), '-',
        {text: 'Delete', key: '⌫', run: () => { leaveRoll(); remove(); }}, {text: 'Delete and close the gap', key: '⇧⌫', run: () => { leaveRoll(); remove(true); }}
      ], n > 1 ? `${n} blocks` : project.stunts.say(project.stunts.get(id)));
    },
    stunts: (t, e) => DAW.menu(e, [
      {text: board?.kind === 'blocks' ? `Paste ${boardText()} here` : 'Paste', off: board?.kind !== 'blocks', run: () => paste(t)},
      {text: 'Select all stunts', run: () => tools.select([], project.stunts.list.map(k => k.id))}, '-',
      ...DAW.Stunts.ORDER.map(kind => ({text: `Add ${DAW.Stunts.KINDS[kind].label}`, run: () => tools.lane.add(kind, t)}))
    ], 'Stunts'),
    area: (c, e) => DAW.menu(e, [
      {text: 'Cut', key: '⌘X', run: () => { leaveRoll(); cut(); }}, {text: 'Copy', key: '⌘C', run: () => { leaveRoll(); copy(); }}, {text: 'Duplicate', key: '⌘D', run: () => { leaveRoll(); duplicate(); }}, '-',
      ...tools.areaItems(), '-',
      {text: 'Delete', key: '⌫', run: () => { leaveRoll(); remove(); }}, {text: 'Delete and close the gap', key: '⇧⌫', run: () => { leaveRoll(); remove(true); }}
    ], 'Marquee'),
    lane: (c, e) => {
      const at = timeline.snap(timeline.timeAt(e.clientX), e), {bar, beat} = project.meter.where(at + 1e-6), here = `bar ${bar + 1}${beat ? `, beat ${beat + 1}` : ''}`;
      select(c);
      DAW.menu(e, [
        {text: board?.kind === 'blocks' ? `Paste ${boardText()} at ${here}` : board ? `Paste ${boardText()}` : 'Paste', off: !board || board.kind === 'notes', run: () => paste(board.kind === 'blocks' ? at : undefined)},
        {text: 'Paste at the playhead', key: '⌘V', off: board?.kind !== 'blocks', run: () => paste()}, '-',
        {text: 'Select all on this track', off: !c.clips.length, run: () => timeline.chooseAll(c.clips.map(k => k.id))},
        {text: `Move the playhead to ${here}`, run: () => transport.seek(at)},
        {text: 'Loop', key: '⌘L', on: project.loop.on, run: () => setLoop(!project.loop.on)}, '-',
        {text: 'Add a track', run: () => $('add').click()}, {text: 'Import files…', run: () => $('import').click()}
      ], c.name);
    },
    notes: (e, {x, y, t}) => {
      const some = !roll.picked.size, {clip} = roll, at = clip.start + t - clip.offset;
      DAW.menu(e, [
        {text: 'Cut', key: '⌘X', off: some, run: () => { roll.active = true; cut(); }}, {text: 'Copy', key: '⌘C', off: some, run: () => { roll.active = true; copy(); }},
        {text: board?.kind === 'notes' ? `Paste ${boardText()} at the playhead` : 'Paste', key: '⌘V', off: board?.kind !== 'notes', run: () => paste()},
        board?.kind === 'notes' && {text: 'Paste here', run: () => paste(clip.start + Math.max(0, roll.snap(t) - clip.offset))},
        {text: 'Duplicate', key: '⌘D', off: some, run: () => roll.duplicate()}, '-',
        {text: 'Select all', key: '⌘A', run: () => roll.selectAll()}, {text: 'Move the playhead here', run: () => transport.seek(Math.max(0, at))}, '-',
        {text: 'Delete', key: '⌫', off: some, run: () => roll.remove()}
      ], 'Notes');
    }
  };
  /* A command from a block's menu is about the block, even if the piano roll was used last. */
  const leaveRoll = () => { roll.active = false; };

  // ---------- freezing
  const icing = new Map(); // channels being frozen -> {stop}
  const frosty = () => { for (const r of timeline.rows.values()) r.ice.classList.toggle('busy', icing.has(r.channel)); };
  /* Freezes a channel, or unfreezes it. If it is one of several marked, all of them follow. Pressed again while it works, it stops. */
  async function freeze(c) {
    if (icing.size) { for (const x of icing.values()) x.stop = true; icing.clear(); frosty(); say('Stopped freezing.'); return; }
    const group = timeline.marked.has(c.id) ? project.channels.filter(x => timeline.marked.has(x.id)) : [c];
    if (c.frozen) {
      const list = group.filter(x => x.frozen);
      project.edit(() => list.forEach(x => project.unfreeze(x)));
      project.trim();
      say(`${names(list)} ${list.length === 1 ? 'plays its' : 'play their'} notes again.`);
      return;
    }
    const list = group.filter(x => project.canFreeze(x)), done = new Map(), run = {stop: false}, problems = [];
    if (transport.recording) transport.pause();
    for (const x of list) icing.set(x, run);
    frosty();
    for (const [i, x] of list.entries()) {
      try {
        const clips = await project.record(x, {stopped: () => run.stop, progress: p => { if (!run.stop) say(`Freezing ${x.name}${list.length > 1 ? ` (${i + 1} of ${list.length})` : ''}: ${Math.round(p * 100)}%`); }});
        if (clips) done.set(x, clips);
      } catch (e) { if (!run.stop) problems.push(e.message); }
      if (run.stop) return;
    }
    icing.clear(); frosty();
    for (const x of done.keys()) if (!project.channels.includes(x) || x.frozen) done.delete(x);
    if (done.size) {
      releaseAll();
      project.edit(() => done.forEach((clips, x) => project.freeze(x, clips)));
      const mb = [...done.keys()].reduce((n, x) => n + project.weight(x), 0);
      say(`${names([...done.keys()])} ${done.size === 1 ? 'is' : 'are'} frozen, using ${mb < 10 ? mb.toFixed(1) : Math.round(mb)} MB. Press the snowflake again to go back to the notes. ${problems.join(' ')}`);
    } else say(problems.join(' '));
  }
  /* Moves a drum of a drum machine to a track of its own, as notes or as audio. */
  async function splitDrum(p, audio) {
    const c = drums.channel, hits = c.clips.some(k => k.notes?.some(n => n.note === p.note)), group = p.group && c.source.pads.filter(x => x !== p && x.group === p.group);
    if (icing.size) { say('Wait until the recording under way is done.'); return; }
    if (audio && !hits) { say(`${p.name} has no hits yet, so there is nothing to record.`); return; }
    if (transport.recording) transport.pause();
    let clips = null;
    if (audio) {
      const run = {stop: false};
      icing.set(c, run); frosty();
      try { clips = await project.record(c, {pad: p, stopped: () => run.stop, progress: x => { if (!run.stop) say(`Recording ${p.name}: ${Math.round(x * 100)}%`); }}); }
      catch (e) { if (!run.stop) say(e.message); }
      if (run.stop) return;
      icing.clear(); frosty();
      if (!clips?.length || !c.source.pads?.includes(p) || !project.channels.includes(c)) return;
    }
    releaseAll();
    const t = project.edit(() => project.splitDrum(c, p, clips));
    select(t);
    say(`${t.name} is now ${audio ? 'an audio' : 'a MIDI'} track of its own.${!audio && group?.length ? ` It and ${listed(group)} no longer cut each other off.` : ''} Undo puts it back into ${c.name}.`);
  }
  async function acceptFreeze(c) {
    $('keep-title').textContent = `Accept the freeze on ${c.name}?`;
    if (await answer($('keep')) !== 'yes' || !c.frozen) return;
    if (transport.recording) transport.pause();
    const made = project.edit(() => project.accept(c));
    if (!project.channels.includes(c)) select(made[0]);
    say(made.length > 1 ? `${listed(made)} are now audio tracks. Undo brings the notes back.` : `${made[0].name} is now an audio track. Undo brings its notes back.`);
  }
  /* What a frozen channel shows in place of its sound settings and its notes. */
  function coldCard(c) {
    const mb = project.weight(c);
    return h('div', {className: 'frozen-card'}, h('p', {}, h('b', {}, 'Frozen. '), `A recording plays in place of the notes, so the instruments rest. It uses ${mb < 10 ? mb.toFixed(1) : Math.round(mb)} MB of memory.`),
      h('dl', {}, h('dt', {}, 'Unfreeze'), h('dd', {}, 'Go back to the notes, to edit them or change the instrument.'), h('dt', {}, 'Accept'), h('dd', {}, 'Keep the recording as audio blocks that you can cut and move. The notes leave the track.')),
      h('p', {}, 'Effects, pan and volume work as usual, frozen or not.'),
      h('div', {className: 'row'}, h('button', {type: 'button', className: 'main', onclick: () => freeze(c)}, 'Unfreeze'), h('button', {type: 'button', onclick: () => acceptFreeze(c)}, 'Accept the freeze')));
  }
  /* Makes a bus for the marked strips, or an empty one. */
  function newBus(list = []) {
    const many = list.length, b = project.edit(() => project.addBus(list));
    timeline.pick(null);
    select(b); if (!ui.low) { showMixer(true); mixer.reveal(b); }
    say(many ? `${new Intl.ListFormat('en').format(list.map(s => s.name))} now ${many === 1 ? 'plays' : 'play'} into ${b.name}.` : `Added ${b.name}. Choose it as the output of any track.`);
  }
  /* A name for a bus that no other has: "Snare", "Snare 2". */
  const freeBus = name => { let n = name; for (let i = 2; project.buses.some(b => b.name === n); i++) n = `${name.slice(0, 36)} ${i}`; return n; };
  const listed = list => new Intl.ListFormat('en').format(list.map(s => s.name));
  /* Makes an effects bus, and sends the strips in `list` to it. */
  function newEffects(type, list = []) {
    const b = project.edit(() => project.addEffectsBus(type, list));
    if (!list.length) { timeline.pick(null); select(b); }
    if (!ui.low) { showMixer(true); mixer.reveal(b); }
    say(list.length ? `${listed(list)} now ${list.length === 1 ? 'sends' : 'send'} to ${b.name}.` : `Added ${b.name}. Use “+ Send” on any strip to send some of its sound here.`);
  }
  const severalMarked = () => { const list = [...engine.strips, ...engine.drums].filter(s => timeline.marked.has(s.id)); return list.length > 1 ? list : []; };
  /* Sends a strip to a bus, or to 'new ' and an effect. When it is marked along with others, they all go. */
  function sendTo(s, to) {
    const many = severalMarked(), list = many.includes(s) ? many : [s];
    if (to.startsWith('new ')) { newEffects(to.slice(4), list); return; }
    const b = engine.bus(to), able = list.filter(x => engine.canSend(x, to));
    project.edit(() => { for (const x of able) project.addSend(x, to); });
    mixer.reveal(b);
    say(`${listed(able)} now ${able.length === 1 ? 'sends' : 'send'} to ${b.name}.`);
  }
  function unsend(list, b) {
    project.edit(() => { for (const s of list) s.setSends(s.sends.filter(x => x.to !== b.id)); });
    say(`${listed(list)} no longer ${list.length === 1 ? 'sends' : 'send'} to ${b.name}. Undo brings ${list.length === 1 ? 'it' : 'them'} back.`);
  }
  const effectsMenu = e => DAW.menu(e, DAW.Mixer.adding.map(E => ({text: E.label, run: () => newEffects(E.type, severalMarked())})), 'New effects bus');
  const sendMenu = (s, x, e) => DAW.menu(e, [
    {text: x.bus.mix ? `Open ${x.bus.name} in Mix` : `Show the effects of ${x.bus.name}`, run: () => openEffect(x.bus, x.bus.effects[0])}, '-',
    {text: 'Before the fader', on: x.pre, run: () => project.edit(() => x.set({pre: !x.pre}))}, '-',
    {text: 'Delete send', run: () => unsend([s], x.bus)}], `Send to ${x.bus.name}`);
  const busMarked = () => { const list = [...engine.strips, ...engine.drums].filter(s => timeline.marked.has(s.id)); newBus(list.length > 1 ? list : []); };
  $('bus-them').onclick = busMarked;
  /* Shows a dialog and resolves the value of the button pressed, '' when closed with Escape. */
  const answer = d => new Promise(done => {
    d.returnValue = '';
    d.addEventListener('close', () => done(d.returnValue), {once: true});
    d.showModal();
  });
  $('undo').onclick = () => undo(false); $('redo').onclick = () => undo(true);
  $('split').onclick = split; $('copy').onclick = duplicate; $('remove').onclick = removePicked;
  /* M and S beside it turn off every mute, or every solo, on tracks and buses. Undo brings them back. */
  for (const [id, key] of [['no-mute', 'mute'], ['no-solo', 'solo']]) $(id).onclick = () => {
    const list = [...engine.strips, ...engine.drums].filter(s => s.strip[key]);
    project.mark(null, null, key);
    list.forEach(s => s.setStrip({[key]: false}));
    project.changed();
    say(`${list.length === 1 ? list[0].name : `${list.length} ${list.every(s => s.type !== 'bus') ? 'tracks' : 'strips'}`} no longer ${key === 'mute' ? 'muted' : 'soloed'}. Undo brings ${list.length === 1 ? 'it' : 'them'} back.`);
  };
  $('add').onclick = () => { const c = project.edit(() => project.addChannel('synth')); select(c); $('scroller').scrollTop = 1e6; };
  /* After the open project changed for another one. */
  const settle = () => { showLoop(); ui.channel = strip()?.id ?? ''; timeline.sync(); render(); save(); };
  project.onswap = () => { song.stop(); if (project.volume !== null) setMaster(project.volume); showLoop(); };
  project.onlevel = () => setMaster(project.volume);
  const song = DAW.masteringView({
    project, mastering, say, answer, snapping: () => ui.snap, remember: v => { if (v) { ui.masterOut = {...v}; save(); } return ui.masterOut; }, cancel: () => releaseAll(),
    buttons: () => { states(); editButtons(); showMaster(); $('loop-on').setAttribute('aria-pressed', live().project.loop.on); files.draw(); },
    went(on) {
      ui.mastering = on ? project.id : '';
      loads.use(on ? mastering.desk.load : gauge);
      states(); editButtons(); showMaster(); showLoop(); files.draw(); save();
      if (!on) { timeline.dirty = roll.dirty = mixer.dirty = true; open?.view.sync(); }
    }
  });
  mastering.onkeep = () => save();
  files = DAW.projectView({project, mastering: song, say, answer, rewind, ui, save: () => save(), kinds: ORDER, songs: () => songs,
    create: ({name, bpm, beats, unit, tracks}) => {
      rewind();
      project.edit(() => { project.fresh(name); project.bpm = bpm; project.meter.load([{bar: 0, beats, unit}]); for (const t of tracks) project.addChannel(t.type, t.name); });
      settle();
    },
    opened: () => { settle(); timeline.fit(); $('scroller').scrollTop = 0; }});

  /* Asks where the parts of MIDI files should go. Resolves {one, chain}, or null to leave them out.
     `one` puts them all on one track; `chain` starts each file after the one before. */
  async function askParts(parts, files, target) {
    if (parts < 2 || (target && files < 2)) return {one: !!target, chain: false};
    const now = {one: true, chain: false, ...ui.parts};
    const pick = (id, label, options) => DAW.choice({id, label, group: 'Import', options}, () => now[id], v => { now[id] = v; draw(); });
    const where = pick('one', 'Put them on', [[true, 'One track'], [false, 'A track for each part']]);
    const order = pick('chain', 'Files start', [[false, 'Together'], [true, 'One after another']]);
    const draw = () => { where.sync(); order.sync(); order.hidden = files < 2 || !(target || now.one); };
    $('parts-title').textContent = files === 1 ? `Import ${parts} MIDI parts` : `Import ${files} MIDI files`;
    $('parts-options').replaceChildren(...target ? [] : [where], order);
    draw();
    if (await answer($('parts')) !== 'yes') return null;
    ui.parts = target ? {...ui.parts, chain: now.chain} : {...now};
    return {one: !!target || now.one, chain: now.chain};
  }
  /* The instruments and notes of one part of a MIDI file, ready for project.pour. Notes go to clip `k`. */
  /* Until when a note of a part is held, by its key or by the pedal. */
  const heldTo = (part, n) => DAW.Ctl.held(part.ctl, n.t + n.d, n.t + n.d + 8);
  /* With `alone`, the block is this part's own and can hold its pedal and wheel. Several parts in one block each keep their pedal as longer notes. */
  const voicesOf = (part, k, alone) => part.voices.map(({program, level}, i) => {
    const {id, ...voice} = DAW.types.midi.part(program, {params: {level: Math.min(1.5, .8 * level)}});
    return {...voice, name: part.name.slice(0, 40), notes: part.notes.filter(n => n.v === i).map(({v, ...n}) => ({...n, ...!alone && part.ctl && {d: heldTo(part, n) - n.t}, k}))};
  });

  /* Adds files to the timeline at `time`. `row` is the channel they were dropped on, if any.
     With `target`, a MIDI channel, every part of every MIDI file goes on that one. */
  async function importFiles(files, time, row, target) {
    files = [...files];
    if (!files.length) return;
    const problems = [], ready = [];
    let done = 0;
    for (const f of files) {
      say(`Reading ${f.name} (${++done} of ${files.length})…`);
      try {
        const bytes = await f.arrayBuffer();
        if (/\.midi?$/i.test(f.name)) ready.push({name: f.name.replace(/\.\w+$/, ''), midi: DAW.readMidiFile(bytes)});
        else { const {item, stored} = await project.pool.add(bytes, f.name); ready.push({name: f.name, item}); if (!stored) problems.push(`There was no room to keep ${f.name}, so it will be missing next time.`); }
      } catch (e) { problems.push(/\.midi?$/i.test(f.name) ? `${f.name}: ${e.message}` : e.message); }
    }
    const midis = ready.filter(r => r.midi), to = midis.length ? await askParts(midis.reduce((n, r) => n + r.midi.parts.length, 0), midis.length, target) : null;
    // files whose names say they are two sides of one recording
    const sounds = ready.filter(r => r.item), pairs = DAW.findSides(sounds.map(r => r.name)).map(p => ({...p, left: sounds[p.left], right: sounds[p.right]}));
    if (pairs.length) {
      const one = pairs.length === 1;
      $('sides-title').textContent = one ? 'Left and right of one recording?' : `${pairs.length} pairs of left and right files?`;
      $('sides-text').textContent = one ? `${pairs[0].left.name} and ${pairs[0].right.name} can share one stereo track, with one pan and one volume.` : `Each pair can share one stereo track, with one pan and one volume: ${new Intl.ListFormat('en').format(pairs.map(p => p.name.replace(/\.\w+$/, '')))}.`;
      $('sides-options').replaceChildren();
      $('sides-no').textContent = 'Separate tracks';
      if (await answer($('sides')) === 'yes') for (const p of pairs) {
        try { ready.splice(ready.indexOf(p.left), 1, {name: p.name, item: await project.pool.pair(p.left.item.id, p.right.item.id, p.name)}); ready.splice(ready.indexOf(p.right), 1); } catch (e) { problems.push(e.message); }
      }
    }
    if (midis.length && !to) { for (const r of midis) ready.splice(ready.indexOf(r), 1); if (!ready.length) { say('Nothing was imported.'); return; } }
    let spilled = 0;
    if (ready.length) project.edit(() => {
      const used = new Set(), chosen = c => { if (used.size === 1) ui.channel = c.id; }; // end up on the first one
      const place = (type, name) => { // the row aimed at, then an empty channel of the same kind, then a new one
        const free = c => c && !used.has(c) && !c.clips.length && (c.type === type || c === row);
        let c = row && !row.frozen && !used.has(row) && (row.type === type || free(row)) ? row : free(channel()) ? channel() : project.channels.find(free);
        if (!c) c = project.addChannel(type, name);
        else { if (c.type !== type) c.setSource(type); if (/^Channel \d+$/.test(c.name)) c.name = name; }
        used.add(c);
        return c;
      };
      // how long a clip at `from` must be to hold every note of these parts and end on a bar line
      const bars = (parts, from = time) => project.meter.barAfter(from + Math.max(...parts.flatMap(p => p.notes.map(n => heldTo(p, n))))) - from;
      if (!project.clips.length) { const m = ready.find(r => r.midi); if (m) { project.bpm = clamp(m.midi.bpm, 20, 300); project.meter.load(m.midi.meter); } }
      for (const r of ready) {
        if (r.item) {
          const c = place('audio', r.name.replace(/\.\w+$/, '').slice(0, 40));
          if (r.item.id.includes('+') && !c.clips.length) c.setStrip({stereo: true, left: -1, right: 1});
          c.clips.push({id: DAW.uid(), kind: 'audio', name: r.name, fileId: r.item.id, start: time, offset: 0, length: r.item.buffer.duration});
          if (!c.sources.audio.buffer) c.sources.audio.setBuffer(r.item.buffer, r.name, r.item.id);
          chosen(c);
        } else if (!to.one) for (const p of r.midi.parts) {
          const c = place('midi', p.name.slice(0, 40)), room = 1 - Math.abs(p.pan), fresh = !c.clips.length;
          let voices = voicesOf(p, 0, true), on = c;
          while ((voices = project.pour(on, voices, [{name: p.name, start: time, length: bars([p]), ...p.ctl && {ctl: p.ctl}}], on !== c || fresh)).length) on = project.addChannel('midi', p.name.slice(0, 40));
          if (fresh && p.pan) c.setStrip(c.strip.stereo ? {left: p.pan - room, right: p.pan + room} : {pan: p.pan});
          chosen(c);
        }
      }
      if (to?.one) {
        const clips = [], name = midis.length === 1 ? midis[0].name : `${midis.length} MIDI files`;
        let voices = [], at = time;
        const steered = parts => parts.length === 1 && parts[0].ctl && {ctl: parts[0].ctl};
        midis.forEach((r, i) => {
          voices.push(...r.midi.parts.flatMap(p => voicesOf(p, to.chain ? i : 0, r.midi.parts.length === 1 && (to.chain || midis.length === 1))));
          if (to.chain) { clips.push({name: r.name, start: at, length: bars(r.midi.parts, at), ...steered(r.midi.parts)}); at += clips.at(-1).length; }
        });
        if (!to.chain) clips.push({name, start: time, length: Math.max(...midis.map(r => bars(r.midi.parts))), ...midis.length === 1 && steered(midis[0].midi.parts)});
        let c = target && project.channel(target.id) || place('midi', name.slice(0, 40));
        chosen(c);
        while ((voices = project.pour(c, voices, clips, !c.clips.length)).length) { c = project.addChannel('midi', name.slice(0, 40)); spilled++; }
      }
    });
    project.trim();
    if (spilled) problems.push(`That is more than 16 instruments, so ${spilled === 1 ? 'the rest are on another track' : `the rest are on ${spilled} more tracks`}.`);
    say(problems.join(' ') || (ready.length === 1 ? `Added ${ready[0].name}` : `Added ${ready.length} files`));
    if (project.end * timeline.pps > timeline.view) timeline.fit();
  }
  $('import').addEventListener('change', e => { const f = [...e.target.files]; e.target.value = ''; importFiles(f, transport.heard); });
  $('timeline').addEventListener('dragover', () => $('timeline').classList.add('over'));
  $('timeline').addEventListener('dragleave', e => { if (!$('timeline').contains(e.relatedTarget)) $('timeline').classList.remove('over'); });
  $('timeline').addEventListener('drop', e => {
    e.preventDefault();
    $('timeline').classList.remove('over');
    const onLane = e.target.closest?.('.lane');
    importFiles(e.dataTransfer.files, onLane && project.clips.length ? timeline.snap(timeline.timeAt(e.clientX), e) : 0, timeline.rowAt(e.clientY));
  });

  // ---------- export
  const exportMix = DAW.exporter({project, transport, volume: () => ui.master, name: () => project.name === DAW.Project.UNNAMED ? 'Mix' : project.name,
    remember: v => { if (v) { ui.export = {...v}; save(); } return ui.export; }});
  $('export-open').onclick = () => { if (mastering.on) song.export(); else exportMix(); };

  // ---------- music from Claude
  /* Its choices are kept with the rest of the interface's. */
  const songs = DAW.songView({project, transport, say, answer, leave: () => files.leave(), set: ui.songs ??= {}, save: () => save(),
    chosen: () => { const list = engine.strips.filter(s => timeline.marked.has(s.id)); return list.length ? list : strip() ? [channel() ?? strip()] : []; },
    master: {get: () => ui.master > 0 ? Math.max(-60, 20 * Math.log10(ui.master)) : -60, set: v => setMaster(v <= -60 ? 0 : 10 ** (v / 20))},
    added: (made, quiet, fresh) => {
      if (fresh) showLoop();
      if (quiet) return;
      select(made[0]);
      timeline.fit();
      timeline.reveal(made.at(-1)); timeline.reveal(made[0]);
    }});

  DAW.accountView();

  $('example').onclick = () => files.open();

  // ---------- modules
  const arrows = (e, list) => {
    const d = {ArrowRight: 1, ArrowDown: 1, ArrowLeft: -1, ArrowUp: -1}[e.key];
    if (!d) return;
    e.preventDefault();
    const b = list[(list.indexOf(document.activeElement) + d + list.length) % list.length];
    b.focus(); b.click();
  };
  const VIEWS = {sound: 'Sound', notes: 'Piano roll', effects: 'Effects', master: 'Master effects', play: 'Play'};
  /* The tabs read like the way of the sound: where it comes from, its notes, then a tab for each effect in order, and + for one more. The
     effects are drawn anew by drawTabs. Play has a tab only while a module of Play or Mix is open, and the master has nothing before its effects. */
  let adding = false; // the + tab is open
  const tab = (id, label, panel, onclick) => h('button', {type: 'button', role: 'tab', id, 'aria-controls': panel, onclick}, label);
  const tabs = {sound: tab('tab-sound', VIEWS.sound, 'panel', () => show('sound')), notes: tab('tab-notes', VIEWS.notes, 'roll', () => show('notes')), play: tab('tab-play', VIEWS.play, 'play-panel', () => show('play'))};
  const fxTabs = h('div', {id: 'fx-tabs', role: 'presentation'});
  const allTabs = h('button', {type: 'button', id: 'all-tabs', 'aria-haspopup': 'menu', onclick: e => {
    const c = rack(), names = effectNames(c);
    DAW.menu(e, c.effects.map((x, i) => ({text: `${i + 1}. ${names[i]}${x.on ? '' : ' (off)'}`, on: !adding && onEffects() && x === current(c), run: () => openTab(c, x)})), 'All effects');
  }});
  const addTab = tab('tab-add', '', 'effects', () => show(ui.view === 'master' ? 'master' : 'effects', true));
  addTab.setAttribute('aria-label', 'Add an effect'); addTab.append(DAW.icon('add'));
  $('modules').append(h('span', {id: 'of-master', hidden: true}, 'Master'), tabs.sound, tabs.notes, fxTabs, allTabs, addTab, tabs.play);
  $('modules').addEventListener('keydown', e => { if (!e.altKey && !e.metaKey && !e.ctrlKey && e.target.role === 'tab') arrows(e, [...$('modules').querySelectorAll('[role=tab]')].filter(b => b.offsetWidth)); });
  fxTabs.addEventListener('wheel', e => { if (!e.deltaX && !e.shiftKey && tight()) { e.preventDefault(); fxTabs.scrollLeft += e.deltaY; } }, {passive: false});
  fxTabs.addEventListener('scroll', () => fade(), {passive: true});
  new ResizeObserver(() => { edges(); reveal(); }).observe($('modules'));
  const tight = () => fxTabs.scrollWidth > fxTabs.clientWidth + 1;
  /* A chain too long for the window scrolls sideways. It fades at an end where there is more, and a button lists all of it. */
  function edges() {
    const n = fxTabs.children.length, at = fxTabs.scrollLeft;
    allTabs.hidden = true; // without the button there may be room for all
    allTabs.hidden = !tight();
    fxTabs.scrollLeft = at;
    allTabs.textContent = `All ${n}`; allTabs.setAttribute('aria-label', `All ${n} effects`);
    fade();
  }
  function fade() { const {scrollLeft: at, clientWidth: w, scrollWidth: all} = fxTabs; fxTabs.classList.toggle('before', at > 2); fxTabs.classList.toggle('after', at + w < all - 2); }
  /* Brings the open tab into view, clear of the faded ends. */
  function reveal() {
    const el = fxTabs.querySelector('.now');
    if (!el || !tight()) return;
    const a = el.offsetLeft - fxTabs.offsetLeft, b = a + el.offsetWidth, {scrollLeft: at, clientWidth: w} = fxTabs;
    if (a - 30 < at) fxTabs.scrollLeft = a - 30; else if (b + 30 > at + w) fxTabs.scrollLeft = b + 30 - w;
    fade();
  }
  function show(view, add = false) { adding = add; ui.view = view; ui.console = false; if (ui.low) showLower(true); else { render(); save(); } }
  /* Shows an effect of a strip, or of the master. */
  function openEffect(s, e) { if (e?.constructor.mix) { if (s.fx) select(s); DAW.Mix.open(e.constructor.mix, e); return; } if (e) chosen.set(s.id, e.id); adding = false; if (s !== engine.main) select(s); show(s === engine.main ? 'master' : 'effects'); }

  // ---------- the lower panel: the Rack, which is the sound and the effects of a track, or the Mixer
  /* What it shows: 'mixer', one of VIEWS, or '' while it is hidden. */
  const seen = () => ui.low ? '' : ui.console ? 'mixer' : ui.view;
  /* Hides everything below the blocks, or shows it again. Only what asks to see something down there shows it by itself: opening an effect or the piano roll, or the Mixer's key. */
  function showLower(on) { ui.low = !on; render(); save(); if (on && ui.console) mixer.reveal(strip()); dispatchEvent(new Event('resize')); } // the piano and the pictures had no size
  $('lower').onclick = () => showLower(!!ui.low);
  const mixer = DAW.mixer = new DAW.Mixer($('mixer'), project, {
    select: s => select(s), selected: strip, marked: () => timeline.marked,
    mark: (s, range) => { if (range === undefined) timeline.pick(s.id); else timeline.pickMore(s.id, range); mixer.dirty = true; },
    open: openEffect, add: (s, type) => { let e; project.edit(() => { e = s.addEffect(type); }); openEffect(s, e); }, move: (s, from, to) => moveEffect(s, from, to), effectMenu: (e, s, x) => effectMenu(e, s, x),
    changed: () => { moved = true; save(); }, lamps: () => { lamps(); save(); }, touch: () => host.touch(),
    bus: list => list ? newBus(list) : busMarked(), effects: effectsMenu, send: sendTo, sendMenu, unsend: (s, x) => unsend([s], x.bus), close: b => deleteStrip(b), menu: (s, e, r) => menus.desk(s, e, r), fold: c => timeline.fold(c), place,
    master: {get: () => engine.main.strip.volume, set: v => { setMaster(v <= -60 ? 0 : 10 ** (v / 20)); save(); }}
  });
  function showMixer(on) { if (on === !!ui.console && !ui.low) return; if (on !== !!ui.console && ui.view === 'master') ui.view = 'effects'; ui.console = on; if (ui.low) { showLower(true); return; } render(); if (on) mixer.reveal(strip()); save(); }
  $('view-rack').onclick = () => showMixer(false); $('view-mixer').onclick = () => showMixer(true);

  // ---------- Play, in place of the blocks: a tab for each module, see play-view.js
  let below = ''; // what the bottom frame showed before a module's own panel came
  /* The view whose modules are on show, Play or Mix, and what it does when one of them comes: its panel goes into the bottom frame. `key` is where its name is kept. */
  const front = () => DAW.mix?.on ? DAW.mix : play;
  const panelOf = (view, key) => (m, fresh) => {
    if (m) { ui[key] = m.id; if (fresh) { if (ui.view !== 'play') below = ui.view; ui.view = 'play'; ui.console = false; } }
    else { if (view().on) ui[key] = view().now; if (ui.view === 'play') ui.view = below in VIEWS && below !== 'play' && below !== 'master' ? below : 'sound'; }
    render(); save();
  };
  const play = DAW.play = new DAW.PlayView($('play-view'), $('play-panel'), {
    project, transport, engine, timeline, say, save, select: s => select(s), selected: strip, edit: fn => project.edit(fn), place,
    changed: () => { timeline.sync(); mixer.dirty = true; play.look(); save(); }, menu: (s, e, r) => menus.desk(s, e, r), last: () => ui.module, tracks: k => { mainView('tracks'); timeline.choose(k.id); timeline.build(); timeline.scroller.scrollLeft = Math.max(0, k.start * timeline.pps - 60); timeline.reveal(project.find(k.id).channel); }, block: (c, last) => blockOf(c, last),
    enter: () => { if (ui.main !== 'play') mainView('play'); },
    panel: panelOf(() => play, 'module')
  });

  stunts.onwrite = (made, gone) => { timeline.globals.stunts.place(); play.sync(); editButtons(); save(); if (gone) say(`This stunt took the place of ${gone === 1 ? 'the one that was' : `${gone} that were`} here. Undo brings ${gone === 1 ? 'it' : 'them'} back.`); };
  stunts.onrecord = () => { states(); play.sync(); };
  stunts.onask = () => record();

  // ---------- piano roll
  const roll = DAW.roll = new DAW.PianoRoll($('roll'), project, transport, {
    frozen: c => coldCard(c),
    snapping: () => ui.snap, changed: () => editButtons(), say, menu: (e, at) => menus.notes(e, at), key: v => { ui.rollKey = v; save(); }, dragging: () => { timeline.dirty = true; },
    create: () => {
      const c = channel(), {meter} = project, {start} = meter.where(transport.heard), clip = {id: DAW.uid(), kind: 'notes', name: c.name, start, offset: 0, length: meter.timeOf(meter.barNear(start) + 4) - start, notes: []};
      project.edit(() => c.clips.push(clip));
      timeline.choose(clip.id);
    }
  });
  roll.key = ui.rollKey;
  /* Whether Delete and Duplicate mean notes: the person last worked in the piano roll. */
  function inRoll() { return seen() === 'notes' && roll.active && !!roll.clip; }
  /* The block to show: the selected one, or else one of the selected track's own. */
  function blockOf(c, last) {
    const own = c?.clips.filter(k => k.kind === 'notes').sort((a, b) => a.start - b.start) ?? [], at = transport.heard;
    return own.find(k => k.id === timeline.selected) ?? own.find(k => k.id === last) ?? own.find(k => at >= k.start && at < k.start + k.length) ?? own[0] ?? null;
  }
  function drawRoll() { const c = channel(); roll.show(c?.frozen ? null : blockOf(c, roll.id), c, oneDrum()); }
  const drums = DAW.drums = new DAW.DrumView(project, transport, {
    edit: fn => project.edit(fn), changed: () => { heard = heardNow(); project.changed(); }, // steps are read as they come up, so playback need not start again
    save, say, busy: () => cold(drums.channel), bank: () => bankCard(),
    look: () => { timeline.sync(); mixer.dirty = true; play.look(); play.sync(); save(); }, select: s => select(s), fx: (s, e) => { if (e) openEffect(s, e); else { select(s); show('effects'); } }, freeze: c => freeze(c), selected: strip, menuOf: (s, e) => menus.desk(s, e, {}),
    hit: (note, vel = 100) => { press('drum', note, vel); setTimeout(() => release('drum'), 120); },
    show: (b, x) => openEffect(b, x),
    bus: p => {
      const c = drums.channel, b = project.edit(() => { const b = project.addBus([], freeBus(p.name)); engine.send([b], c.to); p.out = b.id; c.source.reroute(); return b; });
      say(`${p.name} now plays into a bus of its own, past the effects of ${c.name}.`);
      return b;
    },
    send: (p, to) => {
      const c = drums.channel, b = project.edit(() => { const b = to.startsWith('new ') ? project.addEffectsBus(to.slice(4)) : engine.bus(to); p.sends = [...p.sends, {to: b.id, level: DAW.SEND.def, pre: false}]; c.source.reroute(); return b; });
      say(`${p.name} now sends to ${b.name}.`);
    },
    unsend: (p, b) => { const c = drums.channel; project.edit(() => { p.sends = p.sends.filter(d => d.to !== b.id); c.source.reroute(); c.setLanes(c.lanes); }); say(`${p.name} no longer sends to ${b.name}. Undo brings it back.`); },
    split: splitDrum, keep: keepKit,
    forget: async name => {
      $('sure-title').textContent = `Are you sure you want to delete the kit ${name}?`; $('sure-lost').textContent = 'Undo does not bring it back. Tracks that use it keep their drums.';
      if (await answer($('sure')) === 'yes' && await DAW.kits.remove(name)) say(`Deleted the kit ${name}.`);
    },
    sure: (name, lost) => { $('sure-title').textContent = `Are you sure you want to delete ${name}?`; $('sure-lost').textContent = `${lost} Undo can bring it back until you close the app.`; return answer($('sure')).then(a => a === 'yes'); }
  });

  /* Kits somebody has saved are listed on every drum machine, in every project. */
  DAW.kits = new DAW.Kits(project.pool);
  DAW.kits.onchange = () => { if (drums.channel?.kit.length) { play.sync(); if (drums.panel.isConnected) drums.drawSide(); } };
  const kitName = () => $('kit-name').value.trim(), builtIn = name => DAW.types.drums.kits.some(k => k.toLowerCase() === name.toLowerCase());
  function kitNote() {
    const name = kitName(), had = DAW.kits.find(name), taken = builtIn(name);
    $('kit-go').disabled = !name || taken;
    $('kit-go').textContent = had ? 'Replace' : 'Save';
    $('kit-note').textContent = taken ? 'That is the name of a built-in kit. Choose another one.' : had ? `This replaces your kit ${had.name}.` : 'Saves the sound, volume, pan, pitch and decay of every drum, for all your projects in this browser. Steps, outputs and sends stay with this project.';
  }
  function keepKit() {
    const s = drums.source, name = s.preset;
    $('kit-name').value = !name ? drums.channel.name : builtIn(name) ? `My ${name[0].toLowerCase()}${name.slice(1)}` : name;
    kitNote();
    $('kit').showModal(); $('kit-name').select();
  }
  $('kit-name').addEventListener('input', kitNote);
  $('kit-close').onclick = () => $('kit').close();
  $('kit-form').addEventListener('submit', async e => {
    e.preventDefault();
    const s = drums.source, name = kitName();
    if (!name || builtIn(name)) return;
    $('kit-go').disabled = true;
    const kept = await DAW.kits.save(name, s);
    if (!kept) { $('kit-note').textContent = 'This browser window keeps no files, so the kit could not be saved. It stays in this project.'; $('kit-go').disabled = false; return; }
    s.preset = name;
    $('kit').close();
    play.sync(); if (drums.panel.isConnected) drums.drawSide(); save(); say(`Saved ${name}. It is under Yours in the list of kits.`);
  });

  const ABOUT = {
    audio: 'Clips on the timeline play as they are. The sample settings shape this file when you play it from the keys.',
    midi: 'Plays General MIDI instruments by name, up to 16 on one track.',
    waveform: 'One oscillator and a volume envelope.',
    synth: 'Bright waves, shaped by a filter that takes away from them.',
    additive: 'Up to 32 harmonics, each with a level of its own.',
    strings: 'Strings modeled by physics.',
    sampler: 'Recorded pianos, loaded as needed.',
    drums: 'Up to 16 drums on a grid of steps.'
  };

  // ---------- panel
  let controls = [], when = [];
  function render() {
    const c = strip(), at = seen(), bus = c?.type === 'bus';
    const effects = at === 'effects' || at === 'master', mixing = at === 'mixer', low = !at;
    document.body.classList.toggle('bare', !c && at !== 'master');
    document.body.classList.toggle('console-on', mixing); document.body.classList.toggle('low', low);
    if (low !== (log.parentNode === $('shelf'))) if (low) $('lower').before(log); else document.querySelector('.dock').append(log); // messages are still to be read
    $('lower').setAttribute('aria-expanded', !low); $('lower').setAttribute('aria-label', low ? 'Show the lower panel' : 'Hide the lower panel');
    $('view-rack').setAttribute('aria-pressed', !mixing && !low); $('view-mixer').setAttribute('aria-pressed', mixing);
    $('modules').hidden = mixing || low; $('mixer').hidden = !mixing;
    $('tab-sound').textContent = bus ? 'Bus' : VIEWS.sound; $('tab-notes').hidden = bus;
    $('sizer').setAttribute('aria-label', mixing ? 'Resize the mixer' : 'Resize the sound panel');
    if (mixing) mixer.build();
    for (const v in tabs) mark(tabs[v], v === ui.view);
    drawTabs();
    const view = front();
    $('tab-play').hidden = !view.module?.panel || !view.on; $('tab-play').textContent = view.label; $('play-panel').hidden = at !== 'play';
    for (const id of ['tab-play', 'play-panel']) { $(id).style.setProperty('--paint', view.color); $(id).style.setProperty('--play-on', view.ink ?? '#17161c'); }
    document.body.classList.toggle('fx', effects);
    $('panel').hidden = at !== 'sound'; $('effects').hidden = !effects; $('roll').hidden = at !== 'notes';
    if (rack() && effects) drawChain(); else { closeEffect(); lamps(); }
    front().sync();
    if (!c) return;
    const type = channel()?.type ?? 'bus', cool = channel()?.frozen;
    document.body.dataset.type = type;
    DAW.tint(document.body, c);
    if (at === 'notes') drawRoll();
    $('library').hidden = bus || !!cool || type === 'drums';
    if (bus || cool) $('save').hidden = $('synth-views').hidden = true;
    if (bus) { drawBus(c); return; }
    if (cool) { render.for = ''; $('preset').textContent = c.name; $('about').textContent = ''; drawEditor(); return; }
    if (type === 'drums') { $('save').hidden = $('synth-views').hidden = true; drawEditor(); return; }
    $('about').textContent = ABOUT[type];
    $('search').hidden = type !== 'midi';
    if (render.for !== c.id + type) { $('search').value = ''; render.for = c.id + type; }
    $('save').hidden = type === 'midi' || type === 'audio';
    drawLibrary();
    drawEditor();
    title();
  }
  /* A bus in the bottom panel: what sends to it, what plays into it, and where it plays. */
  function drawBus(b) {
    controls = []; when = [];
    $('preset').textContent = b.name;
    $('about').textContent = b.fx ? 'Tracks send some of their sound here and go on playing where they play. Its effects work on what they send.' : 'Adds up what plays into it. Its effects, pan and volume then work on all of it together.';
    if (b.mix) { // a module of the Mix view has the controls
      const {label} = b.mix.constructor;
      $('about').textContent = `Belongs to the ${label} in the Mix view, which brings tracks in and shapes the sound. Its volume is in the Mixer.`;
      $('editor').replaceChildren(h('div', {className: 'row'}, h('button', {type: 'button', className: 'main', onclick: () => openEffect(b, b.mix)}, `Open ${label} in Mix`)));
      return;
    }
    const list = engine.strips.filter(s => s !== b && !s.mix && engine.canSend(s, b.id)).map(s => {
      const chip = h('button', {type: 'button', 'aria-pressed': s.to === b.id, onclick: () => project.edit(() => engine.send([s], s.to === b.id ? b.to : b.id))}, h('i'), h('div', {}, h('b', {}, s.name)));
      chip.firstChild.style.background = DAW.paint(s);
      return chip;
    });
    /* The sends to it: a chip for every strip that can, and a knob for each that does. A bus without `fx` takes no new ones, but older projects can have some. */
    const sending = engine.strips.filter(s => s.sendTo(b.id)), could = engine.strips.filter(s => s !== b && (b.fx ? engine.canSend(s, b.id) : sending.includes(s))).map(s => {
      const chip = h('button', {type: 'button', 'aria-pressed': sending.includes(s), onclick: () => { if (s.sendTo(b.id)) unsend([s], b); else project.edit(() => project.addSend(s, b.id)); }}, h('i'), h('div', {}, h('b', {}, s.name)));
      chip.firstChild.style.background = DAW.paint(s);
      return chip;
    });
    /* Single drums that play here or send here. A press takes one away. */
    const drum = (x, run) => { const chip = h('button', {type: 'button', 'aria-pressed': true, onclick: () => project.edit(() => { run(x.pad); x.strip.sources.drums.reroute(); })}, h('i'), h('div', {}, h('b', {}, `${x.strip.name}: ${x.pad.name}`))); chip.firstChild.style.background = DAW.paint(x.strip); return chip; };
    const inside = b.drums.filter(x => x.main), aside = b.drums.filter(x => !x.main);
    list.push(...inside.map(x => drum(x, p => { p.out = ''; })));
    could.push(...aside.map(x => drum(x, p => { p.sends = p.sends.filter(d => d.to !== b.id); })));
    const levels = sending.map(s => DAW.knob({...DAW.SEND, group: `Send to ${b.name}`, label: s.name}, () => s.sendTo(b.id)?.level ?? -60, v => { s.sendTo(b.id).set({level: v}); mixer.dirty = true; save(); }));
    levels.push(...aside.map(({pad, strip}) => DAW.knob({...DAW.SEND, group: `Send to ${b.name}`, label: pad.name}, () => pad.sends.find(d => d.to === b.id)?.level ?? -60, v => { const d = pad.sends.find(d => d.to === b.id), s = strip.sources.drums, was = d.level; d.level = v; s.applyPad(pad); DAW.turned(s, [[`${pad.id}.send.${b.id}`, was]]); save(); })));
    controls = levels;
    const group = (name, ...kids) => h('section', {className: 'group', role: 'group', 'aria-label': name}, h('div', {className: 'top'}, h('h3', {}, name)), ...kids);
    const knobs = levels.length ? h('div', {className: 'knobs send-knobs'}, levels) : null;
    const at = [...document.querySelectorAll('#editor .feeds button')].indexOf(document.activeElement);
    const out = DAW.choice({id: 'to', label: 'Plays into', group: 'Plays into', options: [['', 'Master'], ...project.buses.filter(x => (!x.mix || x.id === b.to) && engine.canSend(b, x.id)).map(x => [x.id, x.name])]}, () => b.to, v => { if (v !== b.to) project.edit(() => engine.send([b], v)); });
    $('editor').replaceChildren(h('div', {className: 'groups'}, ...[
      (b.fx || sending.length || aside.length) && group('Sends to this bus', could.length ? h('div', {className: 'chosen feeds'}, could) : h('p', {}, 'There are no tracks yet.'), knobs),
      (!b.fx || b.feeds.length || inside.length) && group('Tracks in this bus', list.length ? h('div', {className: 'chosen feeds'}, list) : h('p', {}, 'There are no tracks yet.')),
      group('Plays into', out)].filter(Boolean)));
    if (at >= 0) $('editor').querySelectorAll('.feeds button')[at]?.focus();
  }
  function title() {
    const s = source();
    if (!s || channel().frozen) return;
    $('preset').textContent = channel().type === 'audio' ? (s.fileName || 'No file loaded') : s.preset || 'Your own sound';
    for (const b of $('list').querySelectorAll('button[data-name]')) b.setAttribute('aria-pressed', b.dataset.name === (s.chosen ?? s.preset));
  }

  function drawLibrary() {
    const type = channel().type, own = (mine[type] ?? []).map(p => ({...p, cat: 'Yours', own: true}));
    const find = $('search').value.trim().toLowerCase(), groups = new Map();
    for (const p of [...own, ...source().library?.(project.pool) ?? DAW.types[type].presets]) {
      if (find && !(p.name + ' ' + p.cat).toLowerCase().includes(find)) continue;
      if (!groups.has(p.cat)) groups.set(p.cat, []);
      groups.get(p.cat).push(p);
    }
    $('list').replaceChildren(...[...groups].map(([cat, items]) => h('div', {role: 'group', 'aria-label': cat}, h('h3', {}, cat), items.map(p => h('div', {className: 'item'},
      h('button', {type: 'button', 'data-name': p.name, onclick: () => { source().loadPreset(p); syncAll(); title(); labelParts(); save(); }}, p.name),
      p.own ? h('button', {type: 'button', className: 'remove', 'aria-label': `Delete preset ${p.name}`, onclick: () => { mine[type] = mine[type].filter(x => x.name !== p.name); keep(USER, mine); drawLibrary(); title(); }}, '×') : null)))));
    if (!groups.size) $('list').append(h('p', {}, `No instrument matches “${$('search').value.trim()}”.`));
    title();
    // bring the current one into view without moving the page
    const on = $('list').querySelector('[aria-pressed=true]');
    if (on) $('list').scrollTop = on.offsetTop - $('list').clientHeight / 2;
  }
  $('search').addEventListener('input', drawLibrary);
  $('save').addEventListener('submit', e => {
    e.preventDefault();
    const name = $('save-name').value.trim(), type = channel().type, s = source();
    if (!name) { $('save-name').focus(); return; }
    mine[type] = [...(mine[type] ?? []).filter(p => p.name !== name), {name, params: {...s.params}}];
    keep(USER, mine);
    s.preset = name;
    $('save-name').value = '';
    $('save-name').blur();
    drawLibrary(); save();
  });

  function syncAll() {
    const p = source().params;
    for (const c of controls) c.sync();
    for (const [el, test] of when) el.hidden = !test(p);
  }
  function drawEditor() {
    const s = source(), type = channel().type, groups = new Map();
    controls = []; when = [];
    if (channel().frozen) { $('editor').replaceChildren(coldCard(channel())); return; } // whoever asks: its settings are not heard until it is unfrozen
    if (type === 'drums') { if (drums.panel.parentNode !== $('editor')) $('editor').replaceChildren(drums.panel); drums.show(channel(), blockOf(channel(), drums.clip?.id), oneDrum()); return; }
    if (type === 'sampler') s.fetch();
    const views = s.constructor.LINKS && ui.synth !== 'knobs';
    $('synth-views').hidden = !s.constructor.LINKS;
    if (!views) for (const p of s.constructor.schema) {
      if (p.hidden) continue;
      const set = v => { s.set(p.id, v); syncAll(); save(); };
      const el = (p.options ? DAW.choice : DAW.knob)(p, () => s.get(p.id), set);
      controls.push(el);
      if (p.when) when.push([el, p.when]);
      if (!groups.has(p.group)) groups.set(p.group, []);
      groups.get(p.group).push(el);
    }
    if (views) { $('editor').replaceChildren(synths.show(s, ui.synth)); controls = [synths]; when = []; return; }
    /* Each group is a block as wide as its knobs need; the blocks run left to right and fill the panel's width. */
    const sections = [...groups].map(([name, els]) => {
      const knobs = els.filter(e => e.classList.contains('knob'));
      const el = h('section', {className: 'group', role: 'group', 'aria-label': name},
        h('div', {className: 'top'}, h('h3', {}, name), els.filter(e => e.classList.contains('choice'))), h('div', {className: 'knobs'}, knobs));
      el.style.setProperty('--n', knobs.length);
      return el;
    });
    $('editor').replaceChildren(...[type === 'audio' ? audioDeck(s) : type === 'midi' ? partsCard(s) : null, h('div', {className: 'groups'}, sections), type === 'midi' ? bankCard(s) : null].filter(Boolean));
    syncAll();
  }

  const synths = new DAW.SynthView({
    changed: anew => { if (anew) title(); save(); }, say,
    sure: (name, lost) => { $('sure-title').textContent = `Are you sure you want to delete ${name}?`; $('sure-lost').textContent = lost; return answer($('sure')).then(a => a === 'yes'); }
  });
  $('synth-views').append(DAW.choice({id: 'synth', label: 'View', group: 'View', options: DAW.SYNTH_VIEWS}, () => ui.synth, v => { ui.synth = v; save(); drawEditor(); }));

  // ---------- the channel's effects chain
  let open = null, touched = {key: '', at: 0}; // open: {effect, view}
  const chosen = new Map(); // chain id -> the effect last looked at
  const rack = () => ui.view === 'master' ? engine.main : strip(); // the chain on show
  const host = {
    /* Marks an undo step. Changes with the same key in quick succession are one step. */
    touch(key = '', placed) {
      const at = performance.now();
      if (!key || key !== touched.key || at - touched.at > 800) { project.mark(placed); editButtons(); }
      touched = {key, at};
    },
    changed() { lamps(); save(); },
    route: () => engine.route(),
    solos() { timeline.sync(); mixer.dirty = true; }, // after an effect's editor changed which tracks are soloed
    /* The channels an effect here can react to. */
    tracks: () => { const me = rack(); return [...engine.strips.filter(c => c !== me && c !== me.host), ...engine.drums.filter(d => d !== me && !d.host.frozen)]; },
    track: id => host.tracks().find(c => c.id === id),
    say,
    presets: null, // an editor puts its list of presets here, for the left of the panel, see DAW.presetChoice
    /* The Field of one track, which its EQ can show in place of the curve. */
    field: {el: h('div', {className: 'plot sound-field map'}), get can() { return rack() !== engine.main; }, get on() { return !!ui.field; }, set on(v) { ui.field = v; save(); }}
  };
  function lamps() {
    mixer.dirty = true;
    for (const el of document.querySelectorAll('#modules [data-effect], #fx-side [data-effect]')) {
      const e = rack()?.effects.find(e => e.id === el.dataset.effect);
      if (e) { el.classList.toggle('off', !e.on); el.querySelector('.power').setAttribute('aria-pressed', e.on); }
    }
  }
  /* What can be done to the effects of a strip, the same on its tab and in the Mixer, where the chain runs down. */
  const structural = fn => { touched.key = ''; project.edit(fn); };
  const effectNames = c => c.effects.map(e => { const l = e.constructor.label, same = c.effects.filter(x => x.constructor === e.constructor); return same.length > 1 ? `${l} ${same.indexOf(e) + 1}` : l; });
  const switchEffect = e => { host.touch(); e.setOn(!e.on); host.changed(); if (open?.effect === e) open.view.sync(); };
  function moveEffect(c, from, to) {
    const l = [...c.effects];
    if (to === from || to < 0 || to >= l.length) return;
    const [e] = l.splice(from, 1);
    chosen.set(c.id, e.id);
    l.splice(to, 0, e);
    structural(() => c.setEffects(l));
    say(`${e.constructor.label} is now ${to ? to === l.length - 1 ? 'last' : `after ${l[to - 1].constructor.label}` : 'first'} on ${c.name}.`);
  }
  /* Takes one out of its chain. If its tab was open, that of the next one opens, or of the one before. */
  function removeEffect(c, e) {
    const l = c.effects, i = l.indexOf(e);
    if (current(c) === e) chosen.set(c.id, (l[i + 1] ?? l[i - 1])?.id);
    structural(() => c.setEffects(l.filter(x => x !== e)));
  }
  const effectMenu = (ev, c, e, across) => {
    const i = c.effects.indexOf(e), name = effectNames(c)[i];
    if (e.constructor.mix) { DAW.menu(ev, [{text: `Open ${name} in Mix`, run: () => openEffect(c, e)}, !c.fx && {text: `Delete ${name}`, run: () => removeEffect(c, e)}].filter(Boolean), name); return; }
    DAW.menu(ev, [{text: 'On', on: e.on, run: () => switchEffect(e)}, '-', {text: across ? 'Move left' : 'Move up', off: !i, run: () => moveEffect(c, i, i - 1)}, {text: across ? 'Move right' : 'Move down', off: i === c.effects.length - 1, run: () => moveEffect(c, i, i + 1)}, '-',
      {text: `Delete ${name}`, run: () => removeEffect(c, e)}], name);
  };
  const onEffects = () => ui.view === 'effects' || ui.view === 'master';
  const current = c => c.effects.find(e => e.id === chosen.get(c.id)) ?? c.effects[0]; // the effect whose tab is open, or would be
  const mark = (b, on) => { b.setAttribute('aria-selected', on); b.tabIndex = on ? 0 : -1; };
  const openTab = (c, e) => { chosen.set(c.id, e.id); show(c === engine.main ? 'master' : 'effects'); };
  const focusTab = (c = rack()) => $('tab-fx-' + current(c)?.id)?.focus({preventScroll: true});
  let lined = ''; // the tab that was last brought into view
  function drawTabs() {
    const c = rack(), master = c === engine.main, list = !c || c.mix && c.effects.length === 1 ? [] : c.effects; // a Room's bus has no effects of its own
    const now = c && onEffects() && !adding ? current(c) : null, names = c ? effectNames(c) : [], had = $('modules').contains(document.activeElement) && document.activeElement.id;
    $('modules').classList.toggle('master', master);
    $('of-master').hidden = !master; tabs.sound.hidden = master; if (master) tabs.notes.hidden = true;
    addTab.hidden = !c || !list.length && !!c.mix;
    mark(addTab, !!c && onEffects() && !now);
    $('effects').setAttribute('aria-labelledby', now ? 'tab-fx-' + now.id : 'tab-add');
    fxTabs.replaceChildren(...list.map((e, i) => {
      const b = tab('tab-fx-' + e.id, names[i], 'effects', () => openTab(c, e));
      b.classList.add('which'); mark(b, e === now);
      b.addEventListener('keydown', ev => { // the same as dragging, by keyboard: Option and an arrow
        const by = ev.altKey && {ArrowLeft: -1, ArrowRight: 1}[ev.key];
        if (by) { ev.preventDefault(); ev.stopPropagation(); moveEffect(c, i, i + by); focusTab(c); }
      });
      return h('div', {className: 'fx-tab' + (e === now ? ' now' : ''), role: 'presentation', 'data-effect': e.id, oncontextmenu: ev => effectMenu(ev, c, e, true)}, b,
        h('button', {type: 'button', className: 'power', id: 'lamp-fx-' + e.id, 'aria-label': `${names[i]} on`, onclick: () => switchEffect(e)}));
    }));
    const items = [...fxTabs.children];
    DAW.reorder(items, items.map(x => x.firstChild), fxTabs, (from, to) => moveEffect(c, from, to), true);
    edges();
    const at = now ? c.id + now.id + list.indexOf(now) : '';
    if (at !== lined) { lined = at; reveal(); }
    if (had) $(had)?.focus({preventScroll: true});
  }
  function closeEffect() { open?.view.close(); open = null; $('fx-view').replaceChildren(); $('fx-side').replaceChildren(); }
  /* The effects to choose from, by what they are for. One that is not here comes last. */
  const KINDS = {Tone: ['eq', 'graphic'], Level: ['gain', 'compressor', 'multiband', 'gate', 'maximizer'], 'Stereo and phase': ['width', 'phase', 'debleed'], Color: ['saturation', 'distortion'], Space: ['reverb', 'space', 'delay'], Movement: ['envelope', 'phaser', 'flanger', 'chorus', 'rotary', 'ring']};
  function drawAdd(c) {
    const all = DAW.offered(), known = Object.values(KINDS).flat(), rest = all.filter(E => !known.includes(E.type)), none = !c.effects.length;
    const kinds = Object.entries(KINDS).map(([kind, types]) => [kind, types.map(t => all.find(E => E.type === t)).filter(Boolean)]);
    if (rest.length) kinds.push(['Other', rest]);
    $('fx-view').replaceChildren(h('div', {className: 'fx-add'}, h('div', {className: 'title'}, h('h2', {}, 'Add an effect'), h('p', {}, !none ? '' : c.fx ? 'This effects bus has no effects, so nothing comes out of it.' : `${c === engine.main ? 'The master' : c.name} has no effects yet.`)),
      h('div', {className: 'fx-kinds'}, kinds.map(([kind, list]) => h('div', {role: 'group', 'aria-label': kind}, h('h3', {}, kind), list.map(E => h('div', {className: 'item'},
        h('button', {type: 'button', onclick: () => { adding = false; structural(() => { chosen.set(c.id, c.addEffect(E.type).id); }); focusTab(c); }}, E.label))))))));
  }
  /* The left of an effect's panel: its name, and its presets in a list like that of a sound. `presets` is the list that the effect's editor made, see
     DAW.presetChoice. It stays out of sight here, and both follow each other. */
  function drawSide(c, effect, presets) {
    const now = h('p', {className: 'now-set'}), list = h('div', {className: 'fx-presets', role: 'group', 'aria-label': 'Presets'}), groups = [];
    for (const p of effect.constructor.presets ?? []) { if (!groups.length || groups.at(-1)[0] !== p[2]) groups.push([p[2], []]); groups.at(-1)[1].push(p); }
    if (presets) list.append(...groups.map(([name, items]) => h('div', {role: 'group', 'aria-label': name ?? 'Presets'}, name ? h('h3', {}, name) : null, items.map(p => h('div', {className: 'item'}, h('button', {type: 'button', 'data-name': p[0], onclick: () => presets.use(p)}, p[0]))))));
    $('fx-side').replaceChildren(
      h('div', {className: 'fx-name', 'data-effect': effect.id}, h('button', {type: 'button', className: 'power', onclick: () => switchEffect(effect)}), h('h2', {})),
      ...presets ? [now, list] : [],
      ...effect.constructor.mix ? [] : [h('button', {type: 'button', className: 'drop', onclick: () => removeEffect(c, effect)}, 'Delete')]);
    const follow = () => {
      const on = (effect.constructor.presets ?? []).some(p => p[0] === effect.preset);
      now.textContent = on ? effect.preset : 'Your own setting';
      for (const b of list.querySelectorAll('button')) b.setAttribute('aria-pressed', on && b.dataset.name === effect.preset);
    };
    if (presets) presets.follow = follow;
    follow();
    const on = list.querySelector('[aria-pressed=true]');
    if (on) list.scrollTop = on.offsetTop - list.clientHeight / 2;
  }
  function drawChain() {
    const c = rack(), master = c === engine.main, effect = adding ? null : current(c);
    $('effects').dataset.type = master ? 'master' : c.host?.type ?? c.type;
    DAW.tint($('effects'), master ? null : c);
    $('effects').classList.toggle('adding', !effect); $('fx-side').hidden = !effect;
    if (!effect) { closeEffect(); drawAdd(c); lamps(); return; }
    if (open?.effect === effect) open.view.sync();
    else {
      closeEffect();
      host.presets = null;
      open = {effect, view: DAW.effectViews[effect.constructor.type](effect, host)};
      $('fx-view').append(open.view.el);
      drawSide(c, effect, host.presets);
    }
    const name = effectNames(c)[c.effects.indexOf(effect)], side = $('fx-side');
    side.querySelector('h2').textContent = name;
    side.querySelector('.power').setAttribute('aria-label', `${name} on`);
    const drop = side.querySelector('.drop');
    if (drop) drop.setAttribute('aria-label', `Delete ${name}`);
    lamps();
  }

  // ---------- the Field: the whole mix in place of the blocks, and one sound in its EQ
  const placement = DAW.placement = new DAW.Placement(engine);
  let moved = false; // knobs elsewhere need to catch up
  const mapEvents = {
    selected: strip, say, menu: (c, e) => { if (c.type === 'bus') menus.desk(c, e, {}); else menus.strip(c, e); }, select(c) { if (ui.main === 'field') timeline.choose(null); select(c); }, rebuilt: () => render(),
    begin: (c, key) => host.touch(key, [c.id]),
    changed: () => { moved = true; host.changed(); }
  };
  const mix = DAW.mix = new DAW.MixView($('mix'), $('play-panel'), {
    project, transport, engine, timeline, placement, say, save, select: s => mapEvents.select(s), selected: strip, edit: fn => project.edit(fn), begin: (key, placed) => host.touch(key, placed), changed: mapEvents.changed, map: mapEvents,
    openEffect, drop: s => deleteStrip(s), last: () => ui.mixModule, enter: () => { if (ui.main !== 'field') mainView('field'); }, panel: panelOf(() => mix, 'mixModule')
  });
  const space = new DAW.SoundMap(host.field.el, placement, {project, transport, on: mapEvents, single: true});
  /* What the large frame shows: 'tracks' (called Arrange), 'field' (called Mix) or 'play'. */
  function mainView(what) {
    const was = ui.main;
    ui.main = what;
    for (const [id, v] of [['view-tracks', 'tracks'], ['view-mix', 'field'], ['view-play', 'play']]) $(id).setAttribute('aria-pressed', v === what);
    document.body.classList.toggle('in-play', what === 'play');
    if (what !== 'play') play.close();
    if (what !== 'field') mix.close(); else if (!mix.on) mix.open();
    if (what === 'play' && !play.on) play.open();
    if (what !== 'tracks') tools.setArea(null);
    if (what === 'field') timeline.choose(null);
    if (was === 'play') timeline.dirty = true;
    save();
  }
  $('view-tracks').onclick = () => mainView('tracks'); $('view-mix').onclick = () => mainView('field'); $('view-play').onclick = () => mainView('play');
  function placementFrame() {
    if (moved) { moved = false; timeline.sync(); mixer.dirty = true; open?.view.sync(); }
    const single = seen() === 'effects' && !!open?.view.field;
    space.eq = single ? open.effect : null;
    placement.listen(mix.hears || single, transport.playing);
    mix.frame();
    if (single) space.frame();
  }

  // ---------- the file an Audio channel plays from the keys
  let deck = null;
  function audioDeck(s) {
    const wave = h('canvas', {id: 'wave', role: 'img', 'aria-label': 'Waveform of the sample'});
    const pick = h('input', {type: 'file', id: 'audio-file', accept: '.mp3,.wav,audio/*', className: 'file', onchange: async e => {
      const f = e.target.files[0], c = channel();
      e.target.value = '';
      if (!f) return;
      say(`Reading ${f.name}…`);
      try { const {item} = await project.pool.add(await f.arrayBuffer(), f.name); s.setBuffer(item.buffer, f.name, item.id); say(`${f.name} now plays from the keys on ${c.name}`); save(); }
      catch (err) { say(err.message); }
    }});
    const el = h('div', {className: 'deck'}, wave, h('div', {className: 'row'}, h('label', {className: 'button', htmlFor: 'audio-file'}, 'Change the sample'), pick));
    s.onbuffer = () => { if (source() === s) { syncAll(); title(); } };
    deck = () => {
      const g = fit(wave), W = wave.width, H = wave.height, b = s.buffer, k = devicePixelRatio;
      g.clearRect(0, 0, W, H);
      if (!b) {
        g.fillStyle = '#e9f3f5'; g.font = `500 ${13 * k}px ${DAW.FONT}`; g.textAlign = 'center';
        g.fillText('Drop an MP3 or WAV on this channel’s row', W / 2, H / 2 + 5 * k);
        return;
      }
      const {start, end} = s.params, p = project.pool.get(s.fileId)?.peaks;
      if (!p) return;
      for (let x = 0; x < W; x++) {
        g.fillStyle = x / W < start || x / W > end ? '#3d5560' : '#8cc9dd';
        let top = 0;
        for (const c of p) for (let i = Math.floor(x / W * c.hi.length), e = Math.max(i + 1, Math.floor((x + 1) / W * c.hi.length)); i < e; i++) top = Math.max(top, c.hi[i], -c.lo[i]);
        g.fillRect(x, H / 2 - top * H * .46, 1, Math.max(1, top * H * .92));
      }
    };
    return el;
  }

  // ---------- the instruments on a MIDI track
  let labelParts = () => {};
  function partsCard(s) {
    const c = channel(), {MOST} = DAW.types.midi, several = s.parts.length > 1, redraw = () => { drawEditor(); title(); };
    const button = (p, i) => {
      const what = h('b'), sub = h('span');
      const b = h('button', {type: 'button', 'aria-pressed': p === s.current, onclick: () => { releaseAll(); s.now = p.id; redraw(); $('list').querySelector('[aria-pressed=true]')?.scrollIntoView({block: 'nearest'}); save(); $('editor').querySelector('.parts [aria-pressed=true]')?.focus(); }}, h('i'), h('div', {}, what, sub));
      if (several) b.firstElementChild.style.background = DAW.partInk(i, c); else b.firstElementChild.hidden = true;
      b.label = () => { what.textContent = p.name && several ? p.name : p.preset; sub.textContent = p.name && several && p.name !== p.preset ? p.preset : ''; };
      b.label();
      return b;
    };
    const list = s.parts.map(button), full = s.parts.length >= MOST;
    labelParts = () => list.forEach(b => b.label());
    const pick = h('input', {type: 'file', id: 'part-files', className: 'file', accept: '.mid,.midi', multiple: true, onchange: e => { const f = [...e.target.files]; e.target.value = ''; importFiles(f, transport.heard, null, c); }});
    const drop = () => {
      const p = s.current, mine = n => s.part(n) === p;
      releaseAll();
      project.edit(() => {
        for (const k of c.clips) if (k.kind === 'notes') k.notes = k.notes.filter(n => !mine(n));
        c.clips = c.clips.filter(k => k.kind !== 'notes' || k.notes.length);
        s.setParts(s.parts.filter(x => x !== p));
      });
      say(`Removed ${p.name || p.preset} and its notes. Undo brings them back.`);
    };
    return h('div', {className: 'deck parts' + (s.parts.length > 2 ? ' many' : '')},
      several ? h('p', {}, h('b', {}, `${s.parts.length} instruments. `), 'The keys, recording and the settings below use the one selected.') : null,
      h('div', {className: 'chosen', role: 'group', 'aria-label': 'Instruments on this track'}, list),
      h('div', {className: 'row'},
        h('button', {type: 'button', disabled: full, onclick: () => { releaseAll(); project.edit(() => { s.now = s.addPart(DAW.types.midi.part(0)).id; }); say('Pick its sound from the list on the left.'); }}, 'Add an instrument'),
        h('label', {className: 'button', htmlFor: 'part-files'}, 'Add MIDI files at the playhead'), pick,
        several ? h('button', {type: 'button', onclick: drop}, 'Remove the selected instrument') : null));
  }

  // ---------- the bank of instruments that comes with the computer
  /* Where it is on each system, and how to get there in the window that chooses a file. Other systems come without one. */
  const BANKS = {
    mac: {path: DAW.midiBank.path, how: 'press ⌘⇧G, paste the path, press Return, then Open.'},
    windows: {path: 'C:\\Windows\\System32\\drivers\\gm.dls', how: 'paste the path as the file name, then Open.'}
  };
  function bankCard() {
    const bank = DAW.midiBank, now = bank.current, own = BANKS[DAW.system];
    const note = h('p', {className: 'note', role: 'status'});
    const open = async file => {
      if (!file) return;
      try { bank.load(await file.arrayBuffer(), file.name); }
      catch (e) { note.textContent = `${file.name} was not loaded. ${e.message}`; }
    };
    const pick = h('input', {type: 'file', id: 'bank-file', accept: '.dls', className: 'file', onchange: e => open(e.target.files[0])});
    const choose = h('label', {className: 'button' + (now ? '' : ' main'), htmlFor: 'bank-file'}, now ? 'Choose another bank' : 'Choose the file');
    const copy = h('button', {type: 'button', onclick: async () => {
      try { await navigator.clipboard.writeText(own.path); copy.textContent = 'Copied'; }
      catch { getSelection().selectAllChildren(path); copy.textContent = DAW.keys('Selected: press ⌘C'); }
      setTimeout(() => { copy.textContent = 'Copy path'; }, 2500);
    }}, 'Copy path');
    const path = h('code', {}, own?.path);
    const read = h('button', {type: 'button', className: 'main', onclick: async () => {
      read.disabled = true; note.textContent = 'Waiting for your permission…';
      try { await DAW.desktop.readMacBank(); }
      catch (e) { read.disabled = false; note.textContent = /^EPERM/.test(e.message) ? 'Access was not allowed. You can choose the file yourself instead.' : `The instruments could not be read. ${e.message}`; byHand.open = true; }
    }}, 'Use my computer’s instruments');
    const steps = own && h('ol', {}, h('li', {}, 'Copy this path: ', path, ' ', copy), h('li', {}, `Choose the file. In the window that opens, ${own.how}`));
    const byHand = h('details', {}, h('summary', {}, 'Or choose the file yourself'), steps, h('div', {className: 'row'}, choose, pick));
    const el = h('div', {className: 'deck bank'}, now
      ? [h('p', {}, h('b', {}, 'Playing from your sound bank. '), `${now.fileName} has ${now.instruments.length} instruments and is remembered in this browser.` + (now.unreadable ? ` ${now.unreadable} of its ${now.waves.length} recordings use a format this page can't read, so some notes may be silent.` : '')), h('div', {className: 'row'}, choose, pick)]
      : DAW.desktop.fs ? [h('p', {}, h('b', {}, 'Use your computer’s own instruments. '), 'Until then, these are simple stand-in sounds. Claude will ask to give this app full access to your computer. The app uses it only to read the one sound file that holds the instruments.'), h('div', {className: 'row'}, read), byHand]
      : [own ? h('p', {}, h('b', {}, 'Use your computer’s own instruments. '), `Until then, these are simple stand-in sounds. ${DAW.system === 'mac' ? 'The installed app can load them for you. In a browser, hand' : 'Hand'} over the sound file once.`)
        : h('p', {}, h('b', {}, 'Use a bank of instruments. '), 'Until then, these are simple stand-in sounds. Choose a sound bank in the DLS format (.dls) once.'), steps, h('div', {className: 'row'}, choose, pick)], note);
    el.addEventListener('dragover', e => { e.preventDefault(); el.classList.add('over'); });
    el.addEventListener('dragleave', () => el.classList.remove('over'));
    el.addEventListener('drop', e => { e.preventDefault(); el.classList.remove('over'); open(e.dataTransfer.files[0]); });
    return el;
  }
  DAW.midiBank.onchange = () => {
    for (const c of engine.channels) { c.sources.midi?.panic(); c.sources.drums?.panic(); }
    if (['midi', 'drums'].includes(channel()?.type)) drawEditor();
  };
  DAW.desktop.onready = () => { if (['midi', 'drums'].includes(channel()?.type)) drawEditor(); };
  // a file dropped beside its target must not replace the page
  addEventListener('dragover', e => e.preventDefault());
  addEventListener('drop', e => e.preventDefault());

  // ---------- notes: every input goes through here
  const down = new Map(); // input id -> {channel, note}
  function press(id, note, velocity = ui.velocity) {
    if (mastering.on) return; // the tracks rest
    if (!channel()) { if (strip()) say(QUIET); return; }
    if (note < 0 || note > 127 || cold(channel())) return;
    release(id);
    wake();
    down.set(id, {c: channel(), note});
    channel().send({type: 'noteon', note, velocity});
    light();
  }
  function release(id) {
    const d = down.get(id);
    if (!d) return;
    down.delete(id);
    for (const x of down.values()) if (x.c === d.c && x.note === d.note) { light(); return; } // still held some other way
    d.c.send({type: 'noteoff', note: d.note});
    light();
  }
  function releaseNotes() { for (const id of [...down.keys()]) release(id); }
  function releaseAll() { releaseNotes(); letGo(); }

  /* The pedal and the wheels, wherever they are moved: on a MIDI keyboard, on the computer's or on screen. */
  const hands = {sustain: 0, bend: 0, mod: 0};
  let steered = null; // the track they moved
  function control(id, value) {
    if (mastering.on) return;
    const c = channel();
    if (!c) { if (strip() && value) say(QUIET); return; }
    if (c.frozen || hands[id] === value && steered === c) return;
    wake();
    if (steered && steered !== c) letGo();
    steered = c;
    hands[id] = value;
    drawHands();
    c.send({type: 'control', id, value});
  }
  function letGo() {
    for (const id in hands) if (hands[id]) { hands[id] = 0; if (project.channels.includes(steered)) steered.send({type: 'control', id, value: 0}); }
    drawHands();
  }
  /* Two of the keys move the pitch wheel, and it takes a moment to get there, as a real one does. */
  let going = null;
  function bendTo(value) {
    const from = hands.bend, start = performance.now(), mine = going = {};
    const step = () => { if (going !== mine) return; const x = clamp((performance.now() - start) / 90, 0, 1); control('bend', x < 1 ? from + (value - from) * x : value); if (x < 1) setTimeout(step, 12); };
    step();
  }
  /* A wheel beside the piano keys. `home` is where it springs back to. */
  const wheel = (id, label, low, high, home) => {
    const cap = h('i'), keys = h('kbd'), el = h('div', {className: 'wheel', tabIndex: 0, role: 'slider', 'aria-orientation': 'vertical', 'aria-label': DAW.Ctl.KINDS[id].label, 'aria-valuemin': low, 'aria-valuemax': high}, cap, keys, h('span', {}, label));
    el.keys = keys;
    el.sync = () => { const v = id === 'bend' ? hands.bend / ui.bend : hands[id]; cap.style.setProperty('--at', (v - low) / (high - low)); el.setAttribute('aria-valuenow', +v.toFixed(2)); el.setAttribute('aria-valuetext', id === 'bend' ? DAW.format({unit: 'st', bipolar: true}, hands.bend) : DAW.format({unit: '%'}, v)); };
    const put = v => control(id, clamp(v, low, high) * (id === 'bend' ? ui.bend : 1));
    let d = null;
    el.addEventListener('pointerdown', e => { if (e.button || DAW.forMenu(e)) return; el.setPointerCapture(e.pointerId); going = null; d = {y: e.clientY, v: id === 'bend' ? hands.bend / ui.bend : hands[id]}; });
    el.addEventListener('pointermove', e => { if (d) put(d.v + (d.y - e.clientY) / 44 * (high - low)); });
    for (const n of ['pointerup', 'pointercancel']) el.addEventListener(n, () => { if (d && home !== undefined) bendTo(home); d = null; });
    el.addEventListener('dblclick', () => put(home ?? 0));
    el.addEventListener('keydown', e => { const by = {ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1}[e.key]; if (by) { e.preventDefault(); put((id === 'bend' ? hands.bend / ui.bend : hands[id]) + by * .05 * (high - low)); } });
    return el;
  };
  const pedal = h('button', {type: 'button', onclick: () => control('sustain', hands.sustain ? 0 : 1)}, h('kbd'), 'Sustain'), bender = wheel('bend', 'Bend', -1, 1, 0), modder = wheel('mod', 'Mod', 0, 1);
  $('hands').append(pedal, bender, modder);
  bender.addEventListener('contextmenu', e => DAW.menu(e, [1, 2, 3, 5, 7, 12, 24].map(n => ({text: `Bend up to ${count(n, 'semitone')}`, on: ui.bend === n, run: () => { ui.bend = n; drawHands(); lanes.build(); save(); }})), 'Pitch bend range'));
  function drawHands() {
    pedal.setAttribute('aria-pressed', !!hands.sustain);
    bender.sync(); modder.sync();
    for (const [el, keys] of [[pedal.firstChild, 'Tab'], [bender.keys, '1 2'], [modder.keys, '3–8']]) el.textContent = ui.typing ? keys : '';
  }

  engine.onmessage = (c, m) => {
    transport.capture(c, m);
    if (m.type === 'control') { say(`${DAW.Ctl.KINDS[m.id].label}: ${m.id === 'sustain' ? m.value ? 'down' : 'up' : DAW.format({unit: m.id === 'bend' ? 'st' : '%', bipolar: true}, m.value)}, to ${c.name}`); return; }
    $('log').textContent = m.type === 'noteon'
      ? `Note on: ${noteName(m.note)} (${m.note}), velocity ${m.velocity}, to ${c.name}, ${DAW.types[c.type].label}`
      : `Note off: ${noteName(m.note)} (${m.note}), to ${c.name}, ${DAW.types[c.type].label}`;
  };

  // computer keyboard: physical positions, so other layouts line up too
  const CODES = ['KeyA', 'KeyW', 'KeyS', 'KeyE', 'KeyD', 'KeyF', 'KeyT', 'KeyG', 'KeyY', 'KeyH', 'KeyU', 'KeyJ', 'KeyK', 'KeyO', 'KeyL', 'KeyP', 'Semicolon', 'Quote'];
  const FACES = 'AWSEDFTGYHUJKOLP;\'';
  const base = () => (ui.octave + 1) * 12;
  const setOctave = o => { ui.octave = clamp(o, 0, 8); drawPiano(); save(); };
  const setVelocity = v => { ui.velocity = clamp(v, 10, 127); $('vel').textContent = `Velocity ${ui.velocity}`; save(); };
  const inText = e => e.target.closest?.('input:not([type=range]):not([type=file]):not([readonly]),textarea,select');
  addEventListener('keydown', e => {
    if (document.querySelector('dialog[open]')) return;
    if ((e.metaKey || e.ctrlKey) && !e.altKey && /^[so]$/i.test(e.key)) { // also from a text field, whose change counts first
      e.preventDefault();
      if (e.repeat) return;
      if (inText(e)) document.activeElement.blur();
      if (/s/i.test(e.key)) files.save(e.shiftKey); else files.open();
      return;
    }
    if (mastering.on) {
      const cmd = e.metaKey || e.ctrlKey;
      if (e.key === 'Escape') mastering.desk.transport.pause();
      else if (inText(e)) return;
      else if (cmd && e.key.toLowerCase() === 'z') { e.preventDefault(); if (!e.repeat) undo(e.shiftKey); }
      else if (e.code === 'Space') { e.preventDefault(); if (!e.repeat) { if (e.shiftKey) halt(); else playPause(); } }
      else song.key(e);
      return;
    }
    const text = inText(e), cmd = e.metaKey || e.ctrlKey, act = {z: () => undo(e.shiftKey), e: split, d: duplicate, c: copy, x: cut, v: () => paste(), l: () => setLoop(!project.loop.on), j: () => { if (!inRoll()) tools.join(); }}[e.key.toLowerCase()];
    if (!text && !cmd && front().key(e, true)) { e.preventDefault(); return; }
    if (e.key === 'Escape' && !text && !transport.playing && tools.escape()) return;
    if (e.key === 'Escape') { letGo(); down.clear(); transport.pause(); engine.panic(); light(); return; }
    if (cmd && !text && !e.defaultPrevented && e.key.startsWith('Arrow')) { // as in Logic: Command and the arrows zoom
      const by = {ArrowRight: 1.25, ArrowLeft: .8, ArrowUp: .8, ArrowDown: 1.25}[e.key], wide = /Left|Right/.test(e.key), it = inRoll() ? roll : timeline;
      e.preventDefault();
      if (wide) it.zoom(it.pps * by); else if (it === roll) roll.setKey(roll.key * by); else timeline.zoomRows(timeline.row * by);
      return;
    }
    if (cmd && e.key === 'a' && !text) { e.preventDefault(); if (inRoll()) roll.selectAll(); else if (ui.main === 'tracks') tools.selectAll(); return; }
    if (cmd && /^[cx]$/i.test(e.key) && !getSelection().isCollapsed) return; // text marked in the window is copied as text
    if (cmd && act && !text) { e.preventDefault(); if (!e.repeat) act(); return; }
    if (e.code === 'Space' && !text) { e.preventDefault(); if (!e.repeat) { if (e.shiftKey) halt(); else playPause(); } return; }
    if ((e.key === 'Delete' || e.key === 'Backspace') && !text) { e.preventDefault(); remove(e.shiftKey); return; }
    if (e.code === 'KeyR' && !text && !cmd && !e.altKey) { e.preventDefault(); if (!e.repeat) record(); return; }
    if (e.code === 'KeyA' && !text && !cmd && !e.altKey && !ui.typing && ui.main === 'tracks') { e.preventDefault(); if (!e.repeat) showLanes(!ui.lanes); return; } // as in Logic
    if (e.code === 'KeyT' && !text && !cmd && !e.altKey && !ui.typing && ui.main === 'tracks') { e.preventDefault(); if (!e.repeat) tools.menu(null, 'tool'); return; } // as in Logic, where a letter then picks the tool
    if (e.code === 'KeyX' && !text && !cmd && !e.altKey && !ui.typing) { e.preventDefault(); if (!e.repeat) showMixer(seen() !== 'mixer'); return; } // as in Logic
    if (!ui.typing || e.metaKey || e.ctrlKey || e.altKey || inText(e)) return;
    const hand = HANDS[e.code];
    if (hand) { e.preventDefault(); if (!e.repeat) { fingers.add(e.code); hand(true); } return; }
    const i = CODES.indexOf(e.code), step = {KeyZ: () => setOctave(ui.octave - 1), KeyX: () => setOctave(ui.octave + 1), KeyC: () => setVelocity(ui.velocity - 10), KeyV: () => setVelocity(ui.velocity + 10)}[e.code];
    if (i < 0 && !step) return;
    e.preventDefault();
    if (e.repeat) return;
    if (step) step(); else press(e.code, base() + i);
  });
  /* As in Logic: 1 and 2 bend, 3 to 8 set the mod wheel from nothing to all, and Tab is the pedal. */
  const HANDS = {Tab: on => control('sustain', +on), ...Object.fromEntries([3, 4, 5, 6, 7, 8].map(n => ['Digit' + n, on => { if (on) control('mod', (n - 3) / 5); }])),
    ...Object.fromEntries([[1, -1], [2, 1]].map(([n, way]) => ['Digit' + n, on => bendTo(on ? way * ui.bend : fingers.has('Digit' + (3 - n)) ? -way * ui.bend : 0)]))};
  const fingers = new Set(); // which of those are down
  const lift = code => { if (fingers.delete(code)) HANDS[code](false); };
  addEventListener('keyup', e => {
    if (front().key(e, false)) { e.preventDefault(); return; }
    lift(e.code);
    if (e.code === 'Space' && !inText(e)) e.preventDefault(); // or a focused button is pressed too
    if (e.key === 'Meta') releaseAll(); // macOS drops key-ups while Command is down
    else release(e.code);
  });
  const leave = () => { releaseNotes(); for (const code of [...fingers]) lift(code); auto.lift(); }; // key-ups go elsewhere from here on
  addEventListener('blur', leave);
  document.addEventListener('visibilitychange', () => { if (document.hidden) leave(); });
  $('typing').addEventListener('click', () => {
    ui.typing = !ui.typing;
    if (!ui.typing) leave();
    $('typing').setAttribute('aria-checked', ui.typing);
    document.body.classList.toggle('typing', ui.typing);
    drawPiano(); drawHands();
  });
  $('oct-down').onclick = () => setOctave(ui.octave - 1);
  $('oct-up').onclick = () => setOctave(ui.octave + 1);
  $('vel-down').onclick = () => setVelocity(ui.velocity - 10);
  $('vel-up').onclick = () => setVelocity(ui.velocity + 10);

  // MIDI keyboards
  /* A controller of a MIDI keyboard: the pedal and the mod wheel, and the faders and knobs that send volume (7) and pan (10). */
  function turned(n, v) {
    if (mastering.on) return;
    const s = strip();
    if (n === 64) control('sustain', +(v >= 64));
    else if (n === 1) control('mod', v / 127);
    else if (n === 120 || n === 123) releaseNotes();
    else if (n === 121) letGo();
    else if (s && n === 7) s.setStrip({volume: DAW.toVal(DAW.VOLUME, v / 127)});
    else if (s && n === 10) {
      const to = (v - 64) / (v > 64 ? 63 : 64), {left, right} = s.strip, by = clamp(to - (left + right) / 2, -1 - Math.min(left, right), 1 - Math.max(left, right));
      s.setStrip(s.strip.stereo ? {left: left + by, right: right + by} : {pan: to});
    }
    if (s && (n === 7 || n === 10)) { auto.news.add(s); save(); }
  }
  $('hardware').addEventListener('click', async () => {
    const b = $('hardware');
    if (!navigator.requestMIDIAccess) return say('This browser has no MIDI support. Open the page in Chrome, Edge or Firefox.');
    try {
      const access = await navigator.requestMIDIAccess();
      const listen = () => {
        const inputs = [...access.inputs.values()];
        for (const i of inputs) i.onmidimessage = m => {
          const [status, note, vel] = m.data, kind = status & 0xf0, id = `${i.id}:${status & 15}:${note}`;
          if (kind === 0x90 && vel) press(id, note, vel);
          else if (kind === 0x80 || kind === 0x90) release(id);
          else if (kind === 0xe0) control('bend', ((vel << 7 | note) - 8192) / (vel > 63 ? 8191 : 8192) * ui.bend);
          else if (kind === 0xb0) turned(note, vel);
        };
        b.textContent = inputs.length ? `MIDI: ${inputs.map(i => i.name).join(', ')}` : 'Plug in a MIDI keyboard';
      };
      access.onstatechange = listen;
      listen();
    } catch { say('This window is not allowed to use MIDI keyboards.'); }
  });
  if ((document.permissionsPolicy ?? document.featurePolicy)?.allowsFeature('midi') === false) $('hardware').hidden = true;

  // ---------- piano
  const keys = new Map();
  let shownKeys = 0;
  function drawPiano() {
    const wide = $('piano').clientWidth, count = wide < 560 ? 13 : 25; // one octave on phones, two otherwise
    shownKeys = wide;
    keys.clear();
    $('oct').textContent = `From ${noteName(base())}`;
    const whites = [], blacks = [], total = count === 13 ? 8 : 15;
    for (let i = 0; i < count; i++) {
      const n = base() + i, black = noteName(n).includes('♯');
      if (n > 127) break;
      const k = h('div', {className: black ? 'black' : 'white', 'data-note': n}, ui.typing && FACES[i] ? h('kbd', {}, FACES[i]) : null, i % 12 === 0 ? h('span', {}, noteName(n)) : null);
      if (black) k.style.left = `${whites.length / total * 100}%`;
      (black ? blacks : whites).push(k);
      keys.set(n, k);
    }
    $('piano').style.setProperty('--n', total);
    $('piano').replaceChildren(...whites, ...blacks);
    light();
  }
  function light() {
    const on = new Set([...down.values()].map(d => d.note));
    for (const [n, k] of keys) k.classList.toggle('on', on.has(n));
  }
  const under = e => { const n = document.elementFromPoint(e.clientX, e.clientY)?.closest('[data-note]')?.dataset.note; return n === undefined ? null : +n; };
  $('piano').addEventListener('pointerdown', e => {
    if (e.button) return;
    e.preventDefault();
    const n = under(e);
    if (n !== null) press('p' + e.pointerId, n);
  });
  addEventListener('pointermove', e => {
    const id = 'p' + e.pointerId, d = down.get(id);
    if (!d) return;
    const n = under(e);
    if (n !== null && n !== d.note) press(id, n);
  });
  for (const n of ['pointerup', 'pointercancel']) addEventListener(n, e => release('p' + e.pointerId));

  // ---------- output, scope and meter
  /* The master volume is kept as a gain. The slider in the header and the fader in the Mixer share the faders' scale. */
  const {VOLUME} = DAW;
  const setMaster = v => {
    if (mastering.on) { mastering.setVolume(v); mastering.keep(); showMaster(); return; }
    const {main} = engine, was = main.strip.volume, now = DAW.levelOf(v);
    ui.master = project.volume = v;
    main.strip.volume = now;
    main.place();
    if (was !== now) DAW.turned(main, [['volume', was]]);
    showMaster();
    mixer.dirty = true;
  };
  function showMaster() {
    const level = live().engine.main.strip.volume;
    $('master').value = DAW.toPos(VOLUME, Math.min(level, VOLUME.max));
    $('master').setAttribute('aria-valuetext', DAW.format(VOLUME, level));
  }
  $('master').addEventListener('input', e => { const v = DAW.toVal(VOLUME, +e.target.value); setMaster(v <= -60 ? 0 : 10 ** (v / 20)); save(); });
  setMaster(ui.master);

  function fit(c) {
    const r = devicePixelRatio, w = Math.round(c.clientWidth * r), hh = Math.round(c.clientHeight * r);
    if (c.width !== w || c.height !== hh) { c.width = w; c.height = hh; }
    return c.getContext('2d');
  }
  const buf = new Float32Array(2048), out = new Float32Array(1024), bar = $('meter').firstElementChild;
  let shown = 0, hot = 0;
  function scope() {
    const g = fit($('scope')), {width: W, height: H} = $('scope');
    if (strip()) strip().analyser.getFloatTimeDomainData(buf); else buf.fill(0);
    // start at a rising edge so a steady note stands still
    let z = 0, big = 0;
    for (let i = 0; i < 1024; i++) big = Math.max(big, Math.abs(buf[i]));
    for (let i = 1; i < 1024; i++) if (buf[i - 1] < 0 && buf[i] >= 0) { z = i; break; }
    g.clearRect(0, 0, W, H);
    g.fillStyle = 'rgba(255,255,255,.13)';
    for (let i = 1; i < 10; i++) g.fillRect(Math.round(W * i / 10), 0, 1, H);
    for (let i = 1; i < 4; i++) g.fillRect(0, Math.round(H * i / 4), W, 1);
    const zoom = Math.min(3, .8 / Math.max(big, .01));
    g.beginPath();
    for (let i = 0; i < 1024; i++) g.lineTo(i / 1023 * W, H / 2 - buf[z + i] * zoom * H * .5);
    g.strokeStyle = getComputedStyle($('panel')).getPropertyValue('--trace');
    g.lineWidth = 2.5 * devicePixelRatio; g.lineJoin = 'round';
    g.stroke();
    if (channel()?.type === 'audio') deck?.();
  }
  const write = (id, text) => { if ($(id).textContent !== `${text}`) $(id).textContent = text; };
  /* The same for the big numbers, with a cell for each figure so that they keep still. */
  const figures = (id, text) => {
    const el = $(id), all = `${text}`;
    if (el.textContent === all && el.classList.contains('figures')) return;
    el.classList.add('figures');
    while (el.children.length > all.length) el.lastChild.remove();
    if (!el.children.length) el.textContent = '';
    [...all].forEach((c, i) => { const cell = el.children[i] ?? el.appendChild(h('i')); if (cell.textContent !== c) { cell.textContent = c; cell.className = (/\d/.test(c) ? '' : 'dot') + (i >= all.indexOf('.') && all.includes('.') ? ' light' : ''); } });
  };
  // canvases do not wait for the font by themselves
  const redraw = () => { if (mastering.on) song.redraw(); timeline.dirty = roll.dirty = true; open?.view.sync(); };
  document.fonts?.load(`500 12px ${DAW.FONT}`).then(redraw, () => {});
  for (const [on, what] of [[matchMedia('(prefers-color-scheme: dark)'), 'change'], [window, 'resize']]) on.addEventListener(what, redraw); // the colors in the pictures change with the look
  let countingIn = false; // the moment before any sound can start is no count-in
  /* Recording must not wait for the window to be drawn, which stops while it is out of sight. */
  setInterval(() => { transport.listen(); auto.check(); if (mastering.on) mastering.desk.auto.check(); }, 25);
  /* All that moves while the mix is open. */
  function drawMix(now) {
    follow(now);
    if (play.on) play.frame(); else timeline.frame();
    open?.view.frame();
    if (seen() === 'mixer') mixer.frame();
    if (seen() === 'notes') roll.frame();
    placementFrame();
    if (!play.on) for (const [d, r] of timeline.drums) {
      d.analyser.getFloatTimeDomainData(buf);
      let m = 0;
      for (let i = 1024; i < 2048; i++) m = Math.max(m, Math.abs(buf[i]));
      r.peak = Math.max(m, (r.peak ?? 0) * .9);
      const tall = Math.round(clamp((20 * Math.log10(r.peak + 1e-5) + 48) / 48, 0, 1) * 24);
      if (tall !== r.shown) { r.shown = tall; r.level.style.height = tall / .24 + '%'; }
    }
    if (!play.on) for (const r of timeline.rows.values()) {
      r.channel.analyser.getFloatTimeDomainData(buf);
      let m = 0;
      for (let i = 1024; i < 2048; i++) m = Math.max(m, Math.abs(buf[i]));
      r.peak = Math.max(m, (r.peak ?? 0) * .9);
      r.level.style.height = clamp((20 * Math.log10(r.peak + 1e-5) + 48) / 48, 0, 1) * 100 + '%';
    }
    if (seen() === 'sound') { if (channel()?.type !== 'drums') { scope(); synths.frame(); } }
  }
  function frame(now) {
    const {engine, transport, project} = live();
    for (const s of engine.strips) s.sense();
    if (mastering.on) song.frame(now); else drawMix(now);
    const at = transport.heard, {bar: barNo, beat, span} = project.meter.where(at), {counting} = transport;
    countingIn = counting > .2 || countingIn && counting > 0;
    const left = countingIn ? counting : 0;
    figures('time', DAW.clock(at));
    figures('bar', left ? clamp(span.beats + 1 - Math.ceil(left / span.beat), 1, span.beats) : barNo + 1);
    figures('beat', left ? '' : beat + 1);
    if ($('signature').textContent !== `${span.beats}/${span.unit}`) $('signature').replaceChildren(`${span.beats}`, h('i', {className: 'light'}, `/${span.unit}`));
    if ($('hud').classList.contains('counting') !== !!left) { $('hud').classList.toggle('counting', !!left); $('bar').previousElementSibling.textContent = left ? 'Count-in' : 'Bar'; }
    engine.analyser.getFloatTimeDomainData(out);
    let peak = 0;
    for (const x of out) peak = Math.max(peak, Math.abs(x));
    shown = Math.max(peak, shown * .9);
    if (peak >= 1) hot = 45; else if (hot) hot--;
    bar.style.transform = `scaleX(${clamp((20 * Math.log10(shown + 1e-5) + 48) / 48, 0, 1).toFixed(3)})`;
    $('meter').classList.toggle('hot', hot > 0);
    requestAnimationFrame(frame);
  }
  addEventListener('resize', () => { if ($('piano').clientWidth !== shownKeys) drawPiano(); });

  // ---------- panel height
  /* The sound panel and the effects panel each keep their own height. */
  const PANELS = {sound: ['panel', '--panel', 'panel'], notes: ['rollPanel', '--roll-panel', 'roll'], mixer: ['mixPanel', '--mix-panel', 'mixer'], play: ['playPanel', '--play-panel', 'play-panel'], effects: ['fxPanel', '--fx-panel', 'effects'], master: ['fxPanel', '--fx-panel', 'effects']};
  const size = v => {
    const room = innerHeight - $('timeline').getBoundingClientRect().top - $('shelf').offsetHeight - document.querySelector('footer').offsetHeight - 170;
    const [key, prop] = PANELS[seen()];
    ui[key] = clamp(v, 90, Math.max(90, room));
    document.body.style.setProperty(prop, ui[key] + 'px');
  };
  const tall = () => $(PANELS[seen()][2]).offsetHeight;
  let grip = null;
  $('sizer').addEventListener('pointerdown', e => { $('sizer').setPointerCapture(e.pointerId); grip = {y: e.clientY, v: tall()}; });
  $('sizer').addEventListener('pointermove', e => { if (grip) size(grip.v + grip.y - e.clientY); });
  for (const n of ['pointerup', 'pointercancel']) $('sizer').addEventListener(n, () => { grip = null; save(); });
  $('sizer').addEventListener('keydown', e => { const d = {ArrowUp: 24, ArrowDown: -24}[e.key]; if (d) { e.preventDefault(); size(tall() + d); save(); } });
  for (const [key, prop] of Object.values(PANELS)) if (ui[key]) document.body.style.setProperty(prop, ui[key] + 'px');

  // ---------- start
  /* Turns what the first version saved (four channels, no timeline) into a project. */
  const upgrade = () => ({bpm: 120, channels: first.channels.map((c, i) => ({
    id: DAW.uid(), name: `Channel ${i + 1}`, type: c.type, strip: {}, clips: [],
    sources: Object.fromEntries(Object.entries(c.sources ?? {}).map(([t, s]) => [t, t === 'audio' ? {...s, fileId: 'clip-' + i} : s]))
  }))});
  (async () => {
    const old = await DAW.files.get('project');
    try {
      if (old) { project.fromJSON(old); project.sweep(old); DAW.sweepSounds(project, old, JSON.stringify(mine)); project.pool.sweepReels(JSON.stringify(old)); }
      else if (first.channels) project.fromJSON(upgrade());
    } catch (e) { console.error(e); say('The saved project could not be opened, so this is a new one.'); }
    if (!project.channels.length && !old) for (const t of ORDER) project.addChannel(t);
    if (!project.strip(ui.channel)) ui.channel = strip()?.id ?? '';
    for (const k of ['stage', 'stagePanel', 'cues']) delete ui[k]; // the Stage, which is gone
    if (ui.view === 'space') ui.field = true; // the Field had a tab of its own
    if (!(ui.view in VIEWS) || ui.view === 'master') ui.view = 'effects'; else if (ui.view === 'play') ui.view = 'sound';
    if (strip()?.type === 'bus' && ui.view === 'notes' || ui.view === 'effects' && strip()?.mix && strip().effects.length === 1) ui.view = 'sound';
    setMaster(project.volume);
    files.draw();
    $('bpm').value = project.bpm;
    $('empty').hidden = !!project.clips.length;
    timeline.build(); timeline.globals.show(ui.project); showLanes(!!ui.lanes); timeline.zoomRows(ui.row); render(); showLoop(); editButtons(); states();
    setVelocity(ui.velocity);
    drawPiano(); drawHands();
    ui.main ??= ui.mix ? 'field' : 'tracks'; delete ui.mix; // there were only two before
    mainView(ui.main);
    ready = true;
    await DAW.midiBank.restore();
    DAW.desktop.start();
    requestAnimationFrame(frame);
    if (ui.mastering && ui.mastering === project.id && project.mastering) await song.enter();
    mastering.sweep();
    DAW.limiter.onway = way => loads.tell(way ? '' : 'The Maximizer answers a moment late here, since this window does not run sound code beside the page.');
  })();
  addEventListener('pagehide', () => { ui.pps = timeline.pps; ui.row = timeline.row; keep(UI, ui); });
}
