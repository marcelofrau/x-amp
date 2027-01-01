<#
.SYNOPSIS
  Client CLI for the X-Amp UWP live HTTP probe (TCP port 8765).
.DESCRIPTION
  Talks to a running X-Amp UWP instance on PC (default http://127.0.0.1:8765) or Xbox
  (-Xbox reads XBOX_IP / XAMP_XBOX_PROBE_URL from .env, or pass -Url).
.EXAMPLE
  pwsh -NoProfile -File scripts/probe.ps1 diag -Xbox
  pwsh -NoProfile -File scripts/probe.ps1 status -Xbox
  pwsh -NoProfile -File scripts/probe.ps1 perf -Xbox -Reset
  pwsh -NoProfile -File scripts/probe.ps1 measure -Xbox -Seconds 20 -Interval 4
  pwsh -NoProfile -File scripts/probe.ps1 logs -Xbox -Tail 80
  pwsh -NoProfile -File scripts/probe.ps1 playlist -Xbox
  pwsh -NoProfile -File scripts/probe.ps1 files -Xbox
  pwsh -NoProfile -File scripts/probe.ps1 files -Xbox -Path 'E:\Videos'
  pwsh -NoProfile -File scripts/probe.ps1 play -Xbox -Path 'E:\Videos\clip.mp4'
  pwsh -NoProfile -File scripts/probe.ps1 fullscreen -Xbox -On 1
  pwsh -NoProfile -File scripts/probe.ps1 mode -Xbox -SkipSws 1
  pwsh -NoProfile -File scripts/probe.ps1 mode -Xbox -Reset
#>
[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [ValidateSet('diag', 'status', 'perf', 'logs', 'config', 'playlist', 'files', 'dump',
        'play', 'pause', 'stop', 'next', 'prev', 'seek', 'fullscreen', 'say', 'mode', 'measure')]
    [string]$Action = 'diag',

    [string]$Url = $(if ($env:XAMP_XBOX_PROBE_URL) { $env:XAMP_XBOX_PROBE_URL } else { 'http://127.0.0.1:8765' }),
    [switch]$Xbox,

    [ValidateSet('main', 'backup')]
    [string]$File = 'main',
    [int]$Tail = 120,
    [long]$Since = -1,

    [string]$Path = '',
    [string]$Out = '',
    [switch]$Png,
    [int]$Index = -1,
    [double]$Sec = 0.0,
    [int]$On = -1,
    [string]$Text = '',

    [int]$SkipSws = -1,
    [int]$SkipUpload = -1,
    [int]$Vsync = -1,
    [int]$MaxHeight = -1,
    [int]$SkipLoopFilter = -2,
    [int]$Threads = -1,
    [switch]$Reset,

    [int]$Seconds = 20,
    [int]$Interval = 4,
    [int]$TimeoutSec = 5
)

$ErrorActionPreference = 'Stop'

if ($Xbox -and -not $PSBoundParameters.ContainsKey('Url')) {
    $envFile = Join-Path (Split-Path $PSScriptRoot -Parent) '.env'
    $envUrl = ''
    $envIp = ''
    if (Test-Path -LiteralPath $envFile) {
        foreach ($line in Get-Content -LiteralPath $envFile) {
            if ($line -match '^\s*([^#=]+?)\s*=\s*(.*)\s*$') {
                $k = $Matches[1].Trim()
                $v = $Matches[2].Trim().Trim('"').Trim("'")
                if ($k -eq 'XAMP_XBOX_PROBE_URL' -and $v) { $envUrl = $v }
                if ($k -eq 'XBOX_IP' -and $v) { $envIp = $v }
            }
        }
    }
    if ($envUrl) { $Url = $envUrl }
    elseif ($envIp) { $Url = "http://${envIp}:8765" }
    elseif (-not $env:XAMP_XBOX_PROBE_URL) { throw 'Set XBOX_IP or XAMP_XBOX_PROBE_URL in .env, or pass -Url.' }
}

$base = $Url.TrimEnd('/')

function Invoke-ProbeGet([string]$Route) {
    return Invoke-RestMethod -Uri "$base$Route" -Method Get -TimeoutSec $TimeoutSec
}

function Invoke-ProbeControl([string]$Route) {
    return Invoke-RestMethod -Uri "$base$Route" -Method Post -Headers @{ 'X-XAmp-Control' = '1' } -TimeoutSec $TimeoutSec
}

function Invoke-ProbeRaw([string]$Route) {
    return Invoke-WebRequest -Uri "$base$Route" -Method Get -TimeoutSec $TimeoutSec
}

switch ($Action) {
    'status' {
        Invoke-ProbeGet '/status' | ConvertTo-Json -Depth 6
    }
    'perf' {
        $q = if ($Reset) { '?reset=1' } else { '' }
        Invoke-ProbeGet "/perf$q" | ConvertTo-Json -Depth 6
    }
    'config' {
        (Invoke-ProbeRaw '/config').Content
    }
    'logs' {
        $q = "file=$File"
        if ($Since -ge 0) { $q += "&since=$Since" } else { $q += "&tail=$Tail" }
        $resp = Invoke-ProbeRaw "/logs?$q"
        $size = $resp.Headers['X-Log-Size']
        Write-Host "# log=$File total_bytes=$size"
        Write-Output $resp.Content
    }
    'playlist' {
        $items = Invoke-ProbeGet '/playlist'
        if (-not $items) { Write-Host '(playlist empty)'; break }
        $items | Format-Table index, is_current, is_video, is_demo, title, path -AutoSize
    }
    'files' {
        $q = if ($Path) { "?path=$([uri]::EscapeDataString($Path))" } else { '' }
        $res = Invoke-ProbeGet "/files$q"
        if ($res.error) { Write-Warning $res.error }
        Write-Host "Path: $(if ($res.path) { $res.path } else { '<drives>' })"
        $res.entries | Format-Table is_dir, is_video, decodable, name, path -AutoSize
    }
    'dump' {
        if (-not $Out) {
            $ts = Get-Date -Format 'yyyyMMdd-HHmmss'
            $Out = "build/probe-dump-$ts.bmp"
        }
        $dir = Split-Path -Parent $Out
        if ($dir -and -not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
        Invoke-WebRequest -Uri "$base/dump" -Method Get -TimeoutSec $TimeoutSec -OutFile $Out | Out-Null
        $lenBytes = (Get-Item -LiteralPath $Out).Length
        if ($Png) {
            Add-Type -AssemblyName System.Drawing
            $pngPath = [System.IO.Path]::ChangeExtension($Out, '.png')
            $bmp = [System.Drawing.Bitmap]::new((Resolve-Path -LiteralPath $Out).Path)
            $bmp.Save($pngPath, [System.Drawing.Imaging.ImageFormat]::Png)
            $bmp.Dispose()
            Write-Output "Saved $Out ($lenBytes bytes) and $pngPath"
        } else {
            Write-Output "Saved $Out ($lenBytes bytes)"
        }
    }
    'play' {
        $parts = @()
        if ($Path) { $parts += "path=$([uri]::EscapeDataString($Path))" }
        elseif ($Index -ge 0) { $parts += "index=$Index" }
        $q = if ($parts.Count) { '?' + ($parts -join '&') } else { '' }
        Invoke-ProbeControl "/play$q" | ConvertTo-Json -Depth 6
    }
    'pause' {
        Invoke-ProbeControl '/pause' | ConvertTo-Json -Depth 6
    }
    'stop' {
        Invoke-ProbeControl '/stop' | ConvertTo-Json -Depth 6
    }
    'next' {
        Invoke-ProbeControl '/next' | ConvertTo-Json -Depth 6
    }
    'prev' {
        Invoke-ProbeControl '/prev' | ConvertTo-Json -Depth 6
    }
    'seek' {
        Invoke-ProbeControl "/seek?sec=$Sec" | ConvertTo-Json -Depth 6
    }
    'fullscreen' {
        $q = if ($On -ge 0) { "?on=$On" } else { '' }
        Invoke-ProbeControl "/fullscreen$q" | ConvertTo-Json -Depth 6
    }
    'say' {
        if (-not $Text) { throw 'say requires -Text.' }
        Invoke-ProbeControl "/message?text=$([uri]::EscapeDataString($Text))" | ConvertTo-Json -Depth 6
    }
    'mode' {
        $parts = @()
        if ($Reset) { $parts += 'reset=1' }
        if ($SkipSws -ge 0) { $parts += "skip_sws=$SkipSws" }
        if ($SkipUpload -ge 0) { $parts += "skip_upload=$SkipUpload" }
        if ($Vsync -ge 0) { $parts += "vsync=$Vsync" }
        if ($MaxHeight -ge 0) { $parts += "max_height=$MaxHeight" }
        if ($SkipLoopFilter -ge -1) { $parts += "skip_loop_filter=$SkipLoopFilter" }
        if ($Threads -ge 0) { $parts += "threads=$Threads" }
        $q = if ($parts.Count) { '?' + ($parts -join '&') } else { '' }
        Invoke-ProbeGet "/mode$q" | ConvertTo-Json -Depth 6
    }
    'diag' {
        $st = Invoke-ProbeGet '/status'
        $pf = Invoke-ProbeGet '/perf'
        $h = $st.host
        $p = $st.playback
        $s = $pf.stream
        $c = $pf.counters
        $m = $pf.mode

        Write-Host "=== HOST ($base) ===" -ForegroundColor Cyan
        Write-Host ("{0} v{1} ({2}) device={3} gpu=`"{4}`" fl={5} bb={6}x{7} ram={8}/{9}MB uptime={10}s" -f `
            $h.app, $h.version, $h.config, $h.device_family, $h.adapter, $h.feature_level, `
            $h.backbuffer_w, $h.backbuffer_h, $h.mem_used_mb, $h.mem_limit_mb, [math]::Round($h.uptime_ms / 1000.0, 1))

        Write-Host "`n=== PLAYBACK & STREAM ===" -ForegroundColor Cyan
        Write-Host ("state={0} has_video={1} fullscreen={2} pos={3:F1}/{4:F1}s codec={5} video={6} sr={7}Hz" -f `
            $p.state, $p.has_video, $st.ui.fullscreen, $p.position_sec, $p.duration_sec, $p.codec, $p.video_codec, $p.sample_rate)
        Write-Host ("path={0}" -f $p.path)
        Write-Host ("stream: codec={0} pix_fmt={1} src={2}x{3} -> out={4}x{5} fps={6:F2} threads={7} (type={8})" -f `
            $s.codec, $s.src_pix_fmt, $s.src_width, $s.src_height, $s.out_width, $s.out_height, `
            $s.stream_fps, $s.thread_count, $s.thread_type)
        Write-Host ("color: space={0} primaries={1} trc={2} range={3} dovi={4} hdr_pq={5}" -f `
            $s.color_space, $s.color_primaries, $s.color_trc, $s.color_range, $s.has_dovi, $s.is_hdr_pq)
        Write-Host ("hwaccel: active={0} | available=[{1}]" -f $s.hwaccel_active, $s.hwaccel_available)
        Write-Host ("mode: skip_sws={0} skip_upload={1} vsync={2} max_h={3} skip_loop={4} threads={5}" -f `
            $m.skip_sws, $m.skip_upload, $m.vsync, $m.max_video_height, $m.skip_loop_filter, $m.video_threads)

        Write-Host ("`n=== PERF (samples={0}/{1} elapsed={2:F1}s dominant={3}) ===" -f `
            $pf.window_samples, $pf.window_cap, ($pf.since_reset_ms / 1000.0), $pf.dominant_stage) -ForegroundColor Cyan
        Write-Host ("rates: ui={0:F1}fps | vid_decode={1:F1}fps | vid_convert={2:F1}fps | vid_upload={3:F1}fps" -f `
            $pf.rates.ui_fps, $pf.rates.video_decode_fps, $pf.rates.video_convert_fps, $pf.rates.video_upload_fps)
        Write-Host ("slow frames: >20ms={0} (total {1}) | >33ms={2} (total {3})" -f `
            $pf.slow_gt20_window, $pf.slow_gt20_total, $pf.slow_gt33_window, $pf.slow_gt33_total)
        Write-Host ("queues/drops: vq_depth={0} aq_bufs={1} underruns={2} starved={3} drop_full={4} drop_overdue={5} skip_nonref={6}" -f `
            $c.video_queue_depth, $c.audio_queued_buffers, $c.audio_underruns, $c.video_queue_starved, `
            $c.video_frames_dropped_queue_full, $c.video_frames_dropped_overdue, $c.skip_frame_nonref_active)

        $rows = @(
            [pscustomobject]@{ stage = 'frame_total';       avg_ms = $pf.render.frame_total_ms.avg;       p50_ms = $pf.render.frame_total_ms.p50;       p95_ms = $pf.render.frame_total_ms.p95;       max_ms = $pf.render.frame_total_ms.max;       n = $pf.render.frame_total_ms.samples }
            [pscustomobject]@{ stage = 'video_decode';      avg_ms = $pf.video.decode_ms.avg;             p50_ms = $pf.video.decode_ms.p50;             p95_ms = $pf.video.decode_ms.p95;             max_ms = $pf.video.decode_ms.max;             n = $pf.video.decode_ms.samples }
            [pscustomobject]@{ stage = 'sws_scale';         avg_ms = $pf.video.sws_scale_ms.avg;          p50_ms = $pf.video.sws_scale_ms.p50;          p95_ms = $pf.video.sws_scale_ms.p95;          max_ms = $pf.video.sws_scale_ms.max;          n = $pf.video.sws_scale_ms.samples }
            [pscustomobject]@{ stage = 'video_upload_only'; avg_ms = $pf.render.video_upload_only_ms.avg; p50_ms = $pf.render.video_upload_only_ms.p50; p95_ms = $pf.render.video_upload_only_ms.p95; max_ms = $pf.render.video_upload_only_ms.max; n = $pf.render.video_upload_only_ms.samples }
            [pscustomobject]@{ stage = 'av_read_frame';     avg_ms = $pf.video.av_read_frame_ms.avg;      p50_ms = $pf.video.av_read_frame_ms.p50;      p95_ms = $pf.video.av_read_frame_ms.p95;      max_ms = $pf.video.av_read_frame_ms.max;      n = $pf.video.av_read_frame_ms.samples }
            [pscustomobject]@{ stage = 'audio_decode';      avg_ms = $pf.video.audio_decode_ms.avg;       p50_ms = $pf.video.audio_decode_ms.p50;       p95_ms = $pf.video.audio_decode_ms.p95;       max_ms = $pf.video.audio_decode_ms.max;       n = $pf.video.audio_decode_ms.samples }
            [pscustomobject]@{ stage = 'worker_work';       avg_ms = $pf.video.worker_work_ms.avg;        p50_ms = $pf.video.worker_work_ms.p50;        p95_ms = $pf.video.worker_work_ms.p95;        max_ms = $pf.video.worker_work_ms.max;        n = $pf.video.worker_work_ms.samples }
            [pscustomobject]@{ stage = 'av_sync_lag';       avg_ms = $pf.video.av_sync_lag_ms.avg;        p50_ms = $pf.video.av_sync_lag_ms.p50;        p95_ms = $pf.video.av_sync_lag_ms.p95;        max_ms = $pf.video.av_sync_lag_ms.max;        n = $pf.video.av_sync_lag_ms.samples }
            [pscustomobject]@{ stage = 'ui_imgui';          avg_ms = $pf.render.ui_ms.avg;                p50_ms = $pf.render.ui_ms.p50;                p95_ms = $pf.render.ui_ms.p95;                max_ms = $pf.render.ui_ms.max;                n = $pf.render.ui_ms.samples }
            [pscustomobject]@{ stage = 'd3d12_wait_fence';  avg_ms = $pf.render.wait_fence_ms.avg;        p50_ms = $pf.render.wait_fence_ms.p50;        p95_ms = $pf.render.wait_fence_ms.p95;        max_ms = $pf.render.wait_fence_ms.max;        n = $pf.render.wait_fence_ms.samples }
            [pscustomobject]@{ stage = 'd3d12_record_exec'; avg_ms = $pf.render.record_exec_ms.avg;       p50_ms = $pf.render.record_exec_ms.p50;       p95_ms = $pf.render.record_exec_ms.p95;       max_ms = $pf.render.record_exec_ms.max;       n = $pf.render.record_exec_ms.samples }
            [pscustomobject]@{ stage = 'd3d12_present';     avg_ms = $pf.render.present_ms.avg;           p50_ms = $pf.render.present_ms.p50;           p95_ms = $pf.render.present_ms.p95;           max_ms = $pf.render.present_ms.max;           n = $pf.render.present_ms.samples }
        )
        $rows | Format-Table -AutoSize
    }
    'measure' {
        $prev = $null
        $sw = [Diagnostics.Stopwatch]::StartNew()
        $rows = for ($i = 0; $i -le [math]::Ceiling($Seconds / $Interval); $i++) {
            $wait = $i * $Interval * 1000 - $sw.ElapsedMilliseconds
            if ($wait -gt 0) { Start-Sleep -Milliseconds $wait }
            $now = @{ Ms = $sw.Elapsed.TotalMilliseconds; Perf = Invoke-ProbeGet '/perf' }
            if ($prev) {
                $a = $prev.Perf; $b = $now.Perf
                $dtSec = [math]::Max(0.001, ($now.Ms - $prev.Ms) / 1000.0)
                $dFrames = $b.total_frames - $a.total_frames
                $dDec = $b.counters.video_frames_decoded - $a.counters.video_frames_decoded
                $dConv = $b.counters.video_frames_converted - $a.counters.video_frames_converted
                $dUp = $b.counters.video_frames_uploaded - $a.counters.video_frames_uploaded
                $dDropFull = $b.counters.video_frames_dropped_queue_full - $a.counters.video_frames_dropped_queue_full
                $dDropLate = $b.counters.video_frames_dropped_overdue - $a.counters.video_frames_dropped_overdue
                $dStarv = $b.counters.video_queue_starved - $a.counters.video_queue_starved
                $dUnder = $b.counters.audio_underruns - $a.counters.audio_underruns
                [pscustomobject]@{
                    t_s      = [math]::Round($now.Ms / 1000.0, 1)
                    ui_fps   = [math]::Round($dFrames / $dtSec, 1)
                    dec_fps  = [math]::Round($dDec / $dtSec, 1)
                    conv_fps = [math]::Round($dConv / $dtSec, 1)
                    up_fps   = [math]::Round($dUp / $dtSec, 1)
                    dec_ms   = [math]::Round($b.video.decode_ms.avg, 2)
                    sws_ms   = [math]::Round($b.video.sws_scale_ms.avg, 2)
                    up_ms    = [math]::Round($b.render.video_upload_only_ms.avg, 2)
                    read_ms  = [math]::Round($b.video.av_read_frame_ms.avg, 2)
                    lag_ms   = [math]::Round($b.video.av_sync_lag_ms.avg, 1)
                    drop_q   = $dDropFull
                    drop_lt  = $dDropLate
                    starv    = $dStarv
                    underrun = $dUnder
                    dominant = $b.dominant_stage
                }
            }
            $prev = $now
        }
        $rows | Format-Table -AutoSize | Out-String -Width 220
    }
}
