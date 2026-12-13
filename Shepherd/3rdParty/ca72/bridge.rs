// Shepherd's C interface to the upstream circuit voice.

#[path = "src/lib.rs"]
mod circuit;
pub use circuit::*;

use tuning::Range;
use voice::{Quality, Voice, Waveform};

#[unsafe(no_mangle)]
pub extern "C" fn shepherd_ca72_create(rate: f64) -> *mut Voice {
    let mut voice = Voice::prototype(rate);
    voice.panel.quality = Quality::Potato;
    voice.panel.osc[1].on = true;
    voice.panel.osc[1].range = Range::R16;
    Box::into_raw(Box::new(voice))
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_destroy(voice: *mut Voice) {
    // The pointer was returned by create and is retired by Shepherd's plugin slot.
    drop(unsafe { Box::from_raw(voice) });
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_configure(voice: *mut Voice, controls: *const f32) {
    // Shepherd supplies eight controls in plugin parameter order.
    let panel = &mut unsafe { &mut *voice }.panel;
    let [cutoff, resonance, contour, attack, decay, sustain, oscillator2, waveform] =
        unsafe { *controls.cast::<[f32; 8]>() }.map(f64::from);
    panel.cutoff = cutoff;
    panel.emphasis = resonance;
    panel.contour_amount = contour;
    panel.loudness_contour.attack = attack;
    panel.loudness_contour.decay = decay;
    panel.loudness_contour.sustain = sustain;
    panel.osc[1].volume = oscillator2;
    panel.osc[1].on = oscillator2 > 0.0;
    panel.osc[0].waveform = match (waveform * 3.0).round() as u8 {
        0 => Waveform::Triangle,
        2 => Waveform::Square,
        3 => Waveform::NarrowRectangle,
        _ => Waveform::Sawtooth,
    };
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_note(voice: *mut Voice, note: i32, on: bool) {
    unsafe { &mut *voice }.note(note, on);
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_bend(voice: *mut Voice, bend: f64) {
    unsafe { &mut *voice }.panel.pitch_wheel = bend;
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn shepherd_ca72_render(voice: *mut Voice, output: *mut f32, count: usize) {
    // The host gives us a writable mono buffer of count samples.
    let voice = unsafe { &mut *voice };
    for sample in unsafe { std::slice::from_raw_parts_mut(output, count) } {
        let signal = voice.tick() * 0.15;
        *sample = if signal.is_finite() { signal as f32 } else { 0.0 };
    }
}
