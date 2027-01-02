//! `swofty car-export`: the car editor's folders, with one JSON line per folder or result on stdout.

use std::path::PathBuf;
use std::process::ExitCode;

use crate::commands::{Execute, Invocation};
use anyhow::Result;
use clap::{Args, Subcommand};
use swofty_core::games::f1_25::car_export::{self, Event, modding};

impl Execute for CarExportArgs {
    fn execute(self, invocation: &Invocation) -> Result<ExitCode> {
        match self.what {
            CarExportCommand::Stock => {
                let game = crate::commands::build::game(&invocation.store, None)?;
                car_export::stock(&game.dir, &self.out, |event| println!("{}", line(&event)))?;
            }
            CarExportCommand::Mod(args) => {
                std::fs::create_dir_all(&self.out)?;
                let result = modding::import(&args.file, &self.out, &args.id, &args.name);
                match result {
                    Ok(value) => println!("{value}"),
                    Err(e) => println!("{}", serde_json::json!({ "error": e.to_string() })),
                }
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
    #[command(
        about = "Import a mod (an ERP, a zip or a .swoftyaddon) as the folders <id>-<n>, and print them as JSON"
    )]
    Mod(ModArgs),
}

#[derive(Args)]
pub struct ModArgs {
    #[arg(long, help = "The prefix of the folders the mod's cars are written to")]
    id: String,
    #[arg(long, help = "The name shown for a single ERP, which has none of its own")]
    name: String,
    #[arg(help = "The mod to import")]
    file: PathBuf,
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
