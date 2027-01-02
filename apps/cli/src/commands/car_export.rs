//! `swofty car-export`: the car editor's folder made from your own F1 25, one JSON line per folder on stdout.

use std::path::PathBuf;
use std::process::ExitCode;

use crate::commands::{Execute, Invocation};
use anyhow::Result;
use clap::{Args, Subcommand};
use swofty_core::games::f1_25::car_export::{self, Event};

impl Execute for CarExportArgs {
    fn execute(self, invocation: &Invocation) -> Result<ExitCode> {
        let game = crate::commands::build::game(&invocation.store, None)?;
        match self.what {
            CarExportCommand::Stock => {
                car_export::stock(&game.dir, &self.out, |event| println!("{}", line(&event)))?;
            }
        }
        Ok(ExitCode::SUCCESS)
    }
}

#[derive(Args)]
pub struct CarExportArgs {
    #[arg(long, help = "The folder the editor's cars are written to")]
    out: PathBuf,
    #[command(subcommand)]
    what: CarExportCommand,
}

#[derive(Subcommand)]
pub enum CarExportCommand {
    #[command(
        about = "Make the stock cars the editor reads; a second run only makes the folders that are missing"
    )]
    Stock,
}

fn line(event: &Event) -> String {
    match event {
        Event::Ready { step, of, id } => format!(r#"{{"step":{step},"of":{of},"id":{}}}"#, quoted(id)),
        Event::Failed { id, error } => format!(r#"{{"failed":{},"error":{}}}"#, quoted(id), quoted(error)),
        Event::Finished { failed } => format!(r#"{{"finished":true,"failed":{failed}}}"#),
    }
}

fn quoted(text: &str) -> String {
    serde_json::to_string(text).unwrap_or_else(|_| "\"\"".to_owned())
}
