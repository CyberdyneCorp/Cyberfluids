//! Cyberfluids Studio: configure, run, inspect and validate every Cyberfluids solver.
//!
//! [`scenario`] describes what can be simulated, [`worker`] runs it on its own thread,
//! [`field`] turns results into pictures, and [`checks`] compares runs against known
//! solutions. None of these depend on the interface in [`ui`].

pub mod checks;
pub mod field;
pub mod scenario;
pub mod ui;
pub mod worker;
