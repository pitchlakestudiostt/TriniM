//! TriniM directory service.
//!
//! One binary, one HTTP port. Game servers POST their status every 30 s; launchers GET
//! the public list. Everything lives in-memory with a 90 s TTL so a crashed server drops
//! off automatically.
//!
//! Endpoints:
//!     GET  /v1/healthz             — liveness probe, returns {"ok": true}
//!     POST /v1/announce            — server self-announcement (JSON body, see below)
//!     GET  /v1/servers             — public list with per-entry freshness
//!     GET  /v1/servers/:id         — single entry, 404 if missing
//!     DELETE /v1/servers/:id       — operator removes their own server (needs X-Secret)
//!
//! Announcement body:
//!     {
//!       "hostname":    "My Server",
//!       "description": "...",
//!       "host":        "203.0.113.10",
//!       "port":        30120,
//!       "mode":        "freeroam",
//!       "game":        "larp",
//!       "capacity":    32,
//!       "players":     4,
//!       "protocol":    "trinim/0.1",
//!       "secret":      "<any string the operator chose — used to update or delete later>"
//!     }
//!
//! The entry's id is a sha256 of "host:port" so repeat announcements update instead of
//! stacking. The secret is hashed and remembered so only the original operator can
//! mutate it. Everything else is public.

use axum::{
    extract::{Path, State},
    http::{HeaderMap, StatusCode},
    response::IntoResponse,
    routing::{get, post},
    Json, Router,
};
use chrono::{DateTime, Utc};
use dashmap::DashMap;
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use std::{net::SocketAddr, sync::Arc, time::Duration};
use tower_http::{cors::CorsLayer, trace::TraceLayer};

const TTL_SECONDS: i64 = 90;

#[derive(Clone)]
struct Store {
    servers: Arc<DashMap<String, Entry>>,
}

#[derive(Clone, Serialize)]
struct Entry {
    id:          String,
    hostname:    String,
    description: String,
    host:        String,
    port:        u16,
    mode:        String,
    game:        String,
    capacity:    u32,
    players:     u32,
    protocol:    String,
    announced_at: DateTime<Utc>,
    #[serde(skip_serializing)]
    secret_hash:  String,
}

#[derive(Deserialize)]
struct Announcement {
    hostname:    String,
    #[serde(default)]
    description: String,
    host:        String,
    port:        u16,
    #[serde(default = "default_mode")]
    mode:        String,
    #[serde(default = "default_game")]
    game:        String,
    #[serde(default)]
    capacity:    u32,
    #[serde(default)]
    players:     u32,
    #[serde(default = "default_protocol")]
    protocol:    String,
    secret:      String,
}

fn default_mode()     -> String { "freeroam".into() }
fn default_game()     -> String { "larp".into() }
fn default_protocol() -> String { "trinim/0.1".into() }

fn id_for(host: &str, port: u16) -> String {
    let mut h = Sha256::new();
    h.update(host.as_bytes()); h.update([b':']); h.update(port.to_string().as_bytes());
    hex::encode(&h.finalize()[..12])
}

fn hash_secret(s: &str) -> String {
    hex::encode(Sha256::digest(s.as_bytes()))
}

async fn healthz() -> impl IntoResponse {
    Json(serde_json::json!({ "ok": true, "service": "trinim-directory", "version": env!("CARGO_PKG_VERSION") }))
}

async fn announce(
    State(store): State<Store>,
    Json(body): Json<Announcement>,
) -> Result<impl IntoResponse, (StatusCode, String)> {
    // Basic validation. These are public strings — a launcher could render them.
    if body.hostname.is_empty() || body.hostname.len() > 128 {
        return Err((StatusCode::BAD_REQUEST, "hostname: 1..=128 chars".into()));
    }
    if body.description.len() > 512 {
        return Err((StatusCode::BAD_REQUEST, "description: <=512 chars".into()));
    }
    if body.host.is_empty() || body.host.len() > 253 {
        return Err((StatusCode::BAD_REQUEST, "host required".into()));
    }
    if body.port == 0 {
        return Err((StatusCode::BAD_REQUEST, "port must be nonzero".into()));
    }
    if body.capacity > 10_000 || body.players > 10_000 {
        return Err((StatusCode::BAD_REQUEST, "players/capacity out of range".into()));
    }
    if body.secret.is_empty() || body.secret.len() > 256 {
        return Err((StatusCode::BAD_REQUEST, "secret: 1..=256 chars".into()));
    }

    let id    = id_for(&body.host, body.port);
    let hash  = hash_secret(&body.secret);

    // If this id exists with a different secret, reject.
    if let Some(existing) = store.servers.get(&id) {
        if existing.secret_hash != hash {
            return Err((StatusCode::FORBIDDEN, "secret mismatch for this host:port".into()));
        }
    }

    let now = Utc::now();
    let entry = Entry {
        id:          id.clone(),
        hostname:    body.hostname,
        description: body.description,
        host:        body.host,
        port:        body.port,
        mode:        body.mode,
        game:        body.game,
        capacity:    body.capacity,
        players:     body.players,
        protocol:    body.protocol,
        announced_at: now,
        secret_hash: hash,
    };
    store.servers.insert(id.clone(), entry);
    tracing::info!(id = %id, "announcement accepted");

    Ok(Json(serde_json::json!({ "ok": true, "id": id, "ttl_seconds": TTL_SECONDS })))
}

async fn list_servers(State(store): State<Store>) -> impl IntoResponse {
    let now = Utc::now();
    let cutoff = now - chrono::Duration::seconds(TTL_SECONDS);
    let out: Vec<_> = store.servers.iter()
        .filter(|kv| kv.value().announced_at > cutoff)
        .map(|kv| kv.value().clone())
        .collect();
    Json(serde_json::json!({
        "ok": true,
        "count": out.len(),
        "ttl_seconds": TTL_SECONDS,
        "servers": out,
    }))
}

async fn get_server(
    State(store): State<Store>,
    Path(id): Path<String>,
) -> Result<impl IntoResponse, StatusCode> {
    let now = Utc::now();
    let cutoff = now - chrono::Duration::seconds(TTL_SECONDS);
    let entry = store.servers.get(&id).ok_or(StatusCode::NOT_FOUND)?;
    if entry.announced_at <= cutoff { return Err(StatusCode::NOT_FOUND); }
    Ok(Json(entry.value().clone()))
}

async fn delete_server(
    State(store): State<Store>,
    headers: HeaderMap,
    Path(id): Path<String>,
) -> Result<impl IntoResponse, (StatusCode, String)> {
    let secret = headers.get("x-secret").and_then(|h| h.to_str().ok())
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-Secret header".to_string()))?;
    let hash = hash_secret(secret);
    let removed = {
        let entry = store.servers.get(&id).ok_or((StatusCode::NOT_FOUND, "no such id".to_string()))?;
        if entry.secret_hash != hash { return Err((StatusCode::FORBIDDEN, "secret mismatch".into())); }
        drop(entry);
        store.servers.remove(&id).is_some()
    };
    Ok(Json(serde_json::json!({ "ok": true, "removed": removed })))
}

async fn reaper(store: Store) {
    let mut tick = tokio::time::interval(Duration::from_secs(30));
    loop {
        tick.tick().await;
        let cutoff = Utc::now() - chrono::Duration::seconds(TTL_SECONDS);
        store.servers.retain(|_, v| v.announced_at > cutoff);
    }
}

#[tokio::main]
async fn main() -> anyhow::Result<()> {
    tracing_subscriber::fmt()
        .with_env_filter(tracing_subscriber::EnvFilter::from_default_env()
            .add_directive("trinim_directory=info".parse().unwrap()))
        .init();

    let bind: SocketAddr = std::env::var("TRINIM_DIRECTORY_BIND")
        .unwrap_or_else(|_| "0.0.0.0:30200".to_string())
        .parse()?;

    let store = Store { servers: Arc::new(DashMap::new()) };
    tokio::spawn(reaper(store.clone()));

    let app = Router::new()
        .route("/v1/healthz",       get(healthz))
        .route("/v1/announce",      post(announce))
        .route("/v1/servers",       get(list_servers))
        .route("/v1/servers/:id",   get(get_server).delete(delete_server))
        .route("/",                 get(|| async { "trinim-directory" }))
        .with_state(store)
        .layer(CorsLayer::very_permissive())
        .layer(TraceLayer::new_for_http());

    tracing::info!("listening on {bind}");
    let listener = tokio::net::TcpListener::bind(bind).await?;
    axum::serve(listener, app).await?;
    Ok(())
}

