//! The designs server (`/v1/designs`): the designs players published, their zips and thumbnails, uploads with the
//! launcher's Discord sign-in, deletes by the uploader or staff, and reports.

use std::fs::File;
use std::path::{Path, PathBuf};
use std::time::Duration;

use serde::Deserialize;
use serde_json::Value;

use super::checks;
use super::{Design, PAGE_MAX, Page, Query, ZIP_LIMIT, parse_list, valid_id};
use crate::online::server::api::ApiError;
use crate::online::server::http::{self, Answer, Field};
use crate::online::server::listing::percent;
use crate::online::server::sign_in;

const TIMEOUT: Duration = Duration::from_secs(15);
const DOWNLOAD_TIMEOUT: Duration = Duration::from_secs(120);
const UPLOAD_TIMEOUT: Duration = Duration::from_secs(120);
const LIST_LIMIT: u64 = 4 * 1024 * 1024;
const ANSWER_LIMIT: u64 = 1024 * 1024;
const LISTER: &str = "the designs server";

#[derive(Deserialize)]
struct Published {
    id: String,
    #[serde(default)]
    version: u32,
}

/// Why the server refused a call, in words for the player.
pub fn refusal(status: u16, body: &[u8], retry_after: Option<u64>) -> ApiError {
    let doc: Value = serde_json::from_slice(body).unwrap_or(Value::Null);
    let text = |k: &str| {
        doc.get(k)
            .and_then(Value::as_str)
            .map(str::trim)
            .filter(|s| !s.is_empty())
    };
    let banned = text("error") == Some("banned");
    let message = if banned {
        match text("reason") {
            Some(r) => format!("your account is banned: {r}"),
            None => "your account is banned".to_owned(),
        }
    } else if let Some(said) = text("message").or(text("error")).filter(|s| s.contains(' ')) {
        format!("{said} (HTTP {status})")
    } else {
        match status {
            401 => format!("your Discord sign-in has ended; sign in again (HTTP {status})"),
            403 => format!("only the player who published the design, or staff, can do that (HTTP {status})"),
            404 => format!("the designs server doesn't have that design (HTTP {status})"),
            409 => format!("the designs server already has this design (HTTP {status})"),
            413 => format!("the design is bigger than the designs server takes (HTTP {status})"),
            429 => format!("too many calls to the designs server; try again shortly (HTTP {status})"),
            _ => format!("the designs server answered HTTP {status}"),
        }
    };
    ApiError {
        status,
        message,
        retry_after: doc.get("retry_after").and_then(Value::as_u64).or(retry_after),
        offline: false,
    }
}

/// The designs server at `base`, signed in with `token` when there is one.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Client {
    pub base: String,
    pub token: Option<String>,
}

impl Client {
    pub fn new(base: impl Into<String>, token: Option<String>) -> Self {
        Self {
            base: base.into().trim_end_matches('/').to_owned(),
            token,
        }
    }

    /// The registry the launcher uses, with the Discord sign-in saved in the data folder `root`.
    pub fn here(root: &std::path::Path) -> Self {
        Self::new(crate::catalog::base_url(), sign_in::load(root).map(|s| s.token))
    }

    pub fn signed_in(&self) -> bool {
        self.token.is_some()
    }

    fn url(&self, path: &str) -> String {
        format!("{}{path}", self.base)
    }

    fn call(
        &self,
        method: &str,
        path: &str,
        token: bool,
        body: Option<(&str, &[u8])>,
        timeout: Duration,
        limit: u64,
    ) -> Result<Answer, ApiError> {
        let token = token.then_some(self.token.as_deref()).flatten();
        let answer = http::call(method, &self.url(path), token, body, timeout, limit + 1).map_err(network)?;
        if answer.body.len() as u64 > limit {
            return Err(ApiError::network(format!(
                "the answer to {method} {path} is over the {limit} bytes expected"
            )));
        }
        if !answer.ok() {
            return Err(refusal(answer.status, &answer.body, answer.retry_after));
        }
        Ok(answer)
    }

    fn signed(&self, what: &str) -> Result<(), ApiError> {
        match self.token {
            Some(_) => Ok(()),
            None => Err(ApiError {
                status: 401,
                message: format!("sign in with Discord to {what}"),
                retry_after: None,
                offline: false,
            }),
        }
    }

    pub fn list_path(query: &Query) -> String {
        let mut path = format!("/v1/designs?game={}", swofty_addon::game::F1_25.id);
        let mut add = |k: &str, v: &str| path.push_str(&format!("&{k}={}", percent(v)));
        let q = query.search.trim();
        if !q.is_empty() {
            add("q", q);
        }
        add("sort", query.sort.param());
        if let Some(kind) = query.kind {
            add("kind", kind.param());
        }
        for (k, v) in [("car", &query.car), ("season", &query.season), ("by", &query.by)] {
            if let Some(v) = v.as_deref().map(str::trim).filter(|v| !v.is_empty()) {
                add(k, v);
            }
        }
        path.push_str(&format!(
            "&offset={}&limit={}",
            query.offset,
            if query.limit == 0 {
                PAGE_MAX
            } else {
                query.limit.min(PAGE_MAX)
            }
        ));
        path
    }

    /// One page of the designs the server lists for F1 25.
    pub fn list(&self, query: &Query) -> Result<Page, ApiError> {
        let path = Self::list_path(query);
        let answer = self.call("GET", &path, false, None, TIMEOUT, LIST_LIMIT)?;
        parse_list(&answer.body)
            .ok_or_else(|| ApiError::network(format!("the answer to GET {path} is not a list of designs")))
    }

    pub fn get(&self, id: &str) -> Result<Design, ApiError> {
        if !valid_id(id) {
            return Err(ApiError::network(format!("{id:?} is not a design id")));
        }
        let path = format!("/v1/designs/{}", percent(id));
        let answer = self.call("GET", &path, false, None, TIMEOUT, ANSWER_LIMIT)?;
        serde_json::from_slice(&answer.body)
            .map_err(|e| ApiError::network(format!("the answer to GET {path} is not a design: {e}")))
    }

    /// Streams the zip of `design` into `dest`, at most the size the server lists and never more than the zip limit.
    /// It is checked against the listed size and SHA-256, then its files and its `design.json`, and only then is
    /// `dest` there. The server counts a download.
    pub fn download(&self, design: &Design, dest: &Path) -> Result<PathBuf, ApiError> {
        let path = format!("/v1/designs/{}/download", percent(&design.id));
        let limit = if design.size > 0 {
            design.size.min(ZIP_LIMIT)
        } else {
            ZIP_LIMIT
        };
        let part = dest.with_extension("part");
        let fail = |e: ApiError| {
            std::fs::remove_file(&part).ok();
            e
        };
        let mut file =
            File::create(&part).map_err(|e| ApiError::network(format!("writing {}: {e}", part.display())))?;
        let token = self.token.as_deref();
        let url = self.url(&path);
        let streamed = http::get_to(&url, token, DOWNLOAD_TIMEOUT, limit + 1, &mut file).map_err(network);
        let streamed = match streamed {
            Ok(s) => s,
            Err(e) => return Err(fail(e)),
        };
        drop(file);
        if !(200..300).contains(&streamed.status) {
            let body = std::fs::read(&part).unwrap_or_default();
            return Err(fail(refusal(streamed.status, &body, streamed.retry_after)));
        }
        if streamed.written > limit {
            return Err(fail(ApiError::network(format!(
                "the design is over the {limit} bytes the server lists"
            ))));
        }
        let bytes =
            std::fs::read(&part).map_err(|e| ApiError::network(format!("reading the download: {e}")))?;
        if !design.sha256.is_empty() {
            let sha = crate::game_folder::baseline::sha256_bytes(&bytes);
            crate::catalog::verify_listed(LISTER, design.size, &design.sha256, bytes.len() as u64, &sha)
                .map_err(|e| fail(ApiError::network(e.to_string())))?;
        }
        checks::check(&bytes, Some((&design.id, design.version)))
            .map_err(|e| fail(ApiError::network(e.to_string())))?;
        std::fs::rename(&part, dest)
            .map_err(|e| fail(ApiError::network(format!("saving {}: {e}", dest.display()))))?;
        Ok(dest.to_path_buf())
    }

    /// Where the thumbnail of `design` is: the server's own link, joined to the base when it is a path.
    pub fn thumbnail_url(&self, design: &Design) -> Option<String> {
        let link = design
            .thumbnail
            .as_deref()
            .map(str::trim)
            .filter(|t| !t.is_empty())?;
        if link.starts_with("https://") || link.starts_with("http://") {
            Some(link.to_owned())
        } else {
            Some(self.url(&format!("/{}", link.trim_start_matches('/'))))
        }
    }

    /// Uploads the design zip `zip` as the signed-in player, checked here first. The server answers the design it
    /// made of it, with its id and version.
    pub fn upload(&self, zip: &[u8]) -> Result<(String, u32), ApiError> {
        self.signed("publish a design")?;
        checks::check(zip, None).map_err(|e| ApiError::network(e.to_string()))?;
        let (content_type, body) = http::multipart(&[Field {
            name: "file",
            file_name: Some("design.zip"),
            content_type: "application/zip",
            data: zip,
        }]);
        let answer = self.call(
            "POST",
            "/v1/designs",
            true,
            Some((&content_type, &body)),
            UPLOAD_TIMEOUT,
            ANSWER_LIMIT,
        )?;
        let published: Published = serde_json::from_slice(&answer.body)
            .map_err(|e| ApiError::network(format!("the answer to the upload is not a design: {e}")))?;
        if !valid_id(&published.id) {
            return Err(ApiError::network(format!(
                "the designs server gave the id {:?}",
                published.id
            )));
        }
        Ok((published.id, published.version))
    }

    pub fn delete(&self, id: &str) -> Result<(), ApiError> {
        self.signed("delete a design")?;
        let path = format!("/v1/designs/{}", percent(id));
        self.call("DELETE", &path, true, None, TIMEOUT, ANSWER_LIMIT)
            .map(|_| ())
    }

    /// Reports `id` to the staff with `reason`, which is kept as the player wrote it.
    pub fn report(&self, id: &str, reason: &str) -> Result<(), ApiError> {
        let reason = reason.trim();
        if reason.is_empty() {
            return Err(ApiError::network("say why the design should be looked at"));
        }
        let path = format!("/v1/designs/{}/report", percent(id));
        let body = serde_json::json!({ "reason": reason }).to_string();
        self.call(
            "POST",
            &path,
            self.token.is_some(),
            Some(("application/json", body.as_bytes())),
            TIMEOUT,
            ANSWER_LIMIT,
        )
        .map(|_| ())
    }
}

/// A transport failure: offline when the name didn't resolve or the connection was refused, as the server's own
/// errors say nothing of that.
fn network(message: String) -> ApiError {
    let offline = message.starts_with("couldn't reach");
    ApiError {
        status: 0,
        message,
        retry_after: None,
        offline,
    }
}
