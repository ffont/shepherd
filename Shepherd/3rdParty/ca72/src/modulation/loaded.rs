// SPDX-License-Identifier: Apache-2.0
//! Board 3, circuit 15. Reduce the passive networks at SUM and MOD. The
//! remaining unknown is Q7's intrinsic emitter-base voltage. R60 still loads
//! the output even when Q7 cuts off, and R38/C14 retains its charge.

use super::{Circuit, GND, LineLoads, NoConvergence, Part, Q2N3392, Q2N4058};
use std::sync::OnceLock;

const R60: f64 = 91e3;
const R38: f64 = 390.0;
const C14: f64 = 22e-9;
const R42: f64 = 6200.0;
const VT: f64 = crate::devices::K_OVER_Q * (25.0 + 273.15);

// Q17 collector and Q18 base currents against the Thevenin voltage at
// SUM. Its resistance varies only from 19.10 to 19.99 k over MIX. Refer
// deviations from the middle to the input at the actual base current.
const R_REF: f64 = 19_550.0;
const V_REF: f64 = 9.35;
const SCALE: f64 = 4000.0;
const MID: usize = 1200;
type Pair = [f64; 2];

pub(super) fn pair_table() -> Result<&'static [Pair], NoConvergence> {
    static TABLE: OnceLock<Result<Vec<Pair>, NoConvergence>> = OnceLock::new();
    TABLE
        .get_or_init(|| {
            let (vp, vn, drive, bias, sum, ne, collector) = (1, 2, 3, 4, 5, 6, 7);
            let mut c = Circuit::new(8, 5);
            c.set(vp, 10.0);
            c.set(vn, -10.0);
            c.set(bias, V_REF);
            c.set(ne, -0.6);
            c.set(collector, V_REF);
            c.add(Part::Resistor {
                a: drive,
                b: sum,
                r: R_REF,
            });
            c.add(Part::Resistor {
                a: ne,
                b: vn,
                r: 43e3,
            });
            // A one-ohm sense resistor at Q17's collector.
            c.add(Part::Resistor {
                a: bias,
                b: collector,
                r: 1.0,
            });
            c.add_bjt(vp, sum, ne, &Q2N3392, 25.0, false);
            c.add_bjt(collector, GND, ne, &Q2N3392, 25.0, false);
            (0..=2 * MID)
                .map(|k| {
                    let u = (k as f64 - MID as f64) / SCALE;
                    c.set(drive, u);
                    c.dc()?;
                    Ok([V_REF - c.v(collector), (u - c.v(sum)) / R_REF])
                })
                .collect()
        })
        .as_deref()
        .map_err(|e| *e)
}

#[derive(Clone, Copy, Debug)]
struct Network {
    // SUM's open voltage is drive + feedback * amp.
    drive: f64,
    resistance: f64,
    feedback: f64,
    // Collector load current is g * amp - i - drive / R60 + feedback * Ib18.
    g: f64,
    i: f64,
    // MOD is gain * amp + offset.
    gain: f64,
    offset: f64,
}

pub(super) fn bounded(v: f64, lo: f64, hi: f64) -> f64 {
    if v.is_nan() || v.is_subnormal() {
        0.0
    } else {
        v
    }
    .clamp(lo, hi)
}

impl Network {
    fn new(mix: f64, noise: f64, osc: f64, wheel: f64, loads: &LineLoads) -> Self {
        let arm = |p: f64| {
            let r = (25e3 * p).max(1e-3);
            let share = r / (24e3 + r);
            let g = 1.0 / (43e3 + 24e3 * share);
            (g, share * g)
        };
        let m = bounded(mix, 0.0, 1.0);
        let (ga, a) = arm(m);
        let (gb, b) = arm(1.0 - m);
        let resistance = 1.0 / (ga + gb + 1.0 / R60);
        let feedback = resistance / R60;
        let drive = resistance * (a * bounded(noise, -10.0, 10.0) + b * bounded(osc, -10.0, 10.0));
        let mut gl = 1.0 / bounded(wheel, 0.1, 50e3);
        let mut il = 0.0;
        if loads.osc_mod {
            gl += 3.0 / 51.1e3 + 1.0 / 33e3;
            il += -5.0 * 3.0 / 51.1e3 + 10.0 / 33e3;
        }
        if loads.filter_mod {
            gl += 1.0 / 33e3;
            il += bounded(loads.filter_node, -10.0, 10.0) / 33e3;
        }
        let gain = 1.0 / (1.0 + 1e3 * gl);
        let offset = 1e3 * gain * il;
        let g = 1.0 / 10e3 + (1.0 - gain) / 1e3 + (1.0 - feedback) / R60;
        let i = -10.0 / 10e3 + offset / 1e3;
        Self {
            drive,
            resistance,
            feedback,
            g,
            i,
            gain,
            offset,
        }
    }

    // Return the imbalance at Q17's collector, its slope, the drop
    // across R42 and the amplifier output.
    #[inline]
    fn residual(&self, table: &[Pair], v: f64, h: f64, gc: f64) -> (f64, f64, f64, f64) {
        // Q7 in forward operation. At fixed intrinsic Veb its collector
        // current is affine in output voltage, including the Early effect.
        let q = Q2N4058;
        let f = q.is * (crate::ulp::exp(v / VT) - 1.0).max(0.0);
        let ib = f / q.bf + q.ise * (crate::ulp::exp(v / (q.ne * VT)) - 1.0).max(0.0);
        let t = f / (0.5 + (0.25 + f / q.ikf).sqrt());
        let go = t / (q.vaf + (q.rc + q.re) * t);
        let ic0 = go * (q.vaf + 10.0 - v - q.re * ib);
        let r = 1.0 / (self.g + go);
        let open = (ic0 + self.i + self.drive / R60) * r;

        let u = self.drive + self.feedback * open;
        let lookup = |u: f64, column: usize| {
            let x = (MID as f64 + u * SCALE).clamp(0.0, (2 * MID) as f64);
            let j = (x as usize).min(2 * MID - 1);
            let a = table[j][column];
            let diff = table[j + 1][column] - a;
            (a + diff * (x - j as f64), diff * SCALE)
        };
        let (base, _) = lookup(u, 1);
        let amp = open - r * self.feedback * base;
        let drop = v + q.rb * ib + q.re * (ib + ic0 - go * amp);
        // First-order shifts of the pair's input for source resistance
        // and Q17's Early effect. Evaluate at the loaded collector voltage.
        let delta =
            (R_REF - self.resistance) * base + VT * (drop - (10.0 - V_REF)) / (Q2N3392.vaf + V_REF);
        let (ic, slope) = lookup(self.drive + self.feedback * amp + delta, 0);
        let current = drop / R42 + ib + gc * (drop - h) - ic;
        // Approximate Newton slope only. Always check the actual residual.
        let gm = (ic0 - go * amp) / VT / (1.0 + t / q.ikf);
        let deriv = (1.0 / R42 + gc) * (1.0 + q.re * gm + q.rb * ib / VT) + ib / VT
            - slope * self.feedback * r * gm;
        (current, deriv, drop, amp)
    }
}

#[derive(Clone, Debug, Default)]
pub(super) struct State {
    v: f64,            // Q7 intrinsic Veb, Newton warm start
    cap: f64,          // 10 V - V(n38)
    current: f64,      // through R38 from n38 towards Q7
    last: Option<f64>, // previous drive at SUM, absent while disconnected
}

impl State {
    pub(super) fn step(
        &mut self,
        table: &[Pair],
        rate: f64,
        mix: f64,
        inputs: [f64; 2],
        wheel: f64,
        loads: &LineLoads,
    ) -> f64 {
        let mut net = Network::new(mix, inputs[0], inputs[1], wheel, loads);
        let drive = net.drive;
        // Start at DC. At the lower audio rates resolve the knee twice
        // per sample, with a linear ramp between consecutive input drives.
        let rate = bounded(rate, 8_000.0, 768_000.0);
        let twice = rate < 88_200.0;
        let rc = (if twice { 0.25 } else { 0.5 }) / (C14 * rate);
        let amp = if let Some(prev) = self.last.replace(drive) {
            if twice {
                net.drive = 0.5 * (prev + drive);
                self.solve(table, &net, rc);
                net.drive = drive;
            }
            self.solve(table, &net, rc)
        } else {
            self.solve(table, &net, 0.0)
        };
        net.offset + amp * net.gain
    }

    fn solve(&mut self, table: &[Pair], net: &Network, rc: f64) -> f64 {
        // Trapezoidal companion of C14 in series with R38. Both voltages
        // are drops from the positive rail. At DC the capacitor is open.
        let h = self.cap + rc * self.current;
        let gc = if rc == 0.0 { 0.0 } else { 1.0 / (R38 + rc) };
        let mut v = if rc == 0.0 { 0.665 } else { self.v };
        let (mut lo, mut hi) = (-0.1, 0.76);
        // Warm Newton inside a bracket, then enough pure bisections
        // to resolve a full-scale step to better than 1e-11 V.
        for iter in 0..48 {
            let (f, d, drop, out) = net.residual(table, v, h, gc);
            if f.abs() < 1e-11 || hi - lo < 1e-11 {
                self.v = v;
                self.current = gc * (drop - h);
                self.cap = drop - R38 * self.current;
                return out.clamp(-10.0, 10.0);
            }
            if f > 0.0 {
                hi = v;
            } else {
                lo = v;
            }
            let next = v - f / d;
            v = if iter < 10 && next > lo && next < hi {
                next
            } else {
                (lo + hi) * 0.5
            };
        }
        crate::unconverged::note(crate::unconverged::Solver::Junctions);
        0.0
    }
}
