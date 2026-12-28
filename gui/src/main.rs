//! Command-line entry point.

use std::process::ExitCode;
use std::sync::Mutex;
use std::sync::atomic::{AtomicU32, Ordering};
use std::time::Instant;

use cyberfluids_studio::checks::{self, Check, Outcome};
use cyberfluids_studio::ui;

const USAGE: &str = "\
Cyberfluids Studio

Usage: cyberfluids-studio [--check [NAME] | --help | --version]

  (no option)      open the studio
  --check [NAME]   run the validation suite without a window, or only the checks
                   whose name contains NAME; exits with 1 if any check fails";

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    match args.iter().map(String::as_str).collect::<Vec<_>>()[..] {
        [] => {
            ui::open();
            ExitCode::SUCCESS
        }
        ["--check"] => run_checks(""),
        ["--check", name] => run_checks(name),
        ["--version"] => {
            println!("studio {}, engine {}", env!("CARGO_PKG_VERSION"), cyberfluids::version());
            ExitCode::SUCCESS
        }
        ["--help" | "-h"] => {
            println!("{USAGE}");
            ExitCode::SUCCESS
        }
        _ => {
            eprintln!("{USAGE}");
            ExitCode::from(2)
        }
    }
}

/// Checks run at the same time. Each also uses several threads itself.
const CONCURRENT_CHECKS: usize = 4;

fn run_checks(filter: &str) -> ExitCode {
    let filter = filter.to_lowercase();
    let selected: Vec<_> =
        checks::ALL.iter().filter(|c| c.name.to_lowercase().contains(&filter)).collect();
    if selected.is_empty() {
        eprintln!("no check matches '{filter}'");
        return ExitCode::from(2);
    }
    println!("engine {}\n", cyberfluids::version());
    let queue = Mutex::new(selected.into_iter());
    let failures = AtomicU32::new(0);
    std::thread::scope(|threads| {
        for _ in 0..CONCURRENT_CHECKS {
            threads.spawn(|| {
                loop {
                    let next = queue.lock().expect("no check panics").next();
                    let Some(check) = next else { return };
                    if run_check(check).is_failure() {
                        failures.fetch_add(1, Ordering::Relaxed);
                    }
                }
            });
        }
    });
    match failures.into_inner() {
        0 => {
            println!("\nno failures");
            ExitCode::SUCCESS
        }
        n => {
            println!("\n{n} failed");
            ExitCode::FAILURE
        }
    }
}

/// Run a check and print its result in one piece.
fn run_check(check: &Check) -> Outcome {
    let start = Instant::now();
    let outcome = check.run();
    let status = match outcome {
        Outcome::Passed(_) => "PASS",
        Outcome::Skipped(_) => "SKIP",
        Outcome::Failed(_) | Outcome::Error(_) => "FAIL",
    };
    let seconds = start.elapsed().as_secs_f64();
    let mut report = format!("{status}  {} vs {} ({seconds:.1} s)", check.name, check.against);
    for line in outcome.details() {
        report.push_str("\n        ");
        report.push_str(&line);
    }
    println!("{report}");
    outcome
}
