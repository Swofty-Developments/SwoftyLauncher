//! Work shared out to threads.

use std::sync::Mutex;
use std::sync::atomic::{AtomicUsize, Ordering};

/// The most threads that look at files' metadata. More than this gained nothing on an SSD.
pub(crate) const LOOKING: usize = 8;

/// The most threads that delete files. More than this gained nothing on an SSD.
pub(crate) const DELETING: usize = 4;

/// The fewest files worth a thread of their own.
const FEWEST_EACH: usize = 64;

/// `f` of each of `files` in their order, on up to `most` threads when there are many. Windows opens a file to say its
/// metadata, so a pass over the thousands of files of a large profile takes seconds on one thread.
pub(crate) fn over_files<T: Sync, R: Send>(files: &[T], most: usize, f: impl Fn(&T) -> R + Sync) -> Vec<R> {
    let threads = std::thread::available_parallelism()
        .map_or(1, |n| n.get())
        .min(most)
        .min(files.len() / FEWEST_EACH);
    match threads {
        0 | 1 => files.iter().map(f).collect(),
        _ => in_parallel(files, threads, f),
    }
}

/// `f` of each of `items` on up to `threads` threads, the results in the order of `items`. Each thread starts
/// with an item of its own.
pub(crate) fn in_parallel<T: Sync, R: Send>(
    items: &[T],
    threads: usize,
    f: impl Fn(&T) -> R + Sync,
) -> Vec<R> {
    let threads = threads.min(items.len()).max(1);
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
}
