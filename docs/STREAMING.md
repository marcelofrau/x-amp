# Streaming / Network Plan — X-Amp (Deferred M4)

**Status:** deferred feasibility plan. Not in v2 (M0–M3) scope; no code or UI shipped for this before M4 approval. Live in a separate doc so it never contaminates local playback scope.

## 1. Potential Future Capabilities

| Capability | Candidate approach | UWP/Xbox feasibility questions |
|---|---|---|
| Direct HTTP/HTTPS audio URLs | FFmpeg `http`/`https` protocol + Playlist entry; custom AVIO via WinRT `HttpClient`/streams if FFmpeg network disabled | Capabilities (`internetClient`), TLS access, redirect handling, seek/buffering over network, certificate errors visible. Must prove custom AVIO or FFmpeg network under AppContainer on Xbox. M4 spike required. |
| HLS / DASH adaptive streams | FFmpeg hls/dash demuxers or dedicated protocol handler | Unsupported live streams/time shift; duration unknown; seek semantics; buffer/underrun UX. High effort; proof required. |
| DLNA/UPnP media servers | Discovery via SSDP (UDP multicast) + SOAP/HTTP control | Xbox UWP network loopback/multicast constraints, device discovery permissions, network isolation; sibling x-files may have experiments but not assume. Need M4 spike and security review. |
| SMB/NFS shares | Credentials management, network file access | SMB is now planned in [plans/NETWORK-FILES.md](plans/NETWORK-FILES.md); NFS is optional there. |
| Spotify/Deezer/etc. | Official APIs/playback SDKs, DRM/authentication | Platform SDK availability in UWP C++ is doubtful; DRM cannot be handled by FFmpeg. Treat as separate integration, not a decoder feature. No scraping. |
| Podcast/radio directories | HTTP streams + metadata parsing | Depends on stable HTTP/HLS support; not prioritized. |
| Online album art/metadata | HTTP fetch + local cache | Requires art UI and privacy/network policy; separate feature. |

## 2. Non-Negotiable Constraints for Any M4 Adoption

- Do not break offline local playback; no network capability required for core startup; failures of network never block local browsing/playback.
- Minimal manifest capabilities added only when feature ships; currently network capabilities are not needed for v2. (Check manifest plan: no `internetClient` in M0–M3 unless future feature enabled.)
- Security: HTTPS validation, no credential logging, bounded buffers, no arbitrary URL fetch escalation; untrusted playlist URLs handled as errors not crashes.
- Visible states: connecting/buffering/error/retry, timeout, offline behavior, skip/next behavior. Log URL host/reason without credentials.
- License: any additional library (e.g., libcurl if chosen) recorded in DECISIONS/licenses; prefer FFmpeg existing protocols/custom AVIO to new dependencies.
- No online service required for demos/help/MIDI; no telemetry.

## 3. Required M4 Spikes (ordered, hypothesis first)

1. **HTTP file playback:** hypothesis: custom AVIO read/seek over UWP `HttpClient` stream works under Xbox AppContainer; fallback FFmpeg native http if allowed. Test small MP3/FLAC served locally over LAN; measure time-to-first-audio, seek, range requests, network drop recovery. Blocking risk: UWP network isolation/loopback and DNS/TLS.
2. **Stream metadata/title:** ICY metadata? FFmpeg handles? Validate; if not, display URL host/station only.
3. **DLNA discovery:** hypothesis: SSDP multicast may be restricted; prove UDP socket receive on Xbox before UI work. If blocked, stop and document limitation rather than hiding partial support.
4. **Adaptive streaming:** only after 1 passes; assess HLS/DASH support in bundled FFmpeg; staging buffer states.
5. **Services/DRM:** evaluate only with explicit product decision; if SDK not UWP-native, defer with documented reason.

## 4. Data Model Impact (future)

- Playlist tracks need source discriminator (`local path`, `demo://N`, later `url`) while serializing M3U8 URLs as paths for compatibility (Winamp M3U8 supports URLs); local-only restore unchanged.
- Metadata probe for streams: duration unknown; live flag; title/artist from stream tags if any; error policy bounded retries.
- Analyzer/audio pipeline unchanged (still decode to 48k float PCM). Buffering/underrun source distinct from local ring underrun; UI chip `STREAM`/`BUFFERING`.
- Config keys added only with feature (`network_timeout_sec` etc.); old config loads unchanged.

## 5. Current Decision

Deferred. M4 starts only after M0–M3 parity complete and user confirms priority. Any M4 research task must produce a spike result + doc update before implementation commitment; no speculative networking scaffolding added to Core/UI now.
