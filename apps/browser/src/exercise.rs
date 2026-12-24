//! The addresses where a world exchanges DIS messages, once the user agrees.
use std::sync::{Arc, Mutex, MutexGuard, PoisonError};
use x3d::{DisEndpoint, DisHandler};

#[derive(Clone, Default)]
struct Answers {
    asking: Option<String>,
    allowed: Vec<String>,
    /// The world opens no more addresses.
    refused: bool,
}

/// What a world and the engine share.
#[derive(Clone, Default)]
pub struct Exercise(Arc<Mutex<Answers>>);
impl Exercise {
    fn answers(&self) -> MutexGuard<'_, Answers> {
        self.0.lock().unwrap_or_else(PoisonError::into_inner)
    }
    /// The world's end.
    pub fn handler(&self) -> DisHandler {
        let exercise = self.clone();
        Box::new(move |endpoint| {
            let address = shown(&endpoint);
            let mut answers = exercise.answers();
            if answers.allowed.contains(&address) {
                return true;
            }
            if !answers.refused {
                answers.asking.get_or_insert(address);
            }
            false
        })
    }
    /// The address that waits for the user's answer.
    pub fn asking(&self) -> Option<String> {
        self.answers().asking.clone()
    }
    pub fn answer(&self, address: String, allow: bool) {
        let mut answers = self.answers();
        answers.asking = None;
        if allow {
            answers.allowed.push(address);
        } else {
            answers.refused = true;
        }
    }
    /// Takes over the answers given for the same file before it changed.
    pub fn keep_answers(&self, old: &Self) {
        let old = old.answers().clone();
        *self.answers() = Answers {
            asking: None,
            ..old
        };
    }
}

fn shown(endpoint: &DisEndpoint) -> String {
    let own = format!("{}:{}", endpoint.address, endpoint.port);
    match endpoint.relay {
        Some((relay, port)) => format!("{own} or {relay}:{port}"),
        None => own,
    }
}
