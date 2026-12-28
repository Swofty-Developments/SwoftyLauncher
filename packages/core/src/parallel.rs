//! Work shared out to threads.

use std::path::Path;
use std::sync::Mutex;
use std::sync::atomic::{AtomicUsize, Ordering};

/// The most threads that look at files' metadata. More than this gained nothing on an SSD.
pub(crate) const LOOKING: usize = 8;

/// The most threads that delete files. More than this gained nothing on an SSD.
pub(crate) const DELETING: usize = 4;

/// The most threads that read, hash or copy whole files. More than this gained little on an SSD.
pub(crate) const READING: usize = 4;

/// The fewest files worth a thread of their own.
const FEWEST_EACH: usize = 64;

/// `f` of each of `files` in their order, on up to `most` threads when there are many. Windows opens a file to say its
/// metadata, so a pass over the thousands of files of a large profile takes seconds on one thread.
pub(crate) fn over_files<T: Sync, R: Send>(files: &[T], most: usize, f: impl Fn(&T) -> R + Sync) -> Vec<R> {
    in_parallel(files, cores().min(most).min(files.len() / FEWEST_EACH), f)
}

/// How many threads read the files at `paths` whole: several only where every drive says reading from many places at
/// once costs it nothing, since a hard disk is slower at it.
pub(crate) fn readers<'a>(paths: impl IntoIterator<Item = &'a Path>) -> usize {
    match crate::platform::disk::all_seekless(paths) {
        true => cores().min(READING),
        false => 1,
    }
}

fn cores() -> usize {
    std::thread::available_parallelism().map_or(1, |n| n.get())
}

/// `f` of each of `items` on up to `threads` threads, the results in the order of `items`. Each thread starts
/// with an item of its own. One thread is the caller's.
pub(crate) fn in_parallel<T: Sync, R: Send>(
    items: &[T],
    threads: usize,
    f: impl Fn(&T) -> R + Sync,
) -> Vec<R> {
    let threads = threads.min(items.len());
    if threads < 2 {
        return items.iter().map(f).collect();
    }
    let next = AtomicUsize::new(threads);
    let done: Vec<Mutex<Option<R>>> = items.iter().map(|_| Mutex::new(None)).collect();
    std::thread::scope(|s| {
        for first in 0..threads {
            let (next, done, f) = (&next, &done, &f);
            s.spawn(move || {
                let mut at = first;
                while let Some(item) = items.get(at) {
                    let out = f(item);
                    *done[at].lock().unwrap_or_else(|e| e.into_inner()) = Some(out);
                    at = next.fetch_add(1, Ordering::Relaxed);
                }
            });
        }
    });
    done.into_iter()
        .map(|slot| {
            slot.into_inner()
                .unwrap_or_else(|e| e.into_inner())
                .expect("every item is run")
        })
        .collect()
}

/// [`in_parallel`] until one fails: the error of the first item that failed, in the order of `items`, as going over them
/// one by one gives. Items after a failed one aren't started.
pub(crate) fn try_in_parallel<T: Sync, R: Send, E: Send>(
    items: &[T],
    threads: usize,
    f: impl Fn(&T) -> Result<R, E> + Sync,
) -> Result<Vec<R>, E> {
    let failed = AtomicUsize::new(usize::MAX);
    let numbered: Vec<(usize, &T)> = items.iter().enumerate().collect();
    in_parallel(&numbered, threads, |(n, item)| {
        if *n > failed.load(Ordering::Relaxed) {
            return None;
        }
        let out = f(item);
        if out.is_err() {
            failed.fetch_min(*n, Ordering::Relaxed);
        }
        Some(out)
    })
    .into_iter()
    .flatten()
    .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn many_files_come_back_in_their_order() {
        for count in [0, 1, FEWEST_EACH * 2 - 1, FEWEST_EACH * 2, FEWEST_EACH * 20 + 3] {
            let files: Vec<usize> = (0..count).collect();
            let doubled: Vec<usize> = files.iter().map(|n| n * 2).collect();
            assert_eq!(over_files(&files, LOOKING, |n| n * 2), doubled);
        }
    }

    #[test]
    fn the_first_item_that_fails_gives_the_error() {
        let items: Vec<usize> = (0..200).collect();
        for threads in [1, 2, 8] {
            let started = AtomicUsize::new(0);
            let out = try_in_parallel(&items, threads, |n| {
                started.fetch_add(1, Ordering::Relaxed);
                // The later one fails at once, the first one last.
                match n {
                    3 => {
                        std::thread::sleep(std::time::Duration::from_millis(30));
                        Err(3)
                    }
                    4.. => Err(*n),
                    _ => Ok(*n),
                }
            });
            assert_eq!(out, Err(3), "{threads} threads");
            assert!(started.into_inner() <= 4 + threads);
            assert_eq!(
                try_in_parallel(&items, threads, |n| Ok::<_, ()>(*n)),
                Ok(items.clone())
            );
        }
    }
}
