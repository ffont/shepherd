//! Board 4's filter (circuit No. 6) in real time, derived from its circuit
//! (docs/circuit/board4.md). Figure 9-11's reference designators.
//!
//! - **Control**: the control node is a passive sum of the front panel's resistors against
//!   the SCALE network (R49, R70) and Q26's base current; Q26 (PNP) and Q28 (NPN) make the
//!   ladder's current, exponential in the node's voltage ([`FilterExpo`]).
//! - **Ladder**: from the transistors' exponential law and each node's current balance, the
//!   differential voltage x_k across stage k's capacitor obeys
//!   2C dx_1/dt = -E1 (tanh(D / 2Vt) + tanh(x_1 / 2Vt)) (D: the input pair's base
//!   difference) and 2C dx_k/dt = Ek (tanh(x_(k-1) / 2Vt) - tanh(x_k / 2Vt)), where Ek is
//!   stage k's emitter current: what the stage below passes on after its base currents.
//!   Each pair's tanh sits behind its series drop (RE, RB against the base currents; for
//!   the input pair also R54 and R73/R76 against its base currents), its Vt is raised by
//!   high injection (IKF), and each stage's C carries half its nodes' junction and
//!   diffusion capacitances ([`VcfCircuit::bias`]).
//! - **Input**: the mixer's bus drives C27 into R54 and the bias chain's bottom (b5: R67,
//!   the chain above it, C24), which the emphasis current also returns to.
//! - **Output**: C5/C1 couple the top capacitor's voltage (a 15 Hz high-pass) into the
//!   followers Q8/Q6 and the pair Q7/Q5: the gain recovery amplifier, tabulated from its
//!   DC transfer ([`crate::tables::OUT_DI`]; its operating point is offset, so it clips
//!   asymmetrically, and Q8 saturates on the positive side). The followers' base currents
//!   ([`crate::tables::OUT_DIB`]) and R31/R38 load the ladder's top stage. R7's top (nt)
//!   is held by R6 and C9, not an AC ground below 100 Hz.
//! - **Emphasis**: R7/R3's junction, through C10, the EMPHASIS rheostat R14, R73 and R76,
//!   drives Q30's base.
//!
//! - **FILTER MODE** (not on the original; decisions.md R46, `filter-mode.lib`): the
//!   hardware reference's high-pass. HI is the mixer's output less the filter's: the bus's
//!   Norton current through [`MODE_RT`] (the filter's own passband at EMPHASIS 0) and a
//!   coupling of [`MODE_HZ`], less the output above. LO is the output as drawn.
//!
//! The whole loop (nine states: [`STATES`]) is solved without delay: trapezoidal
//! integration, Newton's method, at `oversample` times the output rate, with the ladder's
//! corner prewarped ([`Vcf::prewarp_hz`]). Left out: the output stage's transistor
//! capacitances (docs/circuit/assumptions.md A11).

/// KEYBOARD CONTROL 1 and 2's resistors from the keyboard into the control node (front panel,
/// Figure 9-17): R53 300K and R54 150K as drawn; 312K and 156K, 4 % more, where the hardware
/// reference's filter follows the keys (0.970 octave an octave with both, against the drawn
/// values' 1.004 through the CA-72's keyboard: docs/calibration, change 12). Folkman's
/// procedure keeps the drawn values (`filter_cal::inputs`).
pub const R53: f64 = 312e3;
pub const R54: f64 = 156e3;

/// R74, AMOUNT OF CONTOUR's resistor into the control node: 47K on Figure 9-11; 48.1K (0.5 %)
/// where the hardware reference's contour moves its filter at AMOUNT OF CONTOUR 10 (3.08
/// octaves for 1.465 V of contour; board4.md B4-9, docs/calibration changes 14 and 20).
/// Folkman's procedure keeps the drawn value.
pub const R74: f64 = 48.1e3;

use crate::devices::{Bjt, JunctionCapacitance, PairWarm, degenerated_warm, junction_capacitance};
use crate::expo::Input;
use crate::prof::Part;
use crate::resample::{Decimator, Interpolator};
use crate::tables::{OUT_DI, OUT_DI_MIN, OUT_DI_STEP, OUT_DIB, OUT_DIB_MIN, OUT_DIB_STEP};

/// TIS97 (`QTIS97`), TIS92 (`QTIS92`) and TIS93 (`QTIS93`) as in `mm-devices.lib`.
pub const TIS97: Bjt = Bjt {
    is: 5e-15,
    bf: 420.0,
    ise: 1e-14,
    ne: 1.5,
    vaf: 100.0,
    ikf: 0.1,
    br: 4.0,
    rb: 50.0,
    re: 0.5,
    rc: 1.0,
    cje: 5e-12,
    vje: 0.75,
    mje: 0.33,
    cjc: 3e-12,
    vjc: 0.75,
    mjc: 0.33,
    tf: 0.4e-9,
    xti: 3.0,
    xtb: 1.5,
    eg: 1.11,
    tnom: 25.0,
};
pub const TIS92: Bjt = Bjt {
    is: 1e-14,
    bf: 200.0,
    ise: 2e-14,
    ne: 1.5,
    vaf: 80.0,
    ikf: 0.3,
    br: 4.0,
    rb: 10.0,
    re: 0.3,
    rc: 0.5,
    cje: 15e-12,
    vje: 0.75,
    mje: 0.33,
    cjc: 8e-12,
    vjc: 0.75,
    mjc: 0.33,
    tf: 0.5e-9,
    xti: 3.0,
    xtb: 1.5,
    eg: 1.11,
    tnom: 25.0,
};
pub const TIS93: Bjt = Bjt {
    tf: 0.6e-9,
    ..TIS92
};

/// The filter's exponential converter and control node.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct FilterExpo {
    /// R39 (RANGE, 10K) wiper position from its +10 V end, 0..1; R46 68K.
    pub r39: f64,
    pub r46: f64,
    /// R49 (SCALE, 500 ohm rheostat) and R70 (1.8K) to ground.
    pub r49: f64,
    pub r70: f64,
    /// R74 (47K) from the AMOUNT OF CONTOUR pot's wiper.
    pub r74: f64,
    /// Q26's collector load R45 (330) to the negative rail; R60 (680) from the ladder's
    /// tail to Q28's collector.
    pub r45: f64,
    pub r60: f64,
    pub vp: f64,
    pub vn: f64,
    pub q26: Bjt,
    pub q28: Bjt,
    /// Where Q28's collector sits: the input pair (the ladder's transistors) under the
    /// bias chain (R4, R16, R32, R41, R52 from +10 V, R67 to ground; each stage's bases on
    /// its node), Q29's base through R54.
    pub ladder: Bjt,
    pub chain: [f64; 5],
    pub r67: f64,
    pub r54: f64,
}

impl Default for FilterExpo {
    fn default() -> Self {
        FilterExpo {
            r39: 0.5,
            r46: 68e3,
            r49: 250.0,
            r70: 1.8e3,
            r74: 47e3,
            r45: 330.0,
            r60: 680.0,
            vp: 10.0,
            vn: -10.0,
            q26: TIS93,
            q28: TIS92,
            ladder: TIS97,
            chain: [220.0, 150.0, 150.0, 150.0, 150.0],
            r67: 200.0,
            r54: 470.0,
        }
    }
}

/// The converter's operating point.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct ExpoPoint {
    /// The ladder's current, Q28's collector, A.
    pub i0: f64,
    /// The control node (Q26's base) and Q26's emitter (Q28's base), V.
    pub v_ctl: f64,
    pub v_e26: f64,
    /// Q28's collector (R60's lower end), V.
    pub v_tail: f64,
}

/// A root of an increasing function between `lo` and `hi` (f(lo) < 0 < f(hi)): secant
/// steps kept inside the bracket, bisection when they stall.
fn root(f: impl Fn(f64) -> f64, mut lo: f64, mut hi: f64, tol: f64) -> f64 {
    let (mut flo, mut fhi) = (f(lo), f(hi));
    let mut x = 0.5 * (lo + hi);
    for k in 0..100 {
        let secant = lo - flo * (hi - lo) / (fhi - flo);
        x = if k % 3 == 2 || !(secant > lo && secant < hi) {
            0.5 * (lo + hi)
        } else {
            secant
        };
        let fx = f(x);
        if fx < 0.0 {
            (lo, flo) = (x, fx);
        } else {
            (hi, fhi) = (x, fx);
        }
        if hi - lo < tol || fx == 0.0 {
            return x;
        }
    }
    crate::unconverged::note(crate::unconverged::Solver::FilterNode);
    x
}

impl FilterExpo {
    /// The ladder's current (Q28's collector), A, for the control node's inputs (the front
    /// panel's resistors, R74 among them) at a temperature in C.
    pub fn current(&self, inputs: &[Input], celsius: f64) -> f64 {
        self.solve(inputs, celsius).i0
    }

    /// The input pair's emitters (the ladder's tail node) for a tail current: the bias
    /// chain's bottom, less R54's drop and Q29's base-emitter voltage at half the current.
    fn tail_node(&self, i0: f64, celsius: f64) -> f64 {
        const VBC: f64 = -0.9;
        let m = self.ladder.at(celsius);
        let q = &self.ladder;
        let half = 0.5 * i0.max(1e-15);
        let ib = m.base_current(half, VBC, q.vaf);
        // Every pair draws about 2 ib from its node (the input pair through R54 and R76 from
        // the bottom); a current drawn at a node lowers the bottom by that current times the
        // resistance above the node, times R67 over the whole chain.
        let total = self.chain.iter().sum::<f64>() + self.r67;
        let mut up = 0.0;
        let mut drawn = 0.0;
        for r in self.chain {
            up += r;
            drawn += up * 2.0 * ib;
        }
        let v_b5 = (self.vp - drawn) * self.r67 / total;
        let vbe = m.junction_voltage(half, VBC, q.vaf) + q.rb * ib + q.re * (half + ib);
        v_b5 - self.r54 * ib - vbe
    }

    /// Q28's collector and base currents and its collector voltage for its base voltage,
    /// its collector held by R60 to the ladder's tail node, in every region (saturation
    /// included): Newton's method on the two internal junction voltages, with steps
    /// limited as SPICE limits them.
    fn q28(&self, v_b: f64, celsius: f64) -> (f64, f64, f64) {
        let m = self.q28.at(celsius);
        let q = &self.q28;
        // Residuals: the external base voltage, and the collector's voltage from inside the
        // transistor against R60's.
        let res = |x: [f64; 2]| {
            let (ic, ib) = m.currents(x[0], x[1], q.vaf);
            let v_e = q.re * (ic + ib);
            let v_bi = v_e + x[0];
            let v_c = v_bi - x[1] + q.rc * ic;
            let v_tail = self.tail_node(ic, celsius) - self.r60 * ic;
            ([v_bi + q.rb * ib - v_b, v_c - v_tail], (ic, ib, v_tail))
        };
        let mut x = [(v_b - 0.02).min(0.75), -0.5];
        for _ in 0..100 {
            let (r, _) = res(x);
            let h = 1e-7;
            let (r0, _) = res([x[0] + h, x[1]]);
            let (r1, _) = res([x[0], x[1] + h]);
            let j = [
                [(r0[0] - r[0]) / h, (r1[0] - r[0]) / h],
                [(r0[1] - r[1]) / h, (r1[1] - r[1]) / h],
            ];
            let det = j[0][0] * j[1][1] - j[0][1] * j[1][0];
            let dx = [
                (r[0] * j[1][1] - r[1] * j[0][1]) / det,
                (j[0][0] * r[1] - j[1][0] * r[0]) / det,
            ];
            // Junction steps at most 2 Vt up, freely down.
            let lim = |d: f64| d.clamp(-0.2, 2.0 * m.vt);
            let step = [lim(-dx[0]), lim(-dx[1])];
            x = [x[0] + step[0], x[1] + step[1]];
            if step[0].abs() < 1e-13 && step[1].abs() < 1e-13 {
                return res(x).1;
            }
        }
        crate::unconverged::note(crate::unconverged::Solver::FilterNode);
        res(x).1
    }

    /// The operating point for a control node voltage (Q26's base), and Q26's base
    /// current, which flows into the node.
    pub fn at_node(&self, v_ctl: f64, celsius: f64) -> (ExpoPoint, f64) {
        let n = self.q26.at(celsius);
        let q = &self.q26;
        let v_open = self.vp * (1.0 - self.r39);
        let r_th = 10e3 * self.r39 * (1.0 - self.r39) + self.r46;
        // For Q28's base voltage v: Q26's emitter current is R46's less Q28's base current;
        // Q26 (PNP, its collector on R45) then needs its emitter-base voltage. The residual:
        // v less that voltage less the node's.
        let side = |v: f64| {
            let (i0, ib28, v_tail) = self.q28(v, celsius);
            let ie26 = ((v_open - v) / r_th - ib28).max(1e-15);
            let vcb = self.vn + self.r45 * ie26 - v_ctl;
            let veb = root(
                |x| {
                    let (c, b) = n.currents(x, vcb, q.vaf);
                    c + b - ie26
                },
                -0.5,
                1.2,
                1e-12,
            );
            let (_, ib26) = n.currents(veb, vcb, q.vaf);
            let v_eb = veb + q.rb * ib26 + q.re * ie26;
            (
                v - v_eb - v_ctl,
                ExpoPoint {
                    i0,
                    v_ctl,
                    v_e26: v,
                    v_tail,
                },
                ib26,
            )
        };
        let v = root(|v| side(v).0, -1.5, 1.5, 1e-12);
        let (_, point, ib26) = side(v);
        (point, ib26)
    }

    /// The operating point for the control node's inputs: the node's voltage is where its
    /// resistors' currents, R49/R70's and Q26's base current balance.
    pub fn solve(&self, inputs: &[Input], celsius: f64) -> ExpoPoint {
        let (i_in, g_node) = self.node(inputs);
        let v = root(
            |v| v * g_node - i_in - self.at_node(v, celsius).1,
            -1.5,
            1.5,
            1e-12,
        );
        self.at_node(v, celsius).0
    }

    /// The control node's inputs as a Norton source: their current into the node at 0 V
    /// and the node's total conductance (R49 and R70 included).
    pub fn node(&self, inputs: &[Input]) -> (f64, f64) {
        let g_in: f64 = inputs.iter().map(|i| 1.0 / i.r).sum();
        let i_in: f64 = inputs.iter().map(|i| i.v / i.r).sum();
        (i_in, g_in + 1.0 / (self.r49 + self.r70))
    }
}

/// The converter tabulated against the control node's voltage for real time: ln I0 and
/// Q26's base current from [`FilterExpo::at_node`], built for one temperature and trim
/// setting.
#[derive(Debug, Clone)]
pub struct ExpoTable {
    pub expo: FilterExpo,
    pub celsius: f64,
    ln_i0: Vec<f64>,
    ib26: Vec<f64>,
}

/// The ladder's bias tables made so far ([`Vcf::prepare`]): one a process for each circuit
/// (EMPHASIS aside, which the bias does not read) and temperature.
static BIAS_TABLES: crate::shared::Shared<(VcfCircuit, u64), Vec<LadderBias>> =
    crate::shared::Shared::new();

/// The control node's tables made so far ([`ExpoTable::shared`]).
static EXPO_TABLES: crate::shared::Shared<(FilterExpo, u64), ExpoTable> =
    crate::shared::Shared::new();

/// The table's range and step on the control node, V.
pub const EXPO_V_MIN: f64 = -0.8;
pub const EXPO_V_STEP: f64 = 0.001;
pub const EXPO_POINTS: usize = 1601;

impl ExpoTable {
    /// [`ExpoTable::new`], made once a process for each circuit and temperature and shared.
    pub fn shared(expo: FilterExpo, celsius: f64) -> std::sync::Arc<ExpoTable> {
        EXPO_TABLES.get((expo, celsius.to_bits()), || ExpoTable::new(expo, celsius))
    }

    pub fn new(expo: FilterExpo, celsius: f64) -> ExpoTable {
        let (ln_i0, ib26) = (0..EXPO_POINTS)
            .map(|k| {
                let (p, ib) = expo.at_node(EXPO_V_MIN + EXPO_V_STEP * k as f64, celsius);
                (crate::ulp::log(p.i0), ib)
            })
            .unzip();
        ExpoTable {
            expo,
            celsius,
            ln_i0,
            ib26,
        }
    }

    /// The ladder's current for the control node's inputs as a Norton source
    /// ([`FilterExpo::node`]).
    pub fn current(&self, i_in: f64, g_node: f64) -> f64 {
        self.current_and_node(i_in, g_node).0
    }

    /// [`ExpoTable::current`] and the control node's voltage, V.
    pub fn current_and_node(&self, i_in: f64, g_node: f64) -> (f64, f64) {
        // The node's voltage: Q26's base current changes it by microvolts; two passes.
        let mut v = i_in / g_node;
        for _ in 0..2 {
            v = (i_in + table_hermite(&self.ib26, EXPO_V_MIN, EXPO_V_STEP, v).0) / g_node;
        }
        (
            crate::ulp::exp(table_hermite(&self.ln_i0, EXPO_V_MIN, EXPO_V_STEP, v).0),
            v,
        )
    }
}

/// The filter's circuit constants.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct VcfCircuit {
    /// The ladder's capacitors C3, C7, C11, C16 (.068 uF).
    pub c: f64,
    /// The ladder's transistors (TIS97), for the current each stage loses to its bases, and
    /// their base-collector voltage (the bias chain drops about 1.5 V per stage).
    pub ladder: Bjt,
    pub ladder_vbc: f64,
    /// C27 (10 uF) and R54 (470) at the input.
    pub c27: f64,
    pub r54: f64,
    /// The bias chain's bottom (b5): R67 (200) to ground, the chain above it to +10 V
    /// (R52, R41, R32, R16, R4: 820), C24 (220 uF) to ground.
    pub r67: f64,
    pub r_chain: f64,
    pub c24: f64,
    /// The output coupling: C5/C1 (.22 uF) into R31/R38 (47K).
    pub c5: f64,
    pub r31: f64,
    /// The gain recovery amplifier's loads R3 (1K) and R7 (180), whose top (nt) R6 (47) ties
    /// to +10 V and C9 (100 uF) to ground; the amplifier's transfer is tabulated.
    pub r3: f64,
    pub r7: f64,
    pub r6: f64,
    pub c9: f64,
    /// The emphasis path: C10 (10 uF), R14 (EMPHASIS rheostat, ohms in circuit), R73 (REGEN
    /// CAL, 1K, wiper position from R76) and R76 (330).
    pub c10: f64,
    pub r14: f64,
    pub r73: f64,
    pub r73_pos: f64,
    pub r76: f64,
}

impl Default for VcfCircuit {
    fn default() -> Self {
        VcfCircuit {
            c: 0.068e-6,
            ladder: TIS97,
            ladder_vbc: -0.9,
            c27: 10e-6,
            r54: 470.0,
            r67: 200.0,
            r_chain: 820.0,
            c24: 220e-6,
            c5: 0.22e-6,
            r31: 47e3,
            r3: 1000.0,
            r7: 180.0,
            r6: 47.0,
            c9: 100e-6,
            c10: 10e-6,
            r14: 50e3,
            r73: 1000.0,
            r73_pos: 0.5,
            r76: 330.0,
        }
    }
}

/// The loop's states, in volts: the ladder's capacitors x1..x4 (Q29's side less Q30's),
/// then these.
pub const STATES: usize = 9;
/// The followers' bases, Q8's less Q6's (C5/C1 against R31/R38).
pub const W: usize = 4;
/// C10's voltage, R7/R3's junction (nu) less pin 7.
pub const Q10: usize = 5;
/// R7's top (nt: R6, C9), from rest.
pub const NT: usize = 6;
/// The bias chain's bottom (b5: R67, C24), from rest.
pub const VB: usize = 7;
/// C27's voltage, the bus less Q29's base.
pub const Q27: usize = 8;

/// What drives the loop over one step.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Drive {
    /// The mixer bus as a Norton source: the current its switched-on channels push into
    /// it, and their total conductance.
    pub i_n: f64,
    pub g_n: f64,
    /// The ladder's bias at its current ([`VcfCircuit::bias`]).
    pub bias: LadderBias,
    /// The ladder's time scale: 1 as drawn, or the prewarping factor.
    pub p: f64,
    /// Not the circuit's: the plug-in's DRIVE (its decisions.md R45, the CA-74's R29),
    /// the input pair's view of the bus's current across R54 times this, after C27 (so C27's
    /// charge, the bus's load and the bias chain are the circuit's); 1 is the circuit.
    pub gain: f64,
    /// Potato: each pair's tanh taken at once with its series drop folded into its thermal
    /// voltage, not solved behind it ([`plain_pair`]).
    pub plain: bool,
}

/// The ladder's currents and its transistors' losses at one tail current.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct LadderBias {
    /// The emitter currents of the four stages (the first: the input pair's collectors).
    pub e: [f64; 4],
    /// The input pair's base current change per unit of its tanh (Q29's; Q30's opposite).
    pub b_in: f64,
    /// The input pair's internal drop per unit of its tanh: RB against the base currents,
    /// RE against the emitter currents.
    pub v_in: f64,
    /// Each stage's internal drop per unit of its tanh (RE, and RB against the base
    /// currents, times the stage's current).
    pub v_stage: [f64; 4],
    /// The pairs' effective thermal voltages: Vt over the transconductance's high-injection
    /// factor at the pair's current (the input pair, then the stages).
    pub vt_in: f64,
    pub vt_stage: [f64; 4],
    /// Each stage's effective capacitance: C and half of what each of its nodes carries
    /// to the (differentially quiet) bases: the pair's base-emitter capacitance (junction
    /// and diffusion) and the collector-base capacitance of the pair below.
    pub c_stage: [f64; 4],
}

impl LadderBias {
    fn lerp(&self, o: &LadderBias, t: f64) -> LadderBias {
        let l = |a: f64, b: f64| a + (b - a) * t;
        let l4 = |a: [f64; 4], b: [f64; 4]| std::array::from_fn(|k| l(a[k], b[k]));
        LadderBias {
            e: l4(self.e, o.e),
            b_in: l(self.b_in, o.b_in),
            v_in: l(self.v_in, o.v_in),
            v_stage: l4(self.v_stage, o.v_stage),
            vt_in: l(self.vt_in, o.vt_in),
            vt_stage: l4(self.vt_stage, o.vt_stage),
            c_stage: l4(self.c_stage, o.c_stage),
        }
    }
}

/// The part of the ladder's bias that follows the temperature alone ([`VcfCircuit::ladder_at`]).
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct LadderAt {
    m: crate::devices::BjtAt,
    c_mu: f64,
}

/// Potato's ladder bias: [`VcfCircuit::bias`] on 1024 points of the tail current's
/// logarithm from 1e-9 to 1e-2 A, linear between (outside, the bias worked out).
const BIAS_POINTS: usize = 1024;
const BIAS_LN: (f64, f64) = (-20.723_265_836_946_41, -4.605_170_185_988_091);

impl VcfCircuit {
    /// The ladder's bias for the tail current `i0` at a temperature: each stage passes on
    /// its emitter current less its base currents (Gummel-Poon at the stage's current, the
    /// pair balanced); the pairs' small-signal base currents and series resistances.
    pub fn bias(&self, i0: f64, celsius: f64) -> LadderBias {
        self.bias_at(i0, &self.ladder_at(celsius))
    }

    /// What [`VcfCircuit::bias`] takes from the temperature alone, for a caller to keep:
    /// the ladder's transistor at it, and C_mu at the ladder's fixed V_bc.
    pub fn ladder_at(&self, celsius: f64) -> LadderAt {
        let q = &self.ladder;
        LadderAt {
            m: q.at(celsius),
            c_mu: junction_capacitance(q.cjc, q.vjc, q.mjc, self.ladder_vbc),
        }
    }

    /// [`VcfCircuit::bias`] with its temperature's part `at` ([`VcfCircuit::ladder_at`]):
    /// the same arithmetic, so the same bias to the bit.
    pub fn bias_at(&self, i0: f64, at: &LadderAt) -> LadderBias {
        let m = at.m;
        let (vbc, vaf) = (self.ladder_vbc, self.ladder.vaf);
        let mut e = [0.0; 4];
        let mut v_stage = [0.0; 4];
        let mut ie = i0.max(0.0);
        for stage in e.iter_mut() {
            let half = 0.5 * ie;
            let mut ic = half * m.bf / (m.bf + 1.0);
            for _ in 0..3 {
                ic = half - m.base_current(ic, vbc, vaf);
            }
            ie = 2.0 * ic.max(0.0);
            *stage = ie;
        }
        let mut vt_stage = [0.0; 4];
        let mut c_stage = [0.0; 4];
        let mut slopes = [0.0; 4];
        let q = &self.ladder;
        let c_mu = at.c_mu;
        let c_je = JunctionCapacitance::new(q.cje, q.vje, q.mje);
        for k in 0..4 {
            let ic = 0.5 * e[k];
            let slope = m.base_slope(ic, vbc, vaf);
            slopes[k] = slope;
            v_stage[k] = (q.re + q.rb * slope / (1.0 + slope)) * e[k];
            let factor = m.gm_factor(ic, vbc, vaf);
            vt_stage[k] = m.vt / factor;
            let vbe = m.vt * crate::ulp::log(ic.max(1e-30) / m.is);
            let c_pi = c_je.at(vbe) + q.tf * ic * factor / m.vt;
            c_stage[k] = self.c + 0.5 * (c_pi + c_mu);
        }
        // The input pair is the first stage's (its slope and factor as above).
        let b_in = slopes[0] * 0.5 * e[0];
        LadderBias {
            e,
            b_in,
            v_in: 2.0 * self.ladder.rb * b_in + self.ladder.re * (e[0] + 2.0 * b_in),
            v_stage,
            vt_in: vt_stage[0],
            vt_stage,
            c_stage,
        }
    }

    /// The loop's derivatives and its output (Q7's collector, from rest) at state `y`, and,
    /// if asked, the derivatives' Jacobian.
    ///
    /// From the circuit: the bus current i reaches Q29's base through C27 and R54 into b5;
    /// the emphasis current i_f leaves nu through C10, R14, R73 and R76 into b5; the input
    /// pair sees D = R54 i - (R73a + R76) i_f. The ladder's top stage is loaded by C5/C1 and
    /// the followers' base currents; the amplifier's current (table) and i_f leave nt
    /// through R7.
    pub fn eval(
        &self,
        y: &[f64; STATES],
        d: &Drive,
        jac: Option<&mut [[f64; STATES]; STATES]>,
    ) -> ([f64; STATES], f64) {
        self.eval_from(y, d, jac, &mut [PairWarm::COLD; 5])
    }

    /// [`VcfCircuit::eval`] with the five pairs' warm starts (the input pair's, then the
    /// ladder's), which it updates.
    pub fn eval_from(
        &self,
        y: &[f64; STATES],
        d: &Drive,
        jac: Option<&mut [[f64; STATES]; STATES]>,
        zs: &mut [PairWarm; 5],
    ) -> ([f64; STATES], f64) {
        self.eval_full(y, d, jac.map(|j| (j, None)), zs)
    }

    /// [`VcfCircuit::eval_from`] with, when the Jacobian is asked for, the output's
    /// gradient too.
    fn eval_full(
        &self,
        y: &[f64; STATES],
        d: &Drive,
        jac: Option<JacobianOut<'_>>,
        zs: &mut [PairWarm; 5],
    ) -> ([f64; STATES], f64) {
        self.eval_sparse(y, d, jac, zs, true)
    }

    /// [`VcfCircuit::eval_full`]; without `zero`, the Jacobian's and the gradient's entries
    /// that are always zero are left as they are (zero already: [`Vcf::step`]'s, kept from
    /// one step to the next; they were once cleared at each evaluation).
    fn eval_sparse(
        &self,
        y: &[f64; STATES],
        d: &Drive,
        jac: Option<JacobianOut<'_>>,
        zs: &mut [PairWarm; 5],
        zero: bool,
    ) -> ([f64; STATES], f64) {
        let r73b = self.r73 * (1.0 - self.r73_pos);
        let r_g = self.r73 * self.r73_pos + self.r76;
        let r_tot = self.r7 + self.r14 + r73b + r_g;
        let r_b5 = self.r67 * self.r_chain / (self.r67 + self.r_chain);
        let k_in = 1.0 / (1.0 + d.g_n * self.r54);
        // (R54 as the input pair sees it: DRIVE's gain on the drop across it.)
        let r54_seen = self.r54 * d.gain;
        let bias = &d.bias;
        let e = bias.e;
        let ((di, ddi), (dib, ddib)) = output_pair(y[W]);
        // Without the input pair's base currents: the bus current and the emphasis current.
        let i_in0 = (d.i_n - d.g_n * (y[Q27] + y[VB])) * k_in;
        let i_f0 = (y[NT] - self.r7 * di - y[Q10] - y[VB]) / r_tot;
        // The pair's base currents (Q29's +b u, Q30's -b u) drop across R54 and R73/R76
        // and, through them, change the bus and emphasis currents: D = A - B u.
        let a = r54_seen * i_in0 - r_g * i_f0;
        let b = bias.b_in * (r54_seen * k_in + r_g * (1.0 - r_g / r_tot)) + bias.v_in;
        let pair = |x: f64, b: f64, two_vt: f64, z: &mut PairWarm| {
            if d.plain {
                plain_pair(x, b, two_vt)
            } else {
                degenerated_warm(x, b, two_vt, z)
            }
        };
        let (ud, dud) = pair(a, b, 2.0 * bias.vt_in, &mut zs[0]);
        let c_i = d.g_n * self.r54 * bias.b_in * k_in;
        let c_f = -r_g * bias.b_in / r_tot;
        let i_in = i_in0 + c_i * ud;
        let i_f = i_f0 + c_f * ud;
        let (u, du) = if !d.plain && crate::ulp::fast_enabled() {
            crate::devices::degenerated_ladder(
                [y[0], y[1], y[2], y[3]],
                bias.v_stage,
                bias.vt_stage.map(|v| 2.0 * v),
                zs,
            )
        } else {
            let mut u = [0.0; 4];
            let mut du = [0.0; 4];
            for s in 0..4 {
                (u[s], du[s]) = pair(
                    y[s],
                    bias.v_stage[s],
                    2.0 * bias.vt_stage[s],
                    &mut zs[s + 1],
                );
            }
            (u, du)
        };
        let k = [
            d.p / (2.0 * bias.c_stage[0]),
            d.p / (2.0 * bias.c_stage[1]),
            d.p / (2.0 * bias.c_stage[2]),
            d.p / (2.0 * bias.c_stage[3]),
        ];
        let load = y[W] / self.r31 + dib;
        let f3 = k[3] * (e[3] * (u[2] - u[3]) - load);
        let f = [
            -k[0] * e[0] * (ud + u[0]),
            k[1] * e[1] * (u[0] - u[1]),
            k[2] * e[2] * (u[1] - u[2]),
            f3,
            f3 - load / self.c5,
            i_f / self.c10,
            (-y[NT] / self.r6 - di - i_f) / self.c9,
            (i_in + i_f - y[VB] / r_b5) / self.c24,
            i_in / self.c27,
        ];
        let out = y[NT] - self.r7 * (di + i_f) - self.r3 * di;
        if let Some((j, gout)) = jac {
            if zero {
                *j = [[0.0; STATES]; STATES];
            }
            let gi = -d.g_n * k_in;
            let mut di_in = [0.0; STATES];
            di_in[Q27] = gi;
            di_in[VB] = gi;
            let mut di_f = [0.0; STATES];
            di_f[NT] = 1.0 / r_tot;
            di_f[W] = -self.r7 * ddi / r_tot;
            di_f[Q10] = -1.0 / r_tot;
            di_f[VB] = -1.0 / r_tot;
            let mut d_ud = [0.0; STATES];
            for n in [W, Q10, NT, VB, Q27] {
                d_ud[n] = dud * (r54_seen * di_in[n] - r_g * di_f[n]);
            }
            for n in [W, Q10, NT, VB, Q27] {
                di_in[n] += c_i * d_ud[n];
                di_f[n] += c_f * d_ud[n];
                j[0][n] = -k[0] * e[0] * d_ud[n];
            }
            j[0][0] = -k[0] * e[0] * du[0];
            j[1][0] = k[1] * e[1] * du[0];
            j[1][1] = -k[1] * e[1] * du[1];
            j[2][1] = k[2] * e[2] * du[1];
            j[2][2] = -k[2] * e[2] * du[2];
            j[3][2] = k[3] * e[3] * du[2];
            j[3][3] = -k[3] * e[3] * du[3];
            let load_w = 1.0 / self.r31 + ddib;
            j[3][W] = -k[3] * load_w;
            j[W][2] = j[3][2];
            j[W][3] = j[3][3];
            j[W][W] = j[3][W] - load_w / self.c5;
            for n in [W, Q10, NT, VB, Q27] {
                j[Q10][n] = di_f[n] / self.c10;
                let d_di = if n == W { ddi } else { 0.0 };
                let d_nt = if n == NT { 1.0 / self.r6 } else { 0.0 };
                j[NT][n] = (-d_nt - d_di - di_f[n]) / self.c9;
                let d_vb = if n == VB { 1.0 / r_b5 } else { 0.0 };
                j[VB][n] = (di_in[n] + di_f[n] - d_vb) / self.c24;
                j[Q27][n] = di_in[n] / self.c27;
            }
            if let Some(g) = gout {
                if zero {
                    *g = [0.0; STATES];
                }
                for n in [W, Q10, NT, VB, Q27] {
                    g[n] = -self.r7 * di_f[n];
                }
                g[NT] += 1.0;
                g[W] -= (self.r7 + self.r3) * ddi;
            }
        }
        (f, out)
    }
}

/// A pair's tanh and its slope with its series drop `b` folded into its thermal voltage,
/// tanh(x / (2Vt + b)): the drop's own curvature left out (Potato). The drops are a
/// small part of 2Vt. Its tanh is Potato's ([`crate::fast::tanh`]).
fn plain_pair(x: f64, b: f64, two_vt: f64) -> (f64, f64) {
    let g = 1.0 / (two_vt + b);
    let u = crate::fast::tanh(x * g);
    (u, (1.0 - u * u) * g)
}

/// Solves (I - hh J) x = r for the loop's Jacobian `j` by its structure
/// (performance): stages 1 to 3 and W follow stage 0 along the ladder, which leaves stage 0
/// and the input side (Q10, NT, VB, Q27) as a 5 by 5 system. The same solution as the
/// dense elimination to rounding. With `RECIP` (Potato) each pivot's reciprocal is taken
/// once and multiplied by, not divided by each time (performance).
fn solve_loop<const RECIP: bool>(
    j: &[[f64; STATES]; STATES],
    hh: f64,
    r: &[f64; STATES],
) -> [f64; STATES] {
    let a = |i: usize, k: usize| if i == k { 1.0 } else { 0.0 } - hh * j[i][k];
    // x1 = p1 + q1 x0, x2 = p2 + q2 x0, x3 = p3 + q3 x0 + s3 xW.
    let (a11, a22, a33) = (a(1, 1), a(2, 2), a(3, 3));
    let (p1, q1, p2, q2, p3, q3, s3);
    let a21 = a(2, 1);
    let a32 = a(3, 2);
    if RECIP {
        let (i11, i22, i33) = (1.0 / a11, 1.0 / a22, 1.0 / a33);
        (p1, q1) = (r[1] * i11, -a(1, 0) * i11);
        (p2, q2) = ((r[2] - a21 * p1) * i22, -a21 * q1 * i22);
        (p3, q3, s3) = ((r[3] - a32 * p2) * i33, -a32 * q2 * i33, -a(3, W) * i33);
    } else {
        (p1, q1) = (r[1] / a11, -a(1, 0) / a11);
        (p2, q2) = ((r[2] - a21 * p1) / a22, -a21 * q1 / a22);
        (p3, q3, s3) = ((r[3] - a32 * p2) / a33, -a32 * q2 / a33, -a(3, W) / a33);
    }
    // W's row: xW = pW + qW x0.
    let (aw2, aw3) = (a(W, 2), a(W, 3));
    let dw = a(W, W) + aw3 * s3;
    let (pw, qw) = if RECIP {
        let iw = 1.0 / dw;
        (
            (r[W] - aw2 * p2 - aw3 * p3) * iw,
            -(aw2 * q2 + aw3 * q3) * iw,
        )
    } else {
        (
            (r[W] - aw2 * p2 - aw3 * p3) / dw,
            -(aw2 * q2 + aw3 * q3) / dw,
        )
    };
    // Stage 0 and the input side.
    const IN: [usize; 4] = [Q10, NT, VB, Q27];
    let mut m = [[0.0; 5]; 5];
    let mut b = [0.0; 5];
    let a0w = a(0, W);
    m[0][0] = a(0, 0) + a0w * qw;
    b[0] = r[0] - a0w * pw;
    for (c, &n) in IN.iter().enumerate() {
        m[0][c + 1] = a(0, n);
    }
    for (row, &k) in IN.iter().enumerate() {
        let akw = a(k, W);
        m[row + 1][0] = akw * qw;
        b[row + 1] = r[k] - akw * pw;
        for (c, &n) in IN.iter().enumerate() {
            m[row + 1][c + 1] = a(k, n);
        }
    }
    let u = if RECIP {
        diagonal(m, b).unwrap_or_else(|| solve::<5, true>(m, b))
    } else {
        solve::<5, false>(m, b)
    };
    let x0 = u[0];
    let xw = pw + qw * x0;
    let mut x = [0.0; STATES];
    x[0] = x0;
    x[1] = p1 + q1 * x0;
    x[2] = p2 + q2 * x0;
    x[3] = p3 + q3 * x0 + s3 * xw;
    x[W] = xw;
    for (c, &n) in IN.iter().enumerate() {
        x[n] = u[c + 1];
    }
    x
}

/// Arithmetic shared by one filter and a pair. The guarded elimination
/// below uses both lanes only when both make the same pivot decisions.
trait Pivot:
    Copy + std::ops::Sub<Output = Self> + std::ops::Mul<Output = Self> + std::ops::Div<Output = Self>
{
    const ONE: Self;
    fn live(self) -> bool;
    fn accepts(self, entry: Self, factor: Self) -> bool;
}

impl Pivot for f64 {
    const ONE: Self = 1.;
    #[inline(always)]
    fn live(self) -> bool {
        self.abs() >= 1e-300
    }
    #[inline(always)]
    fn accepts(self, entry: Self, factor: Self) -> bool {
        (entry.abs() <= self.abs()) & (factor != 0.0)
    }
}

impl Pivot for pair::L {
    const ONE: Self = Self([1.; 2]);
    #[inline(always)]
    fn live(self) -> bool {
        self.0[0].live() & self.0[1].live()
    }
    #[inline(always)]
    fn accepts(self, entry: Self, factor: Self) -> bool {
        self.0[0].accepts(entry.0[0], factor.0[0]) & self.0[1].accepts(entry.0[1], factor.0[1])
    }
}

/// Fast path for the reduced ladder system. Check every pivot against
/// the entries *after* earlier eliminations. A tie keeps the diagonal.
/// If either voice needs a row swap, a tiny pivot or a skipped zero
/// factor (including -0), retry from the original matrix with pivoting.
/// The eliminated column is never read again.
#[inline(always)]
fn diagonal<T: Pivot>(mut m: [[T; 5]; 5], mut r: [T; 5]) -> Option<[T; 5]> {
    #[inline(always)]
    fn column<const C: usize, T: Pivot>(m: &mut [[T; 5]; 5], r: &mut [T; 5], ok: &mut bool) -> T {
        let d = m[C][C];
        *ok &= d.live();
        let inv = T::ONE / d;
        let pivot = m[C];
        for i in C + 1..5 {
            let f = m[i][C] * inv;
            *ok &= d.accepts(m[i][C], f);
            for (a, p) in m[i][C + 1..].iter_mut().zip(&pivot[C + 1..]) {
                *a = *a - f * *p;
            }
            r[i] = r[i] - f * r[C];
        }
        inv
    }
    #[inline(always)]
    fn back<const I: usize, T: Pivot>(m: &[[T; 5]; 5], r: &mut [T; 5], inv: T) {
        let mut s = r[I];
        for k in I + 1..5 {
            s = s - m[I][k] * r[k];
        }
        r[I] = s * inv;
    }

    // Constant column indices let the compiler unroll the triangular loops.
    let mut ok = true;
    let i0 = column::<0, _>(&mut m, &mut r, &mut ok);
    let i1 = column::<1, _>(&mut m, &mut r, &mut ok);
    let i2 = column::<2, _>(&mut m, &mut r, &mut ok);
    let i3 = column::<3, _>(&mut m, &mut r, &mut ok);
    let i4 = column::<4, _>(&mut m, &mut r, &mut ok);
    back::<4, _>(&m, &mut r, i4);
    back::<3, _>(&m, &mut r, i3);
    back::<2, _>(&m, &mut r, i2);
    back::<1, _>(&m, &mut r, i1);
    back::<0, _>(&m, &mut r, i0);
    ok.then_some(r)
}

/// Two voices' loop eliminations at once ([`solve_loop`] with reciprocals, HI's), each voice
/// in a lane of its own doing the scalar's operations in the scalar's order: the same results
/// to the bit, about two and a half times faster than one after the other (decisions.md
/// R-HI-PAIRS). Each lane picks its own pivots and skips its own zero steps (kept as they
/// were, so that a zero's sign is the scalar's).
fn solve_loop_pair(
    j: [&[[f64; STATES]; STATES]; 2],
    hh: [f64; 2],
    r: [&[f64; STATES]; 2],
) -> [[f64; STATES]; 2] {
    solve_loop_pair_by(j, hh, r, pair::solve5)
}

/// [`solve_loop_pair`] with the 5 by 5 elimination `solve5`.
#[inline(always)]
fn solve_loop_pair_by(
    j: [&[[f64; STATES]; STATES]; 2],
    hh: [f64; 2],
    r: [&[f64; STATES]; 2],
    solve5: impl Fn([[pair::L; 5]; 5], [pair::L; 5]) -> [pair::L; 5],
) -> [[f64; STATES]; 2] {
    use pair::L;
    let hh = L(hh);
    let a = |i: usize, k: usize| {
        L::s(if i == k { 1.0 } else { 0.0 }) - hh * L([j[0][i][k], j[1][i][k]])
    };
    let rr = |i: usize| L([r[0][i], r[1][i]]);
    let (a11, a22, a33) = (a(1, 1), a(2, 2), a(3, 3));
    let a21 = a(2, 1);
    let a32 = a(3, 2);
    let one = L::s(1.0);
    let (i11, i22, i33) = (one / a11, one / a22, one / a33);
    let (p1, q1) = (rr(1) * i11, -a(1, 0) * i11);
    let (p2, q2) = ((rr(2) - a21 * p1) * i22, -a21 * q1 * i22);
    let (p3, q3, s3) = ((rr(3) - a32 * p2) * i33, -a32 * q2 * i33, -a(3, W) * i33);
    let (aw2, aw3) = (a(W, 2), a(W, 3));
    let dw = a(W, W) + aw3 * s3;
    let iw = one / dw;
    let (pw, qw) = (
        (rr(W) - aw2 * p2 - aw3 * p3) * iw,
        -(aw2 * q2 + aw3 * q3) * iw,
    );
    const IN: [usize; 4] = [Q10, NT, VB, Q27];
    let mut m = [[L::s(0.0); 5]; 5];
    let mut b = [L::s(0.0); 5];
    let a0w = a(0, W);
    m[0][0] = a(0, 0) + a0w * qw;
    b[0] = rr(0) - a0w * pw;
    for (c, &n) in IN.iter().enumerate() {
        m[0][c + 1] = a(0, n);
    }
    for (row, &k) in IN.iter().enumerate() {
        let akw = a(k, W);
        m[row + 1][0] = akw * qw;
        b[row + 1] = rr(k) - akw * pw;
        for (c, &n) in IN.iter().enumerate() {
            m[row + 1][c + 1] = a(k, n);
        }
    }
    let u = solve5(m, b);
    let x0 = u[0];
    let xw = pw + qw * x0;
    let (x1, x2, x3) = (p1 + q1 * x0, p2 + q2 * x0, p3 + q3 * x0 + s3 * xw);
    let mut x = [[0.0; STATES]; 2];
    for (lane, x) in x.iter_mut().enumerate() {
        x[0] = x0.0[lane];
        x[1] = x1.0[lane];
        x[2] = x2.0[lane];
        x[3] = x3.0[lane];
        x[W] = xw.0[lane];
        for (c, &n) in IN.iter().enumerate() {
            x[n] = u[c + 1].0[lane];
        }
    }
    x
}

/// Two lanes of f64, each operation each lane's own (the compiler puts them in one register).
mod pair {
    use std::ops::{Add, Div, Mul, Neg, Sub};

    #[derive(Clone, Copy, Debug)]
    #[repr(C, align(16))]
    pub(super) struct L(pub(super) [f64; 2]);

    impl L {
        #[inline(always)]
        pub(super) fn s(x: f64) -> L {
            L([x, x])
        }

        /// Each lane `a`'s where `m` says, else `b`'s.
        #[inline(always)]
        #[cfg_attr(target_arch = "x86_64", allow(dead_code))]
        pub(super) fn sel(m: [bool; 2], a: L, b: L) -> L {
            L([
                if m[0] { a.0[0] } else { b.0[0] },
                if m[1] { a.0[1] } else { b.0[1] },
            ])
        }
    }

    macro_rules! op {
        ($t:ident, $f:ident, $o:tt) => {
            impl $t for L {
                type Output = L;
                #[inline(always)]
                fn $f(self, b: L) -> L {
                    L([self.0[0] $o b.0[0], self.0[1] $o b.0[1]])
                }
            }
        };
    }
    op!(Add, add, +);
    op!(Sub, sub, -);
    op!(Mul, mul, *);
    op!(Div, div, /);

    impl Neg for L {
        type Output = L;
        #[inline(always)]
        fn neg(self) -> L {
            L([-self.0[0], -self.0[1]])
        }
    }

    /// [`super::solve`] at 5 with reciprocals, a lane a voice: on x86-64 its SSE2 form
    /// ([`sse2::solve5`]), elsewhere [`solve5_lanes`].
    #[inline(always)]
    pub(super) fn solve5(m: [[L; 5]; 5], r: [L; 5]) -> [L; 5] {
        if let Some(x) = super::diagonal(m, r) {
            return x;
        }
        #[cfg(target_arch = "x86_64")]
        return sse2::solve5(m, r);
        #[cfg(not(target_arch = "x86_64"))]
        return solve5_lanes(m, r);
    }

    /// [`super::solve`] at 5 with reciprocals, a lane a voice, each lane's pivot searched
    /// and swapped by itself.
    #[cold]
    #[inline(never)]
    #[cfg_attr(target_arch = "x86_64", allow(dead_code))]
    pub(super) fn solve5_lanes(mut m: [[L; 5]; 5], mut r: [L; 5]) -> [L; 5] {
        let mut inv = [L::s(0.0); 5];
        for col in 0..5 {
            for lane in 0..2 {
                let mut p = col;
                for i in col + 1..5 {
                    if m[i][col].0[lane].abs() > m[p][col].0[lane].abs() {
                        p = i;
                    }
                }
                if p != col {
                    // (Rows col and p, col above, swapped in this lane alone.)
                    let (above, below) = m.split_at_mut(p);
                    for (x, y) in above[col].iter_mut().zip(below[0].iter_mut()) {
                        std::mem::swap(&mut x.0[lane], &mut y.0[lane]);
                    }
                    let (above, below) = r.split_at_mut(p);
                    std::mem::swap(&mut above[col].0[lane], &mut below[0].0[lane]);
                }
            }
            let d = m[col][col];
            let live = [d.0[0].abs() >= 1e-300, d.0[1].abs() >= 1e-300];
            inv[col] = L::sel(live, L::s(1.0) / d, inv[col]);
            let pivot = m[col];
            for i in col + 1..5 {
                let f = m[i][col] * inv[col];
                let go = [live[0] && f.0[0] != 0.0, live[1] && f.0[1] != 0.0];
                for c in col..5 {
                    m[i][c] = L::sel(go, m[i][c] - f * pivot[c], m[i][c]);
                }
                r[i] = L::sel(go, r[i] - f * r[col], r[i]);
            }
        }
        let mut x = [L::s(0.0); 5];
        for i in (0..5).rev() {
            let mut s = r[i];
            for k in i + 1..5 {
                s = s - m[i][k] * x[k];
            }
            let zero = [m[i][i].0[0].abs() < 1e-300, m[i][i].0[1].abs() < 1e-300];
            x[i] = L::sel(zero, L::s(0.0), s * inv[i]);
        }
        x
    }

    /// [`solve5_lanes`] in SSE2's registers (x86-64's baseline, no more assumed): each
    /// lane's pivot found by comparing both lanes at once and the rows swapped under a mask,
    /// a step's rows updated unmasked where both lanes take it, a column at a time; the same
    /// operations in each lane in the same order, so the same results to the bit. On x86-64
    /// the lanes' form is compiled to scalar code: its per-lane pivots and selects become a
    /// branch and a scalar multiply and subtract per lane and entry, the matrix kept in
    /// memory and indexed by a loop over the columns (decisions.md R-HI-PAIRS).
    #[cfg(target_arch = "x86_64")]
    #[allow(unsafe_code, clippy::needless_range_loop)]
    pub(super) mod sse2 {
        use super::L;
        use std::arch::x86_64::*;

        #[inline(always)]
        fn v(x: L) -> __m128d {
            // SAFETY: SSE2 is in the x86-64 baseline; no memory is touched.
            unsafe { _mm_set_pd(x.0[1], x.0[0]) }
        }

        #[inline(always)]
        fn l(x: __m128d) -> L {
            // SAFETY: SSE2 is in the x86-64 baseline; no memory is touched.
            unsafe { L([_mm_cvtsd_f64(x), _mm_cvtsd_f64(_mm_unpackhi_pd(x, x))]) }
        }

        /// Each lane `a`'s where `m` is set, else `b`'s.
        #[inline(always)]
        fn sel(m: __m128d, a: __m128d, b: __m128d) -> __m128d {
            // SAFETY: SSE2 is in the x86-64 baseline; no memory is touched.
            unsafe { _mm_or_pd(_mm_and_pd(m, a), _mm_andnot_pd(m, b)) }
        }

        /// `x` and `y` swapped in the lanes `m` sets.
        #[inline(always)]
        fn swap(x: &mut __m128d, y: &mut __m128d, m: __m128d) {
            // SAFETY: SSE2 is in the x86-64 baseline; no memory is touched.
            unsafe {
                let t = _mm_and_pd(_mm_xor_pd(*x, *y), m);
                *x = _mm_xor_pd(*x, t);
                *y = _mm_xor_pd(*y, t);
            }
        }

        /// One column's step of the elimination: its pivots, rows swapped, the rows below
        /// it updated. A step a column (`COL` a constant) so that the compiler unrolls
        /// every loop and keeps the matrix in registers where it can (a loop over the
        /// columns kept it in memory, indexed).
        #[inline(always)]
        fn column<const COL: usize>(
            m: &mut [[__m128d; 5]; 5],
            r: &mut [__m128d; 5],
            inv: &mut [__m128d; 5],
        ) {
            // SAFETY: SSE2 is in the x86-64 baseline; no memory is touched.
            unsafe {
                let sign = _mm_set1_pd(-0.0);
                // Each lane's pivot row (the first of the largest, as the scalar's `>`
                // keeps): MAXPD gives its first operand where it is the greater, else the
                // second (a NaN included), the scalar's comparison.
                let mut best = _mm_andnot_pd(sign, m[COL][COL]);
                let mut at = _mm_set1_pd(COL as f64);
                for i in COL + 1..5 {
                    let a = _mm_andnot_pd(sign, m[i][COL]);
                    let gt = _mm_cmpgt_pd(a, best);
                    best = _mm_max_pd(a, best);
                    at = sel(gt, _mm_set1_pd(i as f64), at);
                }
                if _mm_movemask_pd(_mm_cmpneq_pd(at, _mm_set1_pd(COL as f64))) != 0 {
                    for i in COL + 1..5 {
                        let e = _mm_cmpeq_pd(at, _mm_set1_pd(i as f64));
                        if _mm_movemask_pd(e) != 0 {
                            // (Columns before `COL` are read no more.)
                            for c in COL..5 {
                                let (mut x, mut y) = (m[COL][c], m[i][c]);
                                swap(&mut x, &mut y, e);
                                (m[COL][c], m[i][c]) = (x, y);
                            }
                            let (mut x, mut y) = (r[COL], r[i]);
                            swap(&mut x, &mut y, e);
                            (r[COL], r[i]) = (x, y);
                        }
                    }
                }
                let d = m[COL][COL];
                let live = _mm_cmpnlt_pd(_mm_andnot_pd(sign, d), _mm_set1_pd(1e-300));
                inv[COL] = _mm_and_pd(live, _mm_div_pd(_mm_set1_pd(1.0), d));
                let pivot = m[COL];
                let rc = r[COL];
                for i in COL + 1..5 {
                    let f = _mm_mul_pd(m[i][COL], inv[COL]);
                    let go = _mm_and_pd(live, _mm_cmpneq_pd(f, _mm_setzero_pd()));
                    // (Column `COL` itself is read no more below the pivot.)
                    match _mm_movemask_pd(go) {
                        3 => {
                            for c in COL + 1..5 {
                                m[i][c] = _mm_sub_pd(m[i][c], _mm_mul_pd(f, pivot[c]));
                            }
                            r[i] = _mm_sub_pd(r[i], _mm_mul_pd(f, rc));
                        }
                        0 => {}
                        _ => {
                            for c in COL + 1..5 {
                                let n = _mm_sub_pd(m[i][c], _mm_mul_pd(f, pivot[c]));
                                m[i][c] = sel(go, n, m[i][c]);
                            }
                            r[i] = sel(go, _mm_sub_pd(r[i], _mm_mul_pd(f, rc)), r[i]);
                        }
                    }
                }
            }
        }

        /// Back substitution's row `I`.
        #[inline(always)]
        fn back<const I: usize>(
            m: &[[__m128d; 5]; 5],
            r: &[__m128d; 5],
            inv: &[__m128d; 5],
            x: &mut [__m128d; 5],
        ) {
            // SAFETY: SSE2 is in the x86-64 baseline; no memory is touched.
            unsafe {
                let mut s = r[I];
                for k in I + 1..5 {
                    s = _mm_sub_pd(s, _mm_mul_pd(m[I][k], x[k]));
                }
                let z = _mm_cmplt_pd(
                    _mm_andnot_pd(_mm_set1_pd(-0.0), m[I][I]),
                    _mm_set1_pd(1e-300),
                );
                x[I] = _mm_andnot_pd(z, _mm_mul_pd(s, inv[I]));
            }
        }

        #[inline(always)]
        pub(in super::super) fn solve5(m: [[L; 5]; 5], r: [L; 5]) -> [L; 5] {
            let mut m = m.map(|row| row.map(v));
            let mut r = r.map(v);
            // SAFETY: SSE2 is in the x86-64 baseline; no memory is touched.
            let zero = unsafe { _mm_setzero_pd() };
            let mut inv = [zero; 5];
            column::<0>(&mut m, &mut r, &mut inv);
            column::<1>(&mut m, &mut r, &mut inv);
            column::<2>(&mut m, &mut r, &mut inv);
            column::<3>(&mut m, &mut r, &mut inv);
            column::<4>(&mut m, &mut r, &mut inv);
            let mut x = [zero; 5];
            back::<4>(&m, &r, &inv, &mut x);
            back::<3>(&m, &r, &inv, &mut x);
            back::<2>(&m, &r, &inv, &mut x);
            back::<1>(&m, &r, &inv, &mut x);
            back::<0>(&m, &r, &inv, &mut x);
            x.map(l)
        }
    }
}

/// Where [`VcfCircuit::eval_full`] puts the Jacobian and, if asked, the output's gradient.
type JacobianOut<'a> = (
    &'a mut [[f64; STATES]; STATES],
    Option<&'a mut [f64; STATES]>,
);

/// The default prewarping limit, Hz ([`Vcf::prewarp_hz`]).
pub const PREWARP_HZ: f64 = 16e3;

/// FILTER MODE's direct branch (`filter-mode.lib`): the bus's Norton current through this
/// transimpedance, ohms, the filter's own passband (its output against that current) at
/// EMPHASIS 0, so that HI cancels the passband there as the reference's does (session HP:
/// HI = V - 1.002 LO). From ngspice, the filter as the voice has it (its trims,
/// `filter_cal::CALIBRATED`, and every mixer channel's resistor on the bus,
/// `filter_cal::G_BUS_OFF`): the output against a channel's Norton current at the control
/// node's +6 V, 300 to 500 Hz, between the output's coupling and the corner (23.61K; 23.66K
/// at +3 V, 200 to 300 Hz). One channel alone on the bus would give 26.9K: the other
/// channels' resistors share the current, whether on or off (on, a VOLUME pot's few
/// kilohms in series; with NOISE on, the passband is 0.15 dB higher).
pub const MODE_RT: f64 = 23.6e3;
/// Its coupling, Hz, where HI's deep bass comes back as the reference's does (session HP).
/// What HI hears below 100 Hz is the direct branch against LO, which leads it there (the
/// output's coupling, C5/C1, is LO's alone). The reference's direct branch leads its MIX
/// output as a 6.8 Hz coupling would, but MIX is not the bus's Norton current; against the
/// reference's own LO, this corner matches it within 0.3 degrees and 0.1 dB from 15 to 80
/// Hz (6.8 Hz: 13 degrees and 0.8 dB short at 15 Hz, HI's lows 3 dB short at 30 Hz).
pub const MODE_HZ: f64 = 3.0;

/// FILTER MODE, which the original does not have: what the filter's output is.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum FilterMode {
    /// The low-pass, as drawn: the output from the stage FILTER POLES picks.
    #[default]
    Lo,
    /// The hardware reference's high-pass, 0.3's HI (decisions.md R46): the mixer's output less
    /// the low-pass. No longer on the panel; a session or preset saved with it keeps it.
    Hi,
    /// A band-pass mixed from the ladder's stages, FILTER POLES its slopes.
    Band,
    /// STEEP HIGH: a high-pass mixed from the ladder's stages, 6 dB an octave a pole.
    High,
    /// NOTCH: the low-pass and the high-pass of the same order together, mixed from the
    /// ladder's stages; the loop's feedback moves its poles, not its zeros, so that it stays at
    /// the corner whatever the emphasis.
    Notch,
}

/// FILTER POLES's default: the fourth stage, the filter as drawn.
pub const POLES: u8 = 4;

/// How long a change of FILTER MODE or FILTER POLES crossfades from the old output to the new,
/// seconds: the outputs are different signals, and a switch between them at once clicks.
pub const SHAPE_FADE: f64 = 0.005;

/// The band-pass's gains, by FILTER POLES (1 and 2 alike): the open ladder's peak at 0 dB
/// (G (1 - G), G^2 (1 - G) and G^2 (1 - G)^2 of a stage's G = 1 / (1 + s) peak at 1/2,
/// 2 / (3 sqrt 3) and 1/4).
const BAND_GAIN: [f64; 4] = [2.0, 2.0, 2.598_076_211_353_316, 4.0];

/// The mixes from the ladder's stages (decisions.md R-POLES), from `d`, each stage's input
/// less its output in its pair's tanh, its capacitor's current (the input pair's output for
/// the first's input): with s0 the first stage's drive and s1..s4 the stages' outputs, d[j] =
/// s(j) - s(j+1). STEEP HIGH is (1 - G)^n of the drive, the nth difference of s; BAND is
/// G (1 - G) (1 and 2 poles), G^2 (1 - G) (3) or G^2 (1 - G)^2 (4) of it. NOTCH is
/// G^2 + (1 - G)^2 = (1 + s^2) / (1 + s)^2 at 1 and 2 poles, that squared at 4 (G^4 + 2 G^2 (1 -
/// G)^2 + (1 - G)^4), and at 3 the 2-pole notch through one stage more (G^3 + G (1 - G)^2): its
/// low-pass terms the stages' outputs themselves, `s` (s[2] to s[4]; the others unused).
pub(crate) fn mix(mode: FilterMode, poles: u8, d: [f64; 4], s: [f64; 5]) -> f64 {
    let n = poles.clamp(1, 4);
    match mode {
        FilterMode::Notch => match n {
            1 | 2 => s[2] + d[0] - d[1],
            3 => s[3] + d[1] - d[2],
            _ => s[4] + 2.0 * (d[2] - d[3]) + d[0] - 3.0 * d[1] + 3.0 * d[2] - d[3],
        },
        FilterMode::High => match n {
            1 => d[0],
            2 => d[0] - d[1],
            3 => d[0] - 2.0 * d[1] + d[2],
            _ => d[0] - 3.0 * d[1] + 3.0 * d[2] - d[3],
        },
        _ => {
            BAND_GAIN[usize::from(n) - 1]
                * match n {
                    1 | 2 => d[1],
                    3 => d[2],
                    _ => d[2] - d[3],
                }
        }
    }
}

/// What the filter's output is: FILTER MODE and FILTER POLES.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
struct Shape {
    mode: FilterMode,
    poles: u8,
}

impl Shape {
    fn index(self) -> usize {
        self.mode as usize * 4 + usize::from(self.poles - 1)
    }
    fn at(i: usize) -> Self {
        Self {
            mode: [
                FilterMode::Lo,
                FilterMode::Hi,
                FilterMode::Band,
                FilterMode::High,
                FilterMode::Notch,
            ][i / 4],
            poles: (i % 4 + 1) as u8,
        }
    }

    const DRAWN: Shape = Shape {
        mode: FilterMode::Lo,
        poles: POLES,
    };

    /// The output as drawn, the fourth stage's (and HI from it).
    fn drawn(self) -> bool {
        matches!(self.mode, FilterMode::Lo | FilterMode::Hi) && self.poles == POLES
    }
}

/// The filter in real time.
#[derive(Debug, Clone)]
pub struct Vcf {
    pub circuit: VcfCircuit,
    pub expo: FilterExpo,
    pub celsius: f64,
    /// Prewarping: the ladder's time constants are scaled so that the trapezoidal rule
    /// puts its corner (I1 / 4 C Vt, where the resonance lies) at the circuit's frequency,
    /// for corners up to this frequency in Hz; above it, the audio band is kept closer by
    /// prewarping at this frequency instead. 0 turns prewarping off
    /// (`docs/circuit/numerics.md`).
    pub prewarp_hz: f64,
    oversample: usize,
    h: f64,
    y: [f64; STATES],
    /// The derivatives at the last step's end (the trapezoidal rule's left side).
    f_prev: Option<[f64; STATES]>,
    /// The ladder's bias for the last (i0, celsius).
    bias: (f64, f64, LadderBias),
    /// Its temperature's part, for the ladder's transistor, V_bc and temperature it was
    /// worked out for (performance: the bias is worked out again whenever the tail current
    /// moves, a contour's every sample, the temperature seldom).
    ladder_at: Option<(Bjt, f64, f64, LadderAt)>,
    up_n: Interpolator,
    up_g: Interpolator,
    down: Decimator,
    /// The caller consumes the oversampled output through HI's split VCA instead.
    pub split_output: bool,
    /// Another oversampling and its resamplers ([`Vcf::prepare`], [`Vcf::set_oversample`]).
    other: usize,
    other_rs: (Interpolator, Interpolator, Decimator),
    /// Potato: its ladder bias table (made by [`Vcf::prepare`] for the ladder and
    /// temperature then) and Newton's tolerance ([`Vcf::set_quality`]).
    bias_table: std::sync::Arc<Vec<LadderBias>>,
    bias_key: [u64; 2],
    potato: bool,
    /// The loop's elimination by its pivots' reciprocals (every mode but No Compromises).
    recip: bool,
    tol: f64,
    /// Newton iterations taken in the last output sample (for tests and benchmarks).
    pub last_iterations: usize,
    /// The pairs' last solutions: warm starts for the next evaluation.
    zs: [PairWarm; 5],
    /// The plug-in's DRIVE ([`Drive::gain`]; 1, the circuit).
    gain: f64,
    /// The prewarping factor for the present bias, and the limit it was taken at.
    warp: Option<(f64, f64)>,
    /// The loop's Jacobian and the output's gradient, kept from step to step: the entries
    /// that are always zero stay zero, and the rest are written at each evaluation.
    jac: [[f64; STATES]; STATES],
    gout: [f64; STATES],
    /// The bus's conductance as last given, how many samples in a row it has been the same,
    /// and its resampler's outputs then: once the resampler's whole line holds it, the same
    /// outputs again (decisions.md R11).
    g_held: (f64, usize, [f64; 8]),
    /// FILTER MODE and FILTER POLES ([`Vcf::set_shape`]), and the one being faded from with
    /// what is left of its share.
    shape: Shape,
    fade: Option<([f64; 20], f64)>,
    /// The direct branch's coupling (FILTER MODE's HI): its capacitor's voltage and its last
    /// input, V.
    mode: (f64, f64),
    /// The mixes' fourth stage ([`Vcf::follow_free`]): the third stage's output and an unloaded
    /// fourth stage's following it, in their pairs' tanh, at the last step's end; none while
    /// no mix is heard.
    free: Option<(f64, f64)>,
}

/// The loop Jacobian has a fixed pattern. Visit only live columns in
/// ascending order, with constant bounds for the short ladder rows.
#[inline(always)]
fn correct(
    mut f: [f64; STATES],
    jac: &[[f64; STATES]; STATES],
    dy: &[f64; STATES],
) -> [f64; STATES] {
    let mut row = |i: usize, cols: &[usize]| {
        for &k in cols {
            f[i] -= jac[i][k] * dy[k];
        }
    };
    row(0, &[0, W, Q10, NT, VB, Q27]);
    row(1, &[0, 1]);
    row(2, &[1, 2]);
    row(3, &[2, 3, W]);
    row(W, &[2, 3, W]);
    for i in Q10..STATES {
        row(i, &[W, Q10, NT, VB, Q27]);
    }
    f
}

/// Samples the bus's conductance must hold before its resampler's outputs are taken as
/// held: at least its longest halfband's taps (79), at the sample rate.
const G_HOLD: usize = 80;

impl Vcf {
    pub fn new(sample_rate: f64, oversample: usize) -> Vcf {
        let up_n = Interpolator::new(oversample);
        let os = up_n.factor();
        Vcf {
            circuit: VcfCircuit::default(),
            expo: FilterExpo::default(),
            celsius: 25.0,
            prewarp_hz: PREWARP_HZ,
            oversample: os,
            h: 1.0 / (sample_rate * os as f64),
            y: [0.0; STATES],
            f_prev: None,
            bias: (f64::NAN, f64::NAN, VcfCircuit::default().bias(0.0, 25.0)),
            ladder_at: None,
            up_n,
            up_g: Interpolator::new(os),
            down: Decimator::new(os),
            split_output: false,
            other: os,
            other_rs: (
                Interpolator::new(os),
                Interpolator::new(os),
                Decimator::new(os),
            ),
            bias_table: std::sync::Arc::new(Vec::new()),
            bias_key: [0; 2],
            potato: false,
            recip: false,
            tol: 1e-10,
            last_iterations: 0,
            zs: [PairWarm::COLD; 5],
            gain: 1.0,
            warp: None,
            jac: [[0.0; STATES]; STATES],
            gout: [0.0; STATES],
            g_held: (f64::NAN, 0, [0.0; 8]),
            shape: Shape::DRAWN,
            fade: None,
            mode: (0.0, 0.0),
            free: None,
        }
    }

    /// Prepares a second oversampling factor (1, 2, 4 or 8) to switch to while it plays
    /// ([`Vcf::set_oversample`]; not on the audio thread: its resamplers are made here).
    /// They are Potato's: sparse halfbands ([`crate::resample::Halfband::sparse`]).
    pub fn prepare(&mut self, oversample: usize) {
        let up = Interpolator::sparse(oversample);
        self.other = up.factor();
        self.other_rs = (
            up,
            Interpolator::sparse(oversample),
            Decimator::sparse(oversample),
        );
        let (a, b) = BIAS_LN;
        let (circuit, celsius) = (self.circuit, self.celsius);
        let key = VcfCircuit {
            r14: 0.0,
            ..circuit
        };
        self.bias_table = BIAS_TABLES.get((key, celsius.to_bits()), || {
            (0..BIAS_POINTS)
                .map(|k| {
                    let ln = a + (b - a) * k as f64 / (BIAS_POINTS - 1) as f64;
                    circuit.bias(libm::exp(ln), celsius)
                })
                .collect()
        });
        self.bias_key = [self.celsius.to_bits(), self.circuit.c.to_bits()];
    }

    /// The plug-in's DRIVE (its decisions.md R45): the input pair's view of the bus's
    /// current across R54 times `gain` ([`Drive::gain`]); 1 is the circuit.
    pub fn set_drive(&mut self, gain: f64) {
        self.gain = gain;
    }

    /// The quality mode, from the next sample (switchable while it plays): in Potato the
    /// ladder's bias from its table, the pairs' tanh taken at once ([`plain_pair`]) and each
    /// step at most two Newton iterations to 1e-4 V (from twenty to 1e-10: one alone
    /// lets a self-oscillating filter stray).
    pub fn set_quality(&mut self, q: crate::voice::Quality) {
        self.recip = q != crate::voice::Quality::NoCompromises;
        let potato = q == crate::voice::Quality::Potato;
        if potato != self.potato {
            self.potato = potato;
            self.tol = if potato { 1e-4 } else { 1e-10 };
            // (The bias taken again at the next sample.)
            self.bias.0 = f64::NAN;
        }
    }

    /// The ladder's bias for `i0` from Potato's table, if it has it.
    fn table_bias(&self, i0: f64) -> Option<LadderBias> {
        if self.bias_table.is_empty()
            || self.bias_key != [self.celsius.to_bits(), self.circuit.c.to_bits()]
            || i0 <= 0.0
        {
            return None;
        }
        let (a, b) = BIAS_LN;
        let f = (libm::log(i0) - a) / (b - a) * (BIAS_POINTS - 1) as f64;
        if !(0.0..(BIAS_POINTS - 1) as f64).contains(&f) {
            return None;
        }
        let i = f as usize;
        Some(self.bias_table[i].lerp(&self.bias_table[i + 1], f - i as f64))
    }

    /// Runs at this oversampling from the next sample, if it is this one's or the prepared
    /// one's (otherwise nothing changes): the loop's states carry on; the resamplers start
    /// again from silence (Potato).
    pub fn set_oversample(&mut self, oversample: usize) {
        if oversample == self.oversample || oversample != self.other {
            return;
        }
        let rate_h = self.h * self.oversample as f64;
        std::mem::swap(&mut self.up_n, &mut self.other_rs.0);
        std::mem::swap(&mut self.up_g, &mut self.other_rs.1);
        std::mem::swap(&mut self.down, &mut self.other_rs.2);
        self.other = self.oversample;
        self.oversample = oversample;
        self.h = rate_h / oversample as f64;
        self.up_n.reset();
        self.up_g.reset();
        self.down.reset();
        self.f_prev = None;
        self.warp = None;
        self.g_held = (f64::NAN, 0, [0.0; 8]);
    }

    pub fn reset(&mut self) {
        self.zs = [PairWarm::COLD; 5];
        self.y = [0.0; STATES];
        self.f_prev = None;
        self.up_n.reset();
        self.up_g.reset();
        self.down.reset();
        self.g_held = (f64::NAN, 0, [0.0; 8]);
        self.mode = (0.0, 0.0);
        self.fade = None;
        self.free = None;
    }

    /// Delay through the resamplers, in output samples.
    pub fn latency(&self) -> f64 {
        self.up_n.delay() + self.down.delay()
    }

    /// The loop's state (see [`STATES`]).
    pub fn state(&self) -> &[f64; STATES] {
        &self.y
    }

    /// The output's change from its resting voltage (Q7's collector), in volts, for one
    /// output sample of the mixer bus (the Norton current `i_bus` its switched-on channels
    /// push into it, and their total conductance `g_bus`) and the ladder current `i0`; with
    /// [`Vcf::high_pass`], FILTER MODE's HI instead.
    pub fn tick(&mut self, i_bus: f64, g_bus: f64, i0: f64) -> f64 {
        self.tick_into(i_bus, g_bus, i0, None)
    }

    /// [`Vcf::tick`], its samples at the loop's rate (as many as its oversampling) also
    /// written to `xs`, before its decimator: for ULTRA's VCA, which runs at the filter's rate
    /// (decisions.md R-BLEP, ULTRA's VCA at 4x).
    pub fn tick_oversampled(&mut self, i_bus: f64, g_bus: f64, i0: f64, xs: &mut [f64; 8]) -> f64 {
        self.tick_into(i_bus, g_bus, i0, Some(xs))
    }

    /// [`Vcf::tick`] with FEEDBACK's loop closed at the loop's rate (decisions.md
    /// R-FEEDBACK-LOOP): `i_fed` (A) added to the bus at each step, and `fed(k, v)` given the
    /// step's output, its index from 0, for the next step's current. No resampler is between
    /// a step's output and the next step's input; the bus's own current `i_bus` is
    /// upsampled as in [`Vcf::tick`].
    pub fn tick_fed(
        &mut self,
        i_bus: f64,
        g_bus: f64,
        i0: f64,
        i_fed: &mut f64,
        mut fed: impl FnMut(usize, f64) -> f64,
    ) -> f64 {
        let mut laps = crate::prof::Laps::start();
        let mut ns = [0.0f64; 8];
        let mut gs = [0.0f64; 8];
        self.up_n.push(i_bus, &mut ns);
        self.conductance(g_bus, &mut gs);
        laps.lap(Part::FilterResample);
        let mut out = 0.0;
        let mut iters = 0;
        for k in 0..self.oversample {
            let i_n = ns[k] + *i_fed;
            let v = self.step(i_n, gs[k].max(0.0), i0, &mut iters, &mut laps);
            let v = self.filter_mode(i_n, v);
            if let Some(o) = self.down.push(v) {
                out = o;
            }
            laps.lap(Part::FilterResample);
            *i_fed = fed(k, v);
        }
        self.last_iterations = iters;
        out
    }

    /// The filter's oversampling.
    pub fn oversample(&self) -> usize {
        self.oversample
    }

    fn tick_into(&mut self, i_bus: f64, g_bus: f64, i0: f64, mut xs: Option<&mut [f64; 8]>) -> f64 {
        let mut laps = crate::prof::Laps::start();
        let mut ns = [0.0f64; 8];
        let mut gs = [0.0f64; 8];
        self.up_n.push(i_bus, &mut ns);
        self.conductance(g_bus, &mut gs);
        laps.lap(Part::FilterResample);
        let mut out = 0.0;
        let mut iters = 0;
        for k in 0..self.oversample {
            let v = self.step(ns[k], gs[k].max(0.0), i0, &mut iters, &mut laps);
            let v = self.filter_mode(ns[k], v);
            if let Some(xs) = xs.as_deref_mut() {
                xs[k] = v;
            }
            if !self.split_output
                && let Some(o) = self.down.push(v)
            {
                out = o;
            }
            laps.lap(Part::FilterResample);
        }
        self.last_iterations = iters;
        out
    }

    /// The bus's conductance `g_bus` at the loop's rate into `gs`: once its resampler's whole
    /// line holds it, the same outputs again (decisions.md R11).
    fn conductance(&mut self, g_bus: f64, gs: &mut [f64; 8]) {
        let (g, n, held) = self.g_held;
        if g_bus.to_bits() == g.to_bits() && n >= G_HOLD {
            *gs = held;
        } else {
            self.up_g.push(g_bus, gs);
            let n = if g_bus.to_bits() == g.to_bits() {
                n + 1
            } else {
                0
            };
            self.g_held = (g_bus, n, *gs);
        }
    }

    /// FILTER MODE and FILTER POLES (decisions.md R46, R-POLES), from the next step: a change
    /// crossfades from the old output to the new over [`SHAPE_FADE`], unless the filter has not
    /// run since it was made or reset (a session's or preset's starts as saved). `poles` is 1
    /// to 4.
    pub fn set_shape(&mut self, mode: FilterMode, poles: u8) {
        let shape = Shape {
            mode,
            poles: poles.clamp(1, 4),
        };
        if shape != self.shape {
            self.fade = self.f_prev.map(|_| {
                let (mut weights, left) = self.fade.unwrap_or(([0.0; 20], 0.0));
                for w in &mut weights {
                    *w *= left;
                }
                weights[self.shape.index()] += 1.0 - left;
                (weights, 1.0)
            });
            self.shape = shape;
        }
    }

    /// FILTER MODE at HI (0.3's high-pass, decisions.md R46).
    pub fn high_pass(&self) -> bool {
        self.shape.mode == FilterMode::Hi
    }

    /// The output over one step from the loop's (`v`, the fourth stage's through the gain
    /// recovery amplifier), at the loop's rate so that HI's two branches line up: the direct
    /// branch's coupling (trapezoidal, as the loop) charged in every mode, as its capacitor
    /// would be; then [`Vcf::shaped`], crossfaded from the last shape while a change fades.
    fn filter_mode(&mut self, i_n: f64, v: f64) -> f64 {
        let x = MODE_RT * i_n;
        let a = core::f64::consts::PI * MODE_HZ * self.h;
        let (q, x0) = self.mode;
        let q = (q * (1.0 - a) + a * (x + x0)) / (1.0 + a);
        self.mode = (q, x);
        let mix = |s: Shape| {
            matches!(
                s.mode,
                FilterMode::Band | FilterMode::High | FilterMode::Notch
            )
        };
        if mix(self.shape)
            || self.fade.is_some_and(|(weights, _)| {
                weights
                    .iter()
                    .enumerate()
                    .any(|(i, w)| *w > 0.0 && mix(Shape::at(i)))
            })
        {
            self.follow_free();
        } else {
            self.free = None;
        }
        let now = self.shaped(self.shape, v, x - q);
        match self.fade {
            None => now,
            Some((from, left)) => {
                let then = from
                    .iter()
                    .enumerate()
                    .filter(|(_, w)| **w > 0.0)
                    .map(|(i, w)| w * self.shaped(Shape::at(i), v, x - q))
                    .sum::<f64>();
                let left = left - self.h / SHAPE_FADE;
                self.fade = (left > 0.0).then_some((from, left));
                let left = left.max(0.0);
                then * left + now * (1.0 - left)
            }
        }
    }

    /// The mixes' fourth stage over one step: the drawn fourth stage is loaded by the output's
    /// followers (R31/R38 through C5/C1), which takes from its bass, so that a mix of it with
    /// the stages below leaves their bass behind (STEEP HIGH at 4 poles 30 dB down only two
    /// octaves under a low corner). The mixes take this one instead: the fourth stage as the
    /// others are, its own pair's slope at rest, following the third (trapezoidal, as the
    /// loop, with its prewarping). It runs only while a mix is heard (the drawn filter costs
    /// what it did); a change into one starts it from the loaded stage's output over its share
    /// of the passband ([`Vcf::fourth_share`]).
    fn follow_free(&mut self) {
        let bias = &self.bias.2;
        let volts = 2.0 * bias.vt_stage[3] + bias.v_stage[3];
        let third = crate::fast::tanh(self.y[2] / (2.0 * bias.vt_stage[2] + bias.v_stage[2]));
        let Some((before, out)) = self.free else {
            let fourth = crate::fast::tanh(self.y[3] / volts) / self.fourth_share();
            self.free = Some((third, fourth));
            return;
        };
        let p = self.warp.map_or(1.0, |(_, p)| p);
        let tau = 2.0 * bias.c_stage[3] * volts / (p * bias.e[3]);
        let a = self.h / (2.0 * tau);
        let out = (out * (1.0 - a) + a * (third + before)) / (1.0 + a);
        self.free = Some((third, out));
    }

    /// The share of the fourth stage's passband the output's followers leave it (R31/R38 and
    /// their base currents against its emitter current, through its pair's slope at rest).
    fn fourth_share(&self) -> f64 {
        let bias = &self.bias.2;
        let volts = 2.0 * bias.vt_stage[3] + bias.v_stage[3];
        let (_, dib) = table_hermite(&OUT_DIB, OUT_DIB_MIN, OUT_DIB_STEP, 0.0);
        bias.e[3] / (bias.e[3] + volts * (1.0 / self.circuit.r31 + dib))
    }

    /// The output in `shape` (decisions.md R-POLES) from the loop's `v` and HI's direct branch
    /// `direct`, at the loop's state after its step. LO at 4 poles is `v` itself (and HI
    /// `direct - v`, as 0.3's). The emphasis is still taken from the fourth stage, as drawn:
    /// the loop resonates at every setting, and is the same whatever the setting.
    ///
    /// The other settings are read by a gain recovery amplifier like the drawn one, that
    /// loads nothing. Its level is the drawn output's: the followers' R31/R38 load the fourth
    /// stage (at the lowest cutoffs, where the ladder's current is a few microamperes, it
    /// loses 4 dB to them), so the others are taken down by as much. LO at 1 to 3 poles: the
    /// drawn amplifier's followers' bases (W) moved by the difference between that stage's
    /// capacitor and the fourth's, through C5/C1's charge as it is, and the output by the
    /// amplifier's current's change through its loads (R3, and R7 less what of it the
    /// emphasis path takes back). BAND and STEEP HIGH: the mixes of the stages' capacitor
    /// currents ([`mix`]), nothing at DC, through the amplifier into the same loads.
    fn shaped(&self, shape: Shape, v: f64, direct: f64) -> f64 {
        let lo = if shape.drawn() {
            v
        } else {
            let y = &self.y;
            let c = &self.circuit;
            let bias = &self.bias.2;
            // The fourth stage's pair's slope at rest, 1 / (2Vt + its drop), and the share
            // of its passband the followers leave it.
            let volts = 2.0 * bias.vt_stage[3] + bias.v_stage[3];
            let loaded = self.fourth_share();
            let r_tot = c.r7 + c.r14 + c.r73 * (1.0 - c.r73_pos) + c.r73 * c.r73_pos + c.r76;
            let gain = -(c.r7 + c.r3) + c.r7 * c.r7 / r_tot;
            let amp = |w: f64| table_hermite(&OUT_DI, OUT_DI_MIN, OUT_DI_STEP, w).0;
            match shape.mode {
                FilterMode::Lo | FilterMode::Hi => {
                    let w = y[W] - y[3] + loaded * y[usize::from(shape.poles) - 1];
                    v + gain * (amp(w) - amp(y[W]))
                }
                FilterMode::Band | FilterMode::High | FilterMode::Notch => {
                    // Each stage's capacitor current over its emitter current, in its pair's
                    // tanh: 2C dx/dt = E (in - out); the fourth's unloaded
                    // ([`Vcf::follow_free`]).
                    let f = self.f_prev.unwrap_or([0.0; STATES]);
                    let p = self.warp.map_or(1.0, |(_, p)| p);
                    let d = core::array::from_fn(|j| {
                        if j == 3 {
                            self.free.map_or(0.0, |(third, fourth)| third - fourth)
                        } else {
                            2.0 * bias.c_stage[j] * f[j] / (p * bias.e[j])
                        }
                    });
                    // NOTCH's low-pass terms: the second stage's output, and the third's and the
                    // unloaded fourth's ([`Vcf::follow_free`]).
                    let s = if shape.mode == FilterMode::Notch {
                        let (third, fourth) = self.free.unwrap_or((0.0, 0.0));
                        let second =
                            crate::fast::tanh(y[1] / (2.0 * bias.vt_stage[1] + bias.v_stage[1]));
                        [0.0, 0.0, second, third, fourth]
                    } else {
                        [0.0; 5]
                    };
                    let w = loaded * volts * mix(shape.mode, shape.poles, d, s);
                    gain * (amp(w) - amp(0.0))
                }
            }
        };
        if shape.mode == FilterMode::Hi {
            direct - lo
        } else {
            lo
        }
    }

    fn drive(&mut self, i_n: f64, g_n: f64, i0: f64) -> Drive {
        if self.bias.0 != i0 || self.bias.1 != self.celsius {
            let from_table = if self.potato {
                self.table_bias(i0)
            } else {
                None
            };
            let bias = match from_table {
                Some(b) => b,
                None => {
                    let c = &self.circuit;
                    let key = (c.ladder, c.ladder_vbc.to_bits(), self.celsius.to_bits());
                    let at = match self.ladder_at {
                        Some((q, vbc, t, at)) if (q, vbc.to_bits(), t.to_bits()) == key => at,
                        _ => {
                            let at = c.ladder_at(self.celsius);
                            self.ladder_at = Some((c.ladder, c.ladder_vbc, self.celsius, at));
                            at
                        }
                    };
                    c.bias_at(i0, &at)
                }
            };
            self.bias = (i0, self.celsius, bias);
            self.warp = None;
        }
        let bias = self.bias.2;
        // The prewarping factor follows the bias (and the rate and limit).
        if let Some((hz, p)) = self.warp
            && hz == self.prewarp_hz
        {
            return Drive {
                i_n,
                g_n,
                bias,
                p,
                plain: self.potato,
                gain: self.gain,
            };
        }
        let p = if self.prewarp_hz > 0.0 {
            let corner = bias.e[0] / (4.0 * bias.c_stage[0] * bias.vt_stage[0]);
            let theta = (corner.min(2.0 * core::f64::consts::PI * self.prewarp_hz) * self.h / 2.0)
                .clamp(1e-9, 1.4);
            crate::ulp::tan(theta) / theta
        } else {
            1.0
        };
        self.warp = Some((self.prewarp_hz, p));
        Drive {
            i_n,
            g_n,
            bias,
            p,
            plain: self.potato,
            gain: self.gain,
        }
    }

    /// One trapezoidal step of the whole loop, solved by Newton's method.
    fn step(
        &mut self,
        i_n: f64,
        g_n: f64,
        i0: f64,
        iters: &mut usize,
        laps: &mut crate::prof::Laps,
    ) -> f64 {
        let d = self.drive(i_n, g_n, i0);
        laps.lap(Part::FilterBias);
        let c = self.circuit;
        let h = self.h;
        let y0 = self.y;
        let f_old = match self.f_prev {
            Some(f) => f,
            None => c.eval_from(&y0, &d, None, &mut self.zs).0,
        };
        let mut y = y0;
        for i in 0..STATES {
            y[i] = y0[i] + h * f_old[i];
        }
        let mut done = None;
        // (Potato: at most two iterations, the last's solution then taken to first order as
        // a converged one's, not evaluated again.)
        let iterations = if self.potato { 2 } else { 20 };
        for it in 0..iterations {
            *iters += 1;
            let (fy, out) = c.eval_sparse(
                &y,
                &d,
                Some((&mut self.jac, Some(&mut self.gout))),
                &mut self.zs,
                false,
            );
            laps.lap(Part::FilterEval);
            let mut r = [0.0; STATES];
            for i in 0..STATES {
                r[i] = y[i] - y0[i] - 0.5 * h * (f_old[i] + fy[i]);
            }
            let dy = if self.recip {
                solve_loop::<true>(&self.jac, 0.5 * h, &r)
            } else {
                solve_loop::<false>(&self.jac, 0.5 * h, &r)
            };
            let mut big = 0.0f64;
            for i in 0..STATES {
                y[i] -= dy[i];
                big = big.max(dy[i].abs());
            }
            laps.lap(Part::FilterSolve);
            if big < self.tol || (self.potato && it + 1 == iterations) {
                done = Some((fy, out, dy));
                break;
            }
        }
        if done.is_none() && !self.potato {
            crate::unconverged::note(crate::unconverged::Solver::FilterLoop);
        }
        self.y = y;
        // The derivatives and output at the solution from the last iteration's, to first
        // order: the step was under 1e-10, so what that leaves is far below rounding
        // (performance: one evaluation of the loop fewer a step).
        let (f_new, out) = match done {
            Some((fy, out, dy)) => {
                // (Each row's terms in the order the full product took them, its zero entries
                // left out: they take nothing away.)
                let f = correct(fy, &self.jac, &dy);
                let mut o = out;
                for (g, d) in self.gout[W..].iter().zip(&dy[W..]) {
                    o -= g * d;
                }
                (f, o)
            }
            None => c.eval_from(&y, &d, None, &mut self.zs),
        };
        self.f_prev = Some(f_new);
        laps.lap(Part::FilterSolve);
        out
    }

    /// [`Vcf::tick`] for two filters using the same quality and oversampling. At HI and ULTRA
    /// their Newton eliminations run side by side when both filters are still iterating.
    /// Other filters tick independently. `x` is each one's (bus current, conductance, ladder current).
    pub fn tick_pair(
        a: &mut Vcf,
        b: &mut Vcf,
        xa: (f64, f64, f64),
        xb: (f64, f64, f64),
    ) -> (f64, f64) {
        Vcf::tick_pair_oversampled(a, b, xa, xb, (&mut [0.0; 8], &mut [0.0; 8]))
    }

    /// [`Vcf::tick_pair`], each filter's samples at the loop's rate also written to `xs`, before
    /// its decimator, as [`Vcf::tick_oversampled`].
    pub fn tick_pair_oversampled(
        a: &mut Vcf,
        b: &mut Vcf,
        xa: (f64, f64, f64),
        xb: (f64, f64, f64),
        xs: (&mut [f64; 8], &mut [f64; 8]),
    ) -> (f64, f64) {
        let (xsa, xsb) = xs;
        if !(a.potato == b.potato && a.recip && b.recip && a.oversample == b.oversample) {
            return (
                a.tick_oversampled(xa.0, xa.1, xa.2, xsa),
                b.tick_oversampled(xb.0, xb.1, xb.2, xsb),
            );
        }
        let (nsa, gsa) = a.resampled(xa.0, xa.1);
        let (nsb, gsb) = b.resampled(xb.0, xb.1);
        let (mut oa, mut ob) = (0.0, 0.0);
        let (mut ia, mut ib) = (0, 0);
        // The bias and prewarping depend only on the host-rate control
        // current. Only the mixer's current and load run at the inner rate.
        let mut da = a.drive(nsa[0], gsa[0].max(0.0), xa.2);
        let mut db = b.drive(nsb[0], gsb[0].max(0.0), xb.2);
        for k in 0..a.oversample {
            da.i_n = nsa[k];
            da.g_n = gsa[k].max(0.0);
            db.i_n = nsb[k];
            db.g_n = gsb[k].max(0.0);
            let (va, vb) = Vcf::step_pair((a, &da, &mut ia), (b, &db, &mut ib));
            let va = a.filter_mode(nsa[k], va);
            xsa[k] = va;
            if let Some(o) = if a.split_output {
                None
            } else {
                a.down.push(va)
            } {
                oa = o;
            }
            let vb = b.filter_mode(nsb[k], vb);
            xsb[k] = vb;
            if let Some(o) = if b.split_output {
                None
            } else {
                b.down.push(vb)
            } {
                ob = o;
            }
        }
        a.last_iterations = ia;
        b.last_iterations = ib;
        (oa, ob)
    }

    /// [`Vcf::tick`]'s resampling of the bus current and conductance to the loop's rate.
    fn resampled(&mut self, i_bus: f64, g_bus: f64) -> ([f64; 8], [f64; 8]) {
        let mut ns = [0.0f64; 8];
        let mut gs = [0.0f64; 8];
        self.up_n.push(i_bus, &mut ns);
        let (g, n, held) = self.g_held;
        if g_bus.to_bits() == g.to_bits() && n >= G_HOLD {
            gs = held;
        } else {
            self.up_g.push(g_bus, &mut gs);
            let n = if g_bus.to_bits() == g.to_bits() {
                n + 1
            } else {
                0
            };
            self.g_held = (g_bus, n, gs);
        }
        (ns, gs)
    }

    /// [`Vcf::step`] for a pair. Each filter uses its own convergence test and iteration count.
    fn step_pair(
        (a, da, ia): (&mut Vcf, &Drive, &mut usize),
        (b, db, ib): (&mut Vcf, &Drive, &mut usize),
    ) -> (f64, f64) {
        type Done = Option<([f64; STATES], f64, [f64; STATES])>;
        let (ha, hb) = (a.h, b.h);
        let (y0a, y0b) = (a.y, b.y);
        let fa_old = match a.f_prev {
            Some(f) => f,
            None => a.circuit.eval_from(&y0a, da, None, &mut a.zs).0,
        };
        let fb_old = match b.f_prev {
            Some(f) => f,
            None => b.circuit.eval_from(&y0b, db, None, &mut b.zs).0,
        };
        let (mut ya, mut yb) = (y0a, y0b);
        for i in 0..STATES {
            ya[i] = y0a[i] + ha * fa_old[i];
        }
        for i in 0..STATES {
            yb[i] = y0b[i] + hb * fb_old[i];
        }
        let (mut done_a, mut done_b): (Done, Done) = (None, None);
        let iterations = if a.potato { 2 } else { 20 };
        for it in 0..iterations {
            // Each filter still iterating: its loop evaluated and its residual.
            let res = |v: &mut Vcf,
                       d: &Drive,
                       y: &[f64; STATES],
                       y0: &[f64; STATES],
                       f_old: &[f64; STATES],
                       h: f64,
                       n: &mut usize| {
                *n += 1;
                let (fy, out) = v.circuit.eval_sparse(
                    y,
                    d,
                    Some((&mut v.jac, Some(&mut v.gout))),
                    &mut v.zs,
                    false,
                );
                let mut r = [0.0; STATES];
                for i in 0..STATES {
                    r[i] = y[i] - y0[i] - 0.5 * h * (f_old[i] + fy[i]);
                }
                (fy, out, r)
            };
            let ra = done_a
                .is_none()
                .then(|| res(a, da, &ya, &y0a, &fa_old, ha, ia));
            let rb = done_b
                .is_none()
                .then(|| res(b, db, &yb, &y0b, &fb_old, hb, ib));
            let (dya, dyb) = match (&ra, &rb) {
                (Some(x), Some(z)) => {
                    let [p, q] =
                        solve_loop_pair([&a.jac, &b.jac], [0.5 * ha, 0.5 * hb], [&x.2, &z.2]);
                    (Some(p), Some(q))
                }
                (Some(x), None) => (Some(solve_loop::<true>(&a.jac, 0.5 * ha, &x.2)), None),
                (None, Some(z)) => (None, Some(solve_loop::<true>(&b.jac, 0.5 * hb, &z.2))),
                (None, None) => break,
            };
            let update = |y: &mut [f64; STATES],
                          tol: f64,
                          r: Option<([f64; STATES], f64, [f64; STATES])>,
                          dy: Option<[f64; STATES]>,
                          done: &mut Done| {
                if let (Some((fy, out, _)), Some(dy)) = (r, dy) {
                    let mut big = 0.0f64;
                    for i in 0..STATES {
                        y[i] -= dy[i];
                        big = big.max(dy[i].abs());
                    }
                    if big < tol || (a.potato && it + 1 == iterations) {
                        *done = Some((fy, out, dy));
                    }
                }
            };
            update(&mut ya, a.tol, ra, dya, &mut done_a);
            update(&mut yb, b.tol, rb, dyb, &mut done_b);
            if done_a.is_some() && done_b.is_some() {
                break;
            }
        }
        let finish = |v: &mut Vcf, d: &Drive, y: [f64; STATES], done: Done| {
            if done.is_none() && !v.potato {
                crate::unconverged::note(crate::unconverged::Solver::FilterLoop);
            }
            v.y = y;
            let (f_new, out) = match done {
                Some((fy, out, dy)) => {
                    let f = correct(fy, &v.jac, &dy);
                    let mut o = out;
                    for (g, d) in v.gout[W..].iter().zip(&dy[W..]) {
                        o -= g * d;
                    }
                    (f, o)
                }
                None => v.circuit.eval_from(&y, d, None, &mut v.zs),
            };
            v.f_prev = Some(f_new);
            out
        };
        (finish(a, da, ya, done_a), finish(b, db, yb, done_b))
    }
}

/// The amplifier's two tables have the same grid. Keep each point next
/// to its two slopes and interpolate both currents with the same weights.
#[inline(always)]
fn output_pair(x: f64) -> ((f64, f64), (f64, f64)) {
    use pair::L;
    const N: usize = OUT_DI.len();
    const _: () =
        assert!(OUT_DI_MIN == OUT_DIB_MIN && OUT_DI_STEP == OUT_DIB_STEP && N == OUT_DIB.len());
    static TABLE: [(L, L); N] = {
        let mut t = [(L([0.; 2]), L([0.; 2])); N];
        let mut i = 0;
        while i < N {
            let l = i.saturating_sub(1);
            let r = if i + 1 == N { i } else { i + 1 };
            let span = (r - l) as f64;
            t[i] = (
                L([OUT_DI[i], OUT_DIB[i]]),
                L([
                    (OUT_DI[r] - OUT_DI[l]) / span,
                    (OUT_DIB[r] - OUT_DIB[l]) / span,
                ]),
            );
            i += 1;
        }
        t
    };
    let u = (x - OUT_DI_MIN) / OUT_DI_STEP;
    if !(0.0 < u && u < (N - 1) as f64) {
        return (
            table_hermite(&OUT_DI, OUT_DI_MIN, OUT_DI_STEP, x),
            table_hermite(&OUT_DIB, OUT_DIB_MIN, OUT_DIB_STEP, x),
        );
    }
    let i = (u as usize).min(N - 2);
    let f = u - i as f64;
    let (p0, m0) = TABLE[i];
    let (p1, m1) = TABLE[i + 1];
    let (f2, f3) = (f * f, f * f * f);
    let v = L::s(2.0 * f3 - 3.0 * f2 + 1.0) * p0
        + L::s(f3 - 2.0 * f2 + f) * m0
        + L::s(-2.0 * f3 + 3.0 * f2) * p1
        + L::s(f3 - f2) * m1;
    let d = L::s(6.0 * f2 - 6.0 * f) * p0
        + L::s(3.0 * f2 - 4.0 * f + 1.0) * m0
        + L::s(-6.0 * f2 + 6.0 * f) * p1
        + L::s(3.0 * f2 - 2.0 * f) * m1;
    let slope = d / L::s(OUT_DI_STEP);
    ((v.0[0], slope.0[0]), (v.0[1], slope.0[1]))
}

/// A table's value and slope at x by cubic Hermite interpolation (Catmull-Rom slopes);
/// beyond its ends, continued along the end slope.
pub fn table_hermite(t: &[f64], min: f64, step: f64, x: f64) -> (f64, f64) {
    let n = t.len();
    let u = (x - min) / step;
    if u <= 0.0 {
        let s = (t[1] - t[0]) / step;
        return (t[0] + s * (x - min), s);
    }
    if u >= (n - 1) as f64 {
        let s = (t[n - 1] - t[n - 2]) / step;
        return (t[n - 1] + s * (x - min - step * (n - 1) as f64), s);
    }
    // u is positive here; the integer cast already takes its floor.
    let i = (u as usize).min(n - 2);
    let f = u - i as f64;
    let m = |k: usize| {
        let a = if k == 0 { t[0] } else { t[k - 1] };
        let b = if k + 1 >= n { t[n - 1] } else { t[k + 1] };
        let span = if k == 0 || k + 1 >= n { 1.0 } else { 2.0 };
        (b - a) / span
    };
    let (p0, p1, m0, m1) = (t[i], t[i + 1], m(i), m(i + 1));
    let (f2, f3) = (f * f, f * f * f);
    let v = (2.0 * f3 - 3.0 * f2 + 1.0) * p0
        + (f3 - 2.0 * f2 + f) * m0
        + (-2.0 * f3 + 3.0 * f2) * p1
        + (f3 - f2) * m1;
    let d = (6.0 * f2 - 6.0 * f) * p0
        + (3.0 * f2 - 4.0 * f + 1.0) * m0
        + (-6.0 * f2 + 6.0 * f) * p1
        + (3.0 * f2 - 2.0 * f) * m1;
    (v, d / step)
}

/// Solves m x = r by Gaussian elimination with partial pivoting (with `RECIP`, each
/// pivot's reciprocal multiplied by).
fn solve<const N: usize, const RECIP: bool>(mut m: [[f64; N]; N], mut r: [f64; N]) -> [f64; N] {
    let mut inv = [0.0; N];
    for col in 0..N {
        let mut p = col;
        for i in col + 1..N {
            if m[i][col].abs() > m[p][col].abs() {
                p = i;
            }
        }
        m.swap(col, p);
        r.swap(col, p);
        let d = m[col][col];
        if d.abs() < 1e-300 {
            continue;
        }
        inv[col] = 1.0 / d;
        let pivot = m[col];
        for i in col + 1..N {
            let f = if RECIP {
                m[i][col] * inv[col]
            } else {
                m[i][col] / d
            };
            if f != 0.0 {
                for (a, p) in m[i][col..].iter_mut().zip(&pivot[col..]) {
                    *a -= f * p;
                }
                r[i] -= f * r[col];
            }
        }
    }
    let mut x = [0.0; N];
    for i in (0..N).rev() {
        let mut s = r[i];
        for k in i + 1..N {
            s -= m[i][k] * x[k];
        }
        x[i] = if m[i][i].abs() < 1e-300 {
            0.0
        } else if RECIP {
            s * inv[i]
        } else {
            s / m[i][i]
        };
    }
    x
}

#[cfg(test)]
mod pair_tests {
    use super::pair::L;
    use super::*;

    #[test]
    fn diagonal_checks_each_lane_after_elimination() {
        let mut m = [[0.125; 5]; 5];
        for (i, row) in m.iter_mut().enumerate() {
            row[i] = 2.0;
        }
        let r = [1., -3., 2., -0., 7.];
        let expected = solve::<5, true>(m, r);
        assert_eq!(
            diagonal(m, r).unwrap().map(f64::to_bits),
            expected.map(f64::to_bits)
        );
        let lanes = m.map(|row| row.map(L::s));
        assert_eq!(
            diagonal(lanes, r.map(L::s))
                .unwrap()
                .map(|v| v.0[1].to_bits()),
            expected.map(f64::to_bits)
        );
        for (i, j, x) in [
            (4, 0, -0.),
            (3, 0, -2.5),
            (1, 1, 0.125 * 0.125 / 2.0),
            (0, 0, 1e-301),
        ] {
            let mut bad = lanes;
            bad[i][j].0[1] = x;
            assert!(diagonal(bad, r.map(L::s)).is_none());
        }
    }

    #[test]
    fn paired_output_tables_follow_the_scalar_interpolator() {
        for i in -8..(OUT_DI.len() as i32 * 8 + 8) {
            let x = OUT_DI_MIN + f64::from(i) * 0.125 * OUT_DI_STEP;
            let (a, b) = output_pair(x);
            for ((v, d), table) in [(a, &OUT_DI), (b, &OUT_DIB)] {
                let (rv, rd) = table_hermite(table, OUT_DI_MIN, OUT_DI_STEP, x);
                assert_eq!(
                    (v.to_bits(), d.to_bits()),
                    (rv.to_bits(), rd.to_bits()),
                    "step {i}"
                );
            }
        }
    }

    /// A random number generator for the tests (a 64-bit LCG's top bits).
    struct Rng(u64);

    impl Rng {
        fn next(&mut self) -> u64 {
            self.0 = self
                .0
                .wrapping_mul(6364136223846793005)
                .wrapping_add(1442695040888963407);
            self.0 >> 11
        }

        fn unit(&mut self) -> f64 {
            self.next() as f64 / (1u64 << 53) as f64 - 0.5
        }

        /// An entry that tests the elimination's corners now and then: zeros of both signs,
        /// values below the pivot floor, ties in magnitude.
        fn entry(&mut self) -> f64 {
            match self.next() % 16 {
                0 => 0.0,
                1 => -0.0,
                2 => 1e-301 * self.unit(),
                3 => 0.25,
                4 => -0.25,
                _ => self.unit() * 2f64.powi((self.next() % 20) as i32 - 10),
            }
        }
    }

    /// Both forms of the paired 5 by 5 elimination against the scalar's, lane by lane, to
    /// the bit, on matrices that pivot, tie, skip zeros and fall below the pivot floor.
    #[test]
    fn the_paired_solve5_is_the_scalars_to_the_bit() {
        let mut g = Rng(7);
        for n in 0..200_000 {
            let mut ms = [[[0.0; 5]; 5]; 2];
            let mut rs = [[0.0; 5]; 2];
            for lane in 0..2 {
                for row in ms[lane].iter_mut() {
                    for x in row.iter_mut() {
                        *x = g.entry();
                    }
                }
                for x in rs[lane].iter_mut() {
                    *x = g.entry();
                }
                // Now and then a row the same as another's, or a column of zeros.
                match g.next() % 8 {
                    0 => ms[lane][(n % 4) + 1] = ms[lane][0],
                    1 => (0..5).for_each(|i| ms[lane][i][n % 5] = 0.0),
                    _ => {}
                }
            }
            let m: [[L; 5]; 5] =
                std::array::from_fn(|i| std::array::from_fn(|k| L([ms[0][i][k], ms[1][i][k]])));
            let r: [L; 5] = std::array::from_fn(|i| L([rs[0][i], rs[1][i]]));
            let forms = [pair::solve5_lanes(m, r), pair::solve5(m, r)];
            for (lane, (ml, rl)) in ms.iter().zip(&rs).enumerate() {
                let one = solve::<5, true>(*ml, *rl);
                for x in &forms {
                    for i in 0..5 {
                        // (A NaN's bits are its own; what matters is that both are NaN.)
                        let (a, b) = (one[i], x[i].0[lane]);
                        assert!(
                            a.to_bits() == b.to_bits() || (a.is_nan() && b.is_nan()),
                            "matrix {n} lane {lane} x[{i}]: {a:e} against {b:e}"
                        );
                    }
                }
            }
        }
    }

    /// The loop's elimination alone: the scalar's twice against each paired form once, on
    /// a HI filter's own Jacobians (decisions.md R-HI-PAIRS). `cargo test --release -p ca72
    /// --lib pair_timing -- --ignored --nocapture`.
    #[test]
    #[ignore = "prints timings"]
    fn pair_timing() {
        let mut v = Vcf::new(48_000.0, 4);
        v.circuit = crate::filter_cal::CALIBRATED.circuit();
        v.prepare(4);
        v.set_quality(crate::voice::Quality::Potato);
        let n = 20_000;
        let (mut jacs, mut rs) = (Vec::with_capacity(n), Vec::with_capacity(n));
        let mut g = Rng(12345);
        for k in 0..n {
            let t = k as f64 / 48_000.0;
            let saw = 2.0 * ((t * 110.0) % 1.0) - 1.0;
            let i0 = 1e-5 * 2f64.powf(4.0 * (t * 3.0).sin());
            v.tick(20e-6 * saw, 3e-5, i0);
            jacs.push(v.jac);
            rs.push(std::array::from_fn::<f64, STATES, _>(|_| g.unit() * 1e-3));
        }
        let hh = 0.5 * v.h;
        #[inline(never)]
        fn lanes(
            j: [&[[f64; STATES]; STATES]; 2],
            hh: [f64; 2],
            r: [&[f64; STATES]; 2],
        ) -> [[f64; STATES]; 2] {
            solve_loop_pair_by(j, hh, r, pair::solve5_lanes)
        }
        #[inline(never)]
        fn shipped(
            j: [&[[f64; STATES]; STATES]; 2],
            hh: [f64; 2],
            r: [&[f64; STATES]; 2],
        ) -> [[f64; STATES]; 2] {
            solve_loop_pair_by(j, hh, r, pair::solve5)
        }
        #[inline(never)]
        fn scalar(j: &[[f64; STATES]; STATES], hh: f64, r: &[f64; STATES]) -> [f64; STATES] {
            solve_loop::<true>(j, hh, r)
        }
        for k in (0..n - 1).step_by(2) {
            let j = [&jacs[k], &jacs[k + 1]];
            let r = [&rs[k], &rs[k + 1]];
            for two in [lanes(j, [hh; 2], r), shipped(j, [hh; 2], r)] {
                for lane in 0..2 {
                    let one = scalar(j[lane], hh, r[lane]);
                    assert!(
                        one.iter()
                            .zip(&two[lane])
                            .all(|(a, b)| a.to_bits() == b.to_bits())
                    );
                }
            }
        }
        let passes = 200;
        let calls = (passes * n) as f64;
        let mut sink = 0.0;
        let mut time = |name: &str, f: &dyn Fn(usize) -> f64| {
            let mut best = f64::INFINITY;
            for _ in 0..3 {
                let t = std::time::Instant::now();
                for _ in 0..passes {
                    for k in (0..n - 1).step_by(2) {
                        sink += f(k);
                    }
                }
                best = best.min(t.elapsed().as_secs_f64());
            }
            println!("{name}: {:.1} ns a voice", best / calls * 1e9);
            best
        };
        let pick =
            |k: usize| std::hint::black_box(([&jacs[k], &jacs[k + 1]], [&rs[k], &rs[k + 1]]));
        let s = time("scalar, one voice after the other", &|k| {
            let (j, r) = pick(k);
            scalar(j[0], hh, r[0])[0] + scalar(j[1], hh, r[1])[0]
        });
        let a = time("paired, each lane by itself (solve5_lanes)", &|k| {
            let (j, r) = pick(k);
            let x = lanes(j, [hh; 2], r);
            x[0][0] + x[1][0]
        });
        let b = time("paired, as shipped on this target (solve5)", &|k| {
            let (j, r) = pick(k);
            let x = shipped(j, [hh; 2], r);
            x[0][0] + x[1][0]
        });
        println!(
            "saved a voice: lanes {:.0} %, shipped {:.0} % ({sink:.1e})",
            100.0 * (1.0 - a / s),
            100.0 * (1.0 - b / s)
        );
    }
}
