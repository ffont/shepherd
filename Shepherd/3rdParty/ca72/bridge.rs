// Shepherd's C interface to the upstream circuit voice.

#[path = "src/lib.rs"]
mod circuit;
pub use circuit::*;

use tuning::Range;
use freq_dial::{Law, Pot};
use vcf::FilterMode;
use voice::{Jacks, Priority, Quality, Voice, Waveform};

/// One voice of Shepherd's instrument: the circuit and its offsets (ENTROPY's and the unison's).
pub struct ShepherdVoice {
    voice: Voice,
    jacks: Jacks,
}

#[unsafe(no_mangle)]
pub extern "C" fn shepherd_ca72_create(rate: f64, seed: u64) -> *mut ShepherdVoice {
    let mut voice = Voice::prototype(rate);
    voice.panel.quality = Quality::Potato;
    voice.set_seed(seed);
    voice.start_oscillators_at((seed % 97) as f64 / 97.0);
    Box::into_raw(Box::new(ShepherdVoice { voice, jacks: Jacks::default() }))
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_destroy(voice: *mut ShepherdVoice) {
    // The pointer was returned by create and is retired by Shepherd's plugin slot.
    drop(unsafe { Box::from_raw(voice) });
}

/// The voice's offsets: each oscillator's cents and the cutoff's octaves.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_offsets(voice: *mut ShepherdVoice, cents: f64, cutoff: f64) {
    let jacks = &mut unsafe { &mut *voice }.jacks;
    jacks.detune = [cents; 3];
    jacks.cutoff = cutoff;
}

/// DRIVE (1: the circuit) and the quality mode (0 the cheapest, 1 high fidelity, 2 no compromises).
#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_engine(voice: *mut ShepherdVoice, drive: f64, quality: i32) {
    let voice = &mut unsafe { &mut *voice }.voice;
    voice.set_drive(drive.max(1.0));
    voice.panel.quality = match quality {
        2 => Quality::NoCompromises,
        1 => Quality::HighFidelity,
        _ => Quality::Potato,
    };
}

/// Whether the voice is quiet and nothing in it moves (no key held, its loudness contour down).
#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_idle(voice: *const ShepherdVoice) -> bool {
    let voice = &unsafe { &*voice }.voice;
    voice.slow_state().is_some() && voice.envelopes().1.abs() < 1e-4
}

/// The number of controls Shepherd supplies to configure.
pub const CONTROLS: usize = 40;

#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_configure(voice: *mut ShepherdVoice, controls: *const f32) {
    // Shepherd supplies its controls in plugin parameter order, each 0..1 (choices as their
    // index over the number of choices less one).
    let panel = &mut unsafe { &mut *voice }.voice.panel;
    let c = unsafe { *controls.cast::<[f32; CONTROLS]>() }.map(f64::from);
    let pick = |value: f64, count: usize| (value * (count - 1) as f64).round() as usize;
    let on = |value: f64| value >= 0.5;
    let range = |value: f64| match pick(value, 6) {
        0 => Range::Lo,
        1 => Range::R32,
        2 => Range::R16,
        3 => Range::R8,
        4 => Range::R4,
        _ => Range::R2,
    };
    let shape = |value: f64| match pick(value, 6) {
        0 => Waveform::Triangle,
        1 => Waveform::SharkTooth,
        2 => Waveform::Sawtooth,
        3 => Waveform::Square,
        4 => Waveform::WideRectangle,
        _ => Waveform::NarrowRectangle,
    };
    // Controllers
    panel.tune = 2.0 * c[0] - 1.0;
    panel.glide = c[1];
    panel.glide_on = c[1] > 0.0;
    panel.decay = on(c[2]);
    panel.mod_mix = c[3];
    panel.osc_mod = on(c[4]);
    panel.osc3_control = on(c[5]);
    // Oscillator bank (FREQUENCY knobs a semitone a mark, -7.5..+7.5)
    panel.osc[0].range = range(c[6]);
    panel.osc[0].waveform = shape(c[7]);
    panel.osc[1].range = range(c[8]);
    panel.osc[1].freq = Pot::Two.wiper_at(Law::Semitones, c[9]);
    panel.osc[1].waveform = shape(c[10]);
    panel.osc[2].range = range(c[11]);
    panel.osc[2].freq = Pot::Three.wiper_at(Law::Semitones, c[12]);
    panel.osc[2].waveform = shape(c[13]);
    // Mixer
    for n in 0..3 {
        panel.osc[n].volume = c[14 + 2 * n];
        panel.osc[n].on = on(c[15 + 2 * n]);
    }
    panel.noise_volume = c[20];
    panel.noise_on = on(c[21]);
    panel.noise_pink = on(c[22]);
    // Modifiers
    panel.cutoff = c[23];
    panel.emphasis = c[24];
    panel.contour_amount = c[25];
    panel.filter_poles = 1 + pick(c[26], 4) as u8;
    panel.filter_mode = match pick(c[27], 3) {
        0 => FilterMode::Lo,
        1 => FilterMode::Band,
        _ => FilterMode::High,
    };
    panel.filter_contour.attack = c[28];
    panel.filter_contour.decay = c[29];
    panel.filter_contour.sustain = c[30];
    panel.filter_mod = on(c[31]);
    panel.keyboard_control_1 = on(c[32]);
    panel.keyboard_control_2 = on(c[33]);
    panel.loudness_contour.attack = c[34];
    panel.loudness_contour.decay = c[35];
    panel.loudness_contour.sustain = c[36];
    // Output (37, the volume, is Shepherd's) and the keyboard
    panel.priority = match pick(c[38], 3) {
        0 => Priority::Low,
        1 => Priority::Last,
        _ => Priority::High,
    };
    panel.retrigger = on(c[39]);
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_mod_wheel(voice: *mut ShepherdVoice, value: f64) {
    unsafe { &mut *voice }.voice.panel.mod_wheel = value.clamp(0.0, 1.0);
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_note(voice: *mut ShepherdVoice, note: i32, on: bool) {
    unsafe { &mut *voice }.voice.note(note, on);
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_bend(voice: *mut ShepherdVoice, bend: f64) {
    unsafe { &mut *voice }.voice.panel.pitch_wheel = bend;
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_render(voice: *mut ShepherdVoice, output: *mut f32, count: usize) {
    // The host gives us a writable mono buffer of count samples.
    let ShepherdVoice { voice, jacks } = unsafe { &mut *voice };
    for sample in unsafe { std::slice::from_raw_parts_mut(output, count) } {
        let signal = voice.tick_jacks(jacks) * 0.15;
        *sample = if signal.is_finite() { signal as f32 } else { 0.0 };
    }
}
