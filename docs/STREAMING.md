# Streaming — X-Amp

## Overview

X-Amp supports local media playback and DLNA/UPnP network streaming. Streaming service integration (Spotify, Deezer) is limited to metadata enrichment, not audio playback.

## Streaming Architecture

```
PlaybackManager
├── LocalPlaybackEngine      (disk, USB)
├── DLNAPlaybackEngine       (network servers)
└── FFmpegPlaybackEngine     (HTTP streams)

MetadataService
├── SpotifyMetadataProvider   (album art, track info)
├── DeezerMetadataProvider    (album art, track info)
└── LocalMetadataProvider     (ID3 tags)
```

## Local Media

### Supported Sources

| Source | Support | Notes |
|--------|---------|-------|
| Internal storage | ✅ Full | Xbox hard drive |
| USB drive | ⚠️ Partial | E_ACCESSDENIED fallback |
| SD card | ✅ Full | Via StorageFile APIs |

### File Access

```
StorageFile.GetFileFromPathAsync(path)
  ↓ fails on USB
StorageFolder.GetFolderFromPathAsync(path)
  ↓ fails
FileStream → MediaSource.CreateFromStream()
```

## DLNA/UPnP (Phase 2)

### Supported Servers

| Server | Protocol | Status |
|--------|----------|--------|
| Plex | DLNA | ✅ Tested |
| Emby | DLNA | ✅ Tested |
| Jellyfin | DLNA | ✅ Tested |
| Windows Media Player | DLNA | ✅ Tested |
| Serviio | DLNA | ⚠️ Partial |

### Discovery

```csharp
// SSDP discovery
var discovery = new SsdpDeviceLocator();
var devices = await discovery.DiscoverDevicesAsync();
```

### Playback Flow

```
1. Discover servers on network (SSDP)
2. User selects server
3. Browse server's media library (DIDL-Lite XML)
4. User selects track
5. Get streaming URL (HTTP)
6. Create MediaSource from URI
7. Play via MediaPlayer
```

### Protocol

- **Discovery:** SSDP (Simple Service Discovery Protocol)
- **Control:** SOAP (Simple Object Access Protocol)
- **Content:** DIDL-Lite XML
- **Streaming:** HTTP/HTTPS

## Streaming Services (Metadata Only)

### Spotify

| Capability | Status | Notes |
|------------|--------|-------|
| Search tracks | ✅ Works | Web API |
| Get track metadata | ✅ Works | Title, artist, album, duration |
| Get album art | ✅ Works | High-res images |
| Playback control | ⚠️ Premium only | `GET /v1/me/player/*` |
| Audio streaming | ❌ Not possible | Web Playback SDK requires browser |

### Deezer

| Capability | Status | Notes |
|------------|--------|-------|
| Search tracks | ✅ Works | REST API |
| Get track metadata | ✅ Works | Title, artist, album, duration |
| Get album art | ✅ Works | High-res images |
| Playback | ⚠️ Unclear | Web Player SDK licensing unclear |

### Integration Design

```csharp
public interface IMetadataProvider
{
    Task<TrackMetadata> GetMetadataAsync(string title, string artist, string album);
    Task<byte[]> GetCoverArtAsync(string title, string artist, string album);
    bool IsAvailable { get; }
}

// Aggregator combines multiple providers
public class MetadataAggregator
{
    private readonly List<IMetadataProvider> providers;

    public async Task<TrackMetadata> GetMetadataAsync(...)
    {
        foreach (var provider in providers.Where(p => p.IsAvailable))
        {
            var metadata = await provider.GetMetadataAsync(...);
            if (metadata != null) return metadata;
        }
        return null;
    }
}
```

## HTTP Streaming (General)

### Adaptive Streaming

UWP supports HLS and DASH adaptive streaming:

```csharp
var mediaSource = MediaSource.CreateFromUri(new Uri("https://example.com/stream.m3u8"));
```

### Supported Protocols

| Protocol | Support |
|----------|---------|
| HTTP | ✅ Full |
| HTTPS | ✅ Full |
| HLS | ✅ Full |
| DASH | ✅ Full |
| RTSP | ⚠️ Limited |
| RTMP | ❌ Not supported |

## DRM

### PlayReady

UWP supports PlayReady DRM for protected content:

```csharp
var protectionManager = new MediaProtectionManager();
// Configure PlayReady DRM
```

**Note:** X-Amp does not plan to support DRM content in MVP.

## Error Handling

| Error | Recovery |
|-------|----------|
| Network timeout | Retry 3x with exponential backoff |
| Server not found | Show "Server unavailable" message |
| Unsupported format | Show "Format not supported" message |
| DRM blocked | Show "Protected content" message |
| Bandwidth exceeded | Reduce quality (if adaptive) |

## Caching

| Content | Cache Strategy |
|---------|----------------|
| Album art | SQLite BLOB, 30-day TTL |
| Metadata | SQLite, 90-day TTL |
| Stream segments | OS cache (no custom) |
| DLNA browse results | In-memory, 5-minute TTL |
