# CA-72 circuit DSP

The `src/` directory is the unmodified `crates/ca72/src/` from
[Idle Foundry CA-72 at ae52929](https://github.com/idlefoundry/ca-72/tree/ae5292999185a03e2fff02889ca55d95ce836bc8/crates/ca72).
Copyright © 2026 Idle Foundry Ltd. See [Apache-2.0](CA72License.txt) and the
[upstream trademark policy](https://github.com/idlefoundry/ca-72/blob/ae5292999185a03e2fff02889ca55d95ce836bc8/TRADEMARKS.md).
The upstream circuit crate depends on [libm](CA72LibmLicense.txt).

Shepherd supplies the Cargo manifest and C bridge. Ladder Synth uses up
to eight upstream circuit voices (mono, poly or unison, in any of the three
quality modes), with Shepherd's controls and preset state. This build uses the circuit crate only.
