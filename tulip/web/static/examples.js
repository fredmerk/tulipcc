// Bundled musical entry points.
const example_snippets = [{
    't':'music',
    'd':"Run a drum machine",
    'c':`
tulip.run('drums')
`},{
    't':'music',
    'd':"Set up a MIDI channel to play a piano",
    'c':`
import midi, synth
midi.config.reset()
midi.config.add_synth(synth.PatchSynth(num_voices=6, patch=256))
# Now set your MIDI device on this page and play a note!
`}];
