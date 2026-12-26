'use strict';
/* Waveform: one oscillator, one volume envelope. */
{
  const SHAPES = [['sine', 'Sine'], ['triangle', 'Triangle'], ['sawtooth', 'Sawtooth'], ['ramp', 'Falling saw'],
    ['square', 'Square'], ['pulse', 'Pulse'], ['white', 'White noise'], ['pink', 'Pink noise']];
  const noisy = p => p.shape === 'white' || p.shape === 'pink';
  const s = (id, label, def, max) => ({id, label, group: 'Volume envelope', def, min: .001, max, curve: 'log', unit: 's'});
  const P = (cat, name, params) => ({cat, name, params});

  class WaveformSource extends DAW.SoundSource {
    static type = 'waveform';
    static label = 'Waveform';
    static short = 'Wave';
    static about = 'One plain oscillator with a volume envelope, for chip sounds, simple plucks and sub tones. Light on the computer.';
    static schema = [
      {id: 'shape', label: 'Shape', group: 'Shape', def: 'sine', options: SHAPES, draw: true},
      {id: 'width', label: 'Pulse width', group: 'Pitch', def: .25, min: .05, max: .95, unit: '%', when: p => p.shape === 'pulse'},
      {id: 'octave', label: 'Octave', group: 'Pitch', def: 0, min: -3, max: 3, step: 1, bipolar: true},
      {id: 'semi', label: 'Semitones', group: 'Pitch', def: 0, min: -12, max: 12, step: 1, bipolar: true},
      {id: 'fine', label: 'Fine', group: 'Pitch', def: 0, min: -50, max: 50, step: 1, unit: 'ct', bipolar: true},
      s('attack', 'Attack', .005, 5), s('decay', 'Decay', .2, 5),
      {id: 'sustain', label: 'Sustain', group: 'Volume envelope', def: .8, min: 0, max: 1, unit: '%'},
      s('release', 'Release', .12, 8),
      {id: 'level', label: 'Level', group: 'Output', def: .8, min: 0, max: 1.5, unit: '%'}
    ];
    static presets = [
      P('Plain', 'Sine', {shape: 'sine'}), P('Plain', 'Triangle', {shape: 'triangle'}),
      P('Plain', 'Sawtooth', {shape: 'sawtooth'}), P('Plain', 'Square', {shape: 'square'}),
      P('Shaped', 'Test tone', {shape: 'sine', attack: .01, sustain: 1, release: .02}),
      P('Shaped', 'Chip lead', {shape: 'pulse', width: .25, attack: .001, decay: .15, sustain: .6, release: .04}),
      P('Shaped', 'Soft swell', {shape: 'triangle', attack: .8, sustain: 1, release: 1.5}),
      P('Shaped', 'Saw pluck', {shape: 'sawtooth', attack: .001, decay: .45, sustain: 0, release: .2}),
      P('Shaped', 'Low hum', {shape: 'square', octave: -2, attack: .05, sustain: 1, release: .2}),
      P('Shaped', 'Hi-hat tick', {shape: 'white', octave: 1, attack: .001, decay: .07, sustain: 0, release: .03}),
      P('Shaped', 'Surf', {shape: 'pink', attack: 1.8, sustain: .7, release: 3})
    ];
    get patch() {
      const p = this.params, noise = noisy(p);
      return {...DAW.synthDefaults, filterType: 'off', unison: 1, sub: 0,
        oscAShape: noise ? 'sine' : p.shape, oscALevel: noise ? 0 : 1, oscAWidth: p.width,
        oscAOct: p.octave, oscASemi: p.semi, oscAFine: p.fine,
        noise: noise ? .7 : 0, noiseColor: p.shape, noiseTrack: true,
        attack: p.attack, decay: p.decay, sustain: p.sustain, release: p.release};
    }
    apply(id) {
      super.apply(id);
      if (id === 'shape') this.panic(); // noise and pitched shapes use different players
      const patch = this.patch;
      for (const v of this.voices) v.tweak(patch);
    }
    startVoice(note, velocity, t) {
      const p = this.params, shift = noisy(p) ? p.octave * 12 + p.semi + p.fine / 100 : 0;
      return new DAW.Voice(this.ctx, this.output, this.patch, note + shift, velocity, t);
    }
  }
  DAW.register(WaveformSource);
}
