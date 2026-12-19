// Wire message envelopes between trinim-client, trinim-server, launcher and in-process extensions.
// Same shape as SixM's protocol — one JSON record per logical event, size-bounded by the transport.
//
// Records stay small (≤4 KiB envelope) so one message maps to one GameNetworkingSockets send.
// Oversize payloads use the `parts` continuation pattern (see peer.appearance in the SixM docs).
#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace trinim::protocol {

using Json = nlohmann::json;

inline constexpr std::string_view kProtocolVersion = "0.1.0";
inline constexpr std::size_t kMaxRecordBytes = 4096;

// Common field names, declared once so misuse is a compile error.
namespace field {
inline constexpr std::string_view kType = "type";          // record discriminator
inline constexpr std::string_view kEvent = "event";        // event bus name
inline constexpr std::string_view kSession = "session";    // decimal string
inline constexpr std::string_view kEntity = "entity";      // decimal string
inline constexpr std::string_view kCharacter = "character_id";
inline constexpr std::string_view kWorld = "world";
inline constexpr std::string_view kGeneration = "generation";
inline constexpr std::string_view kTick = "tick";
}

// Event names from the server-side bus. Resources subscribe with trinim.on(event, ...).
namespace event {
inline constexpr std::string_view kSessionAuthenticated     = "session.authenticated";
inline constexpr std::string_view kSessionCharacterActive   = "session.character_activated";
inline constexpr std::string_view kSessionCharacterInactive = "session.character_deactivated";
inline constexpr std::string_view kSessionSuspended         = "session.suspended";
inline constexpr std::string_view kSessionClosed            = "session.closed";
inline constexpr std::string_view kCharactersReady          = "characters.ready";
inline constexpr std::string_view kGameplayPlayerDied       = "gameplay.player.died";
inline constexpr std::string_view kPlayerHit                = "player.hit";
inline constexpr std::string_view kPlayerDied               = "player.died";
inline constexpr std::string_view kPlayerRespawned          = "player.respawned";
inline constexpr std::string_view kPlayerWanted             = "player.wanted";
inline constexpr std::string_view kPlayerProtected          = "player.protected";
inline constexpr std::string_view kPlayerCombat             = "player.combat";
inline constexpr std::string_view kWalletChanged            = "wallet.changed";
inline constexpr std::string_view kHttpResponse             = "http.response";
inline constexpr std::string_view kUiProfile                = "ui.profile";
inline constexpr std::string_view kPeerAppearance           = "peer.appearance";
}

// JSON record types emitted by trinim-client on stdout (one line per record).
// Exact shape mirrors sixm-client's observation stream.
namespace client_record {
inline constexpr std::string_view kAdapter                = "adapter";
inline constexpr std::string_view kActive                 = "active";
inline constexpr std::string_view kLogin                  = "login";
inline constexpr std::string_view kLeaving                = "leaving";
inline constexpr std::string_view kStopped                = "stopped";
inline constexpr std::string_view kRuntimeObservation     = "runtime_observation";
inline constexpr std::string_view kRuntimeSpawnObserved   = "runtime_spawn_observed";
inline constexpr std::string_view kRuntimeResumeObserved  = "runtime_resume_observed";
inline constexpr std::string_view kRuntimeAdmissionNow    = "runtime_current_admission";
inline constexpr std::string_view kRuntimeAdmissionNo     = "runtime_admission_declined";
inline constexpr std::string_view kRuntimeResumeDeclined  = "runtime_resume_declined";
inline constexpr std::string_view kObservationSuspended   = "observation_suspended";
inline constexpr std::string_view kRtt                    = "rtt";
inline constexpr std::string_view kSessionChanged         = "sixm.session.changed"; // kept wire-compat for now
}

}  // namespace trinim::protocol
