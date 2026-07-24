# Playback — X-Amp

## Overview

X-Amp uses a pluggable playback architecture. Multiple `IPlaybackEngine` implementations handle different media sources.

## Architecture

```
PlaybackManager
├── IPlaybackEngine (current)
│   ├── NativePlaybackEngine    (Phase 1: Windows.Media.Playback)
│   ├── FFmpegPlaybackEngine    (Phase 2: FFmpeg via FFmpegAutoGen)
│   └── DLNAPlaybackEngine      (Phase 2: HTTP streaming)
├── Playlist
└── AudioAnalyzer
```

## IPlaybackEngine Interface

```csharp
public interface IPlaybackEngine : IDisposable
{
    // Playback control
    Task LoadAsync(string filePath);
    Task LoadAsync(Uri streamUri);
    void Play();
    void Pause();
    void Stop();
    void Seek(TimeSpan position);

    // Volume
    double Volume { get; set; }
    bool IsMuted { get; set; }

    // State
    bool IsPlaying { get; }
    bool IsPaused { get; }
    TimeSpan Position { get; }
    TimeSpan Duration { get; }
    MediaState State { get; }

    // Events
    event EventHandler<MediaOpenedEventArgs> MediaOpened;
    event EventHandler MediaEnded;
    event EventHandler<MediaFailedEventArgs> MediaFailed;

    // Analysis (optional)
    IObservable<AudioData> AudioDataStream { get; }
}
```

## NativePlaybackEngine (Phase 1)

Uses `Windows.Media.Playback.MediaPlayer`.

### Supported Formats

| Format | Codec | Support |
|--------|-------|---------|
| MP3 | MPEG Layer 3 | ✅ Full |
| FLAC | FLAC | ✅ Full |
| WAV | PCM | ✅ Full |
| AAC | AAC-LC, HE-AAC | ✅ Full |
| OGG | Vorbis | ⚠️ Limited (codec dependent) |
| WMA | Windows Media Audio | ✅ Full |
| MP4 | H.264/AAC | ✅ Video |
| MKV | Various | ⚠️ Limited |
| AVI | Various | ⚠️ Limited |

### Loading Flow

```
1. Validate file path
2. Try StorageFile.GetFileFromPathAsync()
3. If fails (Xbox USB E_ACCESSDENIED):
   a. Try StorageFolder.GetFolderFromPathAsync()
   b. Fallback: FileStream → MediaSource.CreateFromStream()
4. Create MediaSource from file/stream
5. Set as MediaPlayer.Source
6. Subscribe to MediaOpened/MediaEnded/MediaFailed
```

### Xbox USB Drive Handling

On Xbox, USB drives may fail with `E_ACCESSDENIED` when using `StorageFile` APIs. Fallback path:

```csharp
var stream = new FileStream(path, FileMode.Open, FileAccess.Read);
var mediaStream = stream.AsRandomAccessStream();
var mediaSource = MediaSource.CreateFromStream(mediaStream, "audio/mpeg");
```

## FFmpegPlaybackEngine (Phase 2)

Uses FFmpeg via FFmpegAutoGen bindings.

### When to Use

- Formats not supported by MediaFoundation
- Advanced seeking
- Custom audio processing
- DRM-free content requiring specific codecs

### Dependencies

- `FFmpeg.AutoGen` NuGet package
- FFmpeg binaries compiled for UWP/x64

## DLNAPlaybackEngine (Phase 2)

Streams from DLNA/UPnP media servers.

### Flow

```
1. Discover DLNA servers on network
2. Browse server's media library
3. Get streaming URL for selected track
4. Create MediaSource from HTTP URI
5. Play via MediaPlayer
```

## PlaybackManager

Orchestrates playback across engines and playlist.

### Responsibilities

- Current track management
- Queue/playlist integration
- Shuffle and repeat modes
- Volume normalization
- Error recovery

### Shuffle Algorithm

Fisher-Yates shuffle on playlist indices:

```csharp
for (int i = shuffleIndices.Length - 1; i > 0; i--)
{
    int j = random.Next(i + 1);
    (shuffleIndices[i], shuffleIndices[j]) = (shuffleIndices[j], shuffleIndices[i]);
}
```

### Repeat Modes

| Mode | Behavior |
|------|----------|
| None | Stop at end of playlist |
| One | Repeat current track |
| All | Loop to beginning of playlist |

## Audio Analysis

Real-time FFT analysis for visualizers.

### Pipeline

```
AudioGraph
├── AudioDeviceOutputNode → speakers
├── AudioFrameOutputNode → FFT analysis
└── Input node (file or stream)
```

### FFT Configuration

| Parameter | Value |
|-----------|-------|
| Sample size | 2048 samples |
| Window function | Hamming |
| Frequency bands | 26 (logarithmic, 40Hz–20kHz) |
| Beat detection | Energy threshold 1.5x moving average |

## Background Audio

X-Amp continues playing when minimized or screen is off.

### Implementation

- Handle `EnteredBackground` event
- Reduce memory usage (unload UI)
- Keep `MediaPlayer` alive
- Handle `LeavingBackground` to restore UI

## System Media Transport Controls

Integration with Xbox system media controls:

```csharp
var smtc = MediaPlayer.SystemMediaTransportControls;
smtc.IsPlayEnabled = true;
smtc.IsPauseEnabled = true;
smtc.IsNextEnabled = true;
smtc.IsPreviousEnabled = true;
```

Displays album art and track info in Xbox guide.
