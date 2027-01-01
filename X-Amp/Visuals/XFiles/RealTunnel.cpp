// Made from RealTunnelVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class RealTunnelVisualizer final : public IAudioVisualizer
{
public:
static constexpr int BufW = 426;
static constexpr int BufH = 240;
static constexpr int LutW = BufW * 2;
static constexpr int LutH = BufH * 2;
static constexpr int TexSize = 256;
static constexpr int TexMask = TexSize - 1;

static void HslToRgbFloat(float h, float s, float l, float& r, float& g, float& b)
{
            h -= MathF::Floor(h);
            float hue = h * 360.0f;
            float c = (1.0f - Math::Abs(2.0f * l - 1.0f)) * s;
            float x = c * (1.0f - Math::Abs(Mod((hue / 60.0f), 2.0f) - 1.0f));
            float m = l - c / 2.0f;
            float rf, gf, bf;
            if (hue < 60.0f) { rf = c; gf = x; bf = 0.0f; }
            else if (hue < 120.0f) { rf = x; gf = c; bf = 0.0f; }
            else if (hue < 180.0f) { rf = 0.0f; gf = c; bf = x; }
            else if (hue < 240.0f) { rf = 0.0f; gf = x; bf = c; }
            else if (hue < 300.0f) { rf = x; gf = 0.0f; bf = c; }
            else { rf = c; gf = 0.0f; bf = x; }
            r = (rf + m) * 255.0f;
            g = (gf + m) * 255.0f;
            b = (bf + m) * 255.0f;
        }

void Initialize(CanvasDevice device) override
{
            _device = device;
            BuildPolarLut();
            BuildTubeTexture();
        }

void Resize(float width, float height) override
{
            _width = width;
            _height = height;
        }

void Dispose() override
{
            
            {
                _bitmap.Dispose();
                _bitmap = nullptr;
                _device = nullptr;
            }
        }

void BuildPolarLut()
{
            float cx = LutW * 0.5f;
            float cy = LutH * 0.5f;
            float depthScale = BufH * 36.0f;
            float maxDist = MathF::Sqrt(BufW * BufW * 0.25f + BufH * BufH * 0.25f);

            for (int y = 0; y < LutH; y++)
            {
                float dy = y - cy;
                int rowOff = y * LutW;
                for (int x = 0; x < LutW; x++)
                {
                    float dx = x - cx;
                    float dist = MathF::Sqrt(dx * dx + dy * dy);
                    float safeDist = MathF::Max(dist, 2.2f);

                    int depth = (int)(depthScale / safeDist);
                    float ang = MathF::Atan2(dy, dx); 
                    float angNorm = (ang / (MathF::PI * 2.0f)) + 0.5f; 
                    int u = ((int)(angNorm * TexSize)) & TexMask;
                    int sector = Math::Clamp((int)(angNorm * 26.0f), 0, 25);

                    float shade = Math::Clamp((dist - 5.0f) / (maxDist * 0.85f), 0.0f, 1.0f);
                    shade = MathF::Pow(shade, 0.78f);

                    int idx = rowOff + x;
                    _lutDepth[idx] = (ushort)(depth & 0xFFFF);
                    _lutAngle[idx] = (byte)u;
                    _lutShade[idx] = (byte)(shade * 255.0f);
                    _lutSector[idx] = (byte)sector;
                }
            }
        }

void BuildTubeTexture()
{
            
            for (int v = 0; v < TexSize; v++)
            {
                float vf = (v / (float)TexSize) * MathF::PI * 2.0f;
                
                float ringBand = MathF::Pow(0.5f + 0.5f * MathF::Cos(vf * 6.0f), 4.0f);
                float fineRing = MathF::Pow(0.5f + 0.5f * MathF::Cos(vf * 18.0f), 6.0f);

                for (int u = 0; u < TexSize; u++)
                {
                    float uf = (u / (float)TexSize) * MathF::PI * 2.0f;

                    float ribs = MathF::Pow(0.5f + 0.5f * MathF::Cos(uf * 13.0f), 5.0f);
                    float helix = MathF::Pow(0.5f + 0.5f * MathF::Sin(uf * 4.0f + vf * 4.0f), 3.5f);
                    float plasma = 0.5f + 0.5f * MathF::Sin(uf * 3.0f - vf * 2.0f + MathF::Sin(vf * 3.0f + uf * 2.0f));

                    int tileU = (u >> 4) & 1;
                    int tileV = (v >> 4) & 1;
                    float checker = ((tileU ^ tileV) == 0) ? 0.24f : 0.08f;

                    float core = Math::Clamp(checker + plasma * 0.34f + ringBand * 0.55f + ribs * 0.42f, 0.0f, 1.0f);
                    float accent = Math::Clamp(helix * 0.65f + fineRing * 0.55f + ringBand * ribs * 0.90f, 0.0f, 1.0f);

                    int idx = (v << 8) | u;
                    _texCore[idx] = (byte)(core * 255.0f);
                    _texAccent[idx] = (byte)(accent * 255.0f);
                }
            }
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            float dt = Math::Clamp((float)elapsed.TotalSeconds, 0.001f, 0.05f);
            _time += dt;

            if (data.BandLevels != nullptr && data.BandLevels.Length > 0)
            {
                int n = data.BandLevels.Length;
                float bass = 0.0f, mid = 0.0f, treble = 0.0f;
                int bEnd = Math::Min(6, n);
                int mStart = Math::Min(8, n), mEnd = Math::Min(16, n);
                int tStart = Math::Min(16, n), tEnd = Math::Min(26, n);
                for (int i = 0; i < bEnd; i++) bass += data.BandLevels[i];
                bass /= Math::Max(1, bEnd);
                for (int i = mStart; i < mEnd; i++) mid += data.BandLevels[i];
                mid /= Math::Max(1, mEnd - mStart);
                for (int i = tStart; i < tEnd; i++) treble += data.BandLevels[i];
                treble /= Math::Max(1, tEnd - tStart);

                _smoothBass += (bass - _smoothBass) * 0.28f;
                _smoothMid += (mid - _smoothMid) * 0.25f;
                _smoothTreble += (treble - _smoothTreble) * 0.25f;
                _beatPulse = Math::Max(_beatPulse * MathF::Pow(0.05f, dt), data.Beat);

                for (int i = 0; i < 26 && i < n; i++)
                {
                    float target = Math::Clamp(data.BandLevels[i] * 1.3f, 0.0f, 1.2f);
                    _sectorBands[i] += (target - _sectorBands[i]) * (target > _sectorBands[i] ? 0.50f : 0.16f);
                }

                _ringCooldown -= dt;
                if (data.Beat > 0.52f && _ringCooldown <= 0.0f)
                {
                    _ringCooldown = 0.24f;
                    int idx = _nextRing;
                    _nextRing = Mod((_nextRing + 1), _ringPulse.Length);
                    _ringActive[idx] = true;
                    _ringPulse[idx] = 240.0f; 
                }
            }

            _depthScroll += (95.0f + _smoothBass * 185.0f + _beatPulse * 115.0f) * dt;
            
            float spinDir = MathF::Sin(_time * 0.28f);
            _angleScroll += (18.0f + _smoothMid * 36.0f) * spinDir * dt;
            _hueShift = Mod((_hueShift + (0.045f + _smoothTreble * 0.08f) * dt), 1.0f);

            for (int i = 0; i < _ringPulse.Length; i++)
            {
                if (!_ringActive[i]) continue;
                _ringPulse[i] -= (140.0f + _smoothBass * 160.0f) * dt;
                if (_ringPulse[i] < 10.0f) _ringActive[i] = false;
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width <= 0 || _height <= 0) return;

            if (ds.Dpi > 0.0f && MathF::Abs(ds.Dpi - _dpi) > 0.1f)
                _dpi = ds.Dpi;

            {
                if (_device == nullptr) return;
                EnsureBitmap();
                if (_bitmap == nullptr) return;

                RenderTunnel();
                _bitmap.SetPixelBytes(_pixels);
                ds.DrawImage(_bitmap, Rect(0, 0, _width, _height), _bitmap.Bounds,
                    1.0f, CanvasImageInterpolation::Linear);
            }
        }

void EnsureBitmap()
{
            if (_bitmap != nullptr && MathF::Abs(_bitmap.Dpi - _dpi) < 0.1f) return;
            _bitmap.Dispose();
            _bitmap = CanvasBitmap::CreateFromBytes(
                _device, _pixels, BufW, BufH, DirectXPixelFormat::B8G8R8A8UIntNormalized, _dpi);
        }

void RenderTunnel()
{
            
            int shiftX = (BufW >> 1) + (int)(MathF::Sin(_time * 0.72f) * (BufW * 0.24f) + MathF::Cos(_time * 0.37f) * (BufW * 0.10f));
            int shiftY = (BufH >> 1) + (int)(MathF::Cos(_time * 0.58f) * (BufH * 0.24f) + MathF::Sin(_time * 0.43f) * (BufH * 0.08f));
            shiftX = Math::Clamp(shiftX, 4, LutW - BufW - 4);
            shiftY = Math::Clamp(shiftY, 4, LutH - BufH - 4);

            int depthOff = (int)_depthScroll;
            int angleOff = (int)_angleScroll;

            float pR{}; float pG{}; float pB{}; HslToRgbFloat(_hueShift, 0.88f, 0.52f, pR, pG, pB);
            float aR{}; float aG{}; float aB{}; HslToRgbFloat(Mod((_hueShift + 0.34f), 1.0f), 0.96f, 0.64f, aR, aG, aB);

            float beatGlow = 0.20f + _beatPulse * 0.45f;
            float coreCenterX = (LutW * 0.5f) - shiftX;
            float coreCenterY = (LutH * 0.5f) - shiftY;
            float coreHaloR = 46.0f + _smoothBass * 28.0f + _beatPulse * 20.0f;
            float invCoreHalo = 1.0f / coreHaloR;

            byte* pDstBytes = _pixels.Data();
            ushort* pDepth = _lutDepth.Data();
            byte* pAngle = _lutAngle.Data();
            byte* pShade = _lutShade.Data();
            byte* pSector = _lutSector.Data();
            byte* pCore = _texCore.Data();
            byte* pAccent = _texAccent.Data();
            float* pBands = _sectorBands.Data();
            {
                uint* pDst = (uint*)pDstBytes;

                for (int y = 0; y < BufH; y++)
                {
                    int lutRow = (y + shiftY) * LutW + shiftX;
                    uint* dstRow = pDst + y * BufW;
                    float dy = y - coreCenterY;
                    float dy2 = dy * dy;

                    for (int x = 0; x < BufW; x++)
                    {
                        int lIdx = lutRow + x;
                        int rawDepth = pDepth[lIdx];
                        int v = (rawDepth + depthOff) & TexMask;
                        
                        int twist = rawDepth >> 2;
                        int u = (pAngle[lIdx] + angleOff + twist) & TexMask;

                        int tIdx = (v << 8) | u;
                        float core = pCore[tIdx] * (1.0f / 255.0f);
                        float acc = pAccent[tIdx] * (1.0f / 255.0f);
                        float shade = pShade[lIdx] * (1.0f / 255.0f);

                        float bandBoost = pBands[pSector[lIdx]];
                        float wallGain = (0.65f + bandBoost * 0.95f) * shade;

                        float ringHit = 0.0f;
                        for (int k = 0; k < 4; k++)
                        {
                            if (!_ringActive[k]) continue;
                            float dRing = MathF::Abs(rawDepth - _ringPulse[k]);
                            if (dRing < 16.0f)
                            {
                                float f = 1.0f - dRing * (1.0f / 16.0f);
                                ringHit += f * f;
                            }
                        }

                        float r = (pR * core * wallGain + aR * acc * (wallGain + bandBoost * 0.35f)) + ringHit * (180.0f + aR * 0.4f) * shade;
                        float g = (pG * core * wallGain + aG * acc * (wallGain + bandBoost * 0.35f)) + ringHit * (210.0f + aG * 0.4f) * shade;
                        float b = (pB * core * wallGain + aB * acc * (wallGain + bandBoost * 0.35f)) + ringHit * (255.0f) * shade;

                        float dx = x - coreCenterX;
                        float d2 = dx * dx + dy2;
                        if (d2 < coreHaloR * coreHaloR)
                        {
                            float cf = 1.0f - MathF::Sqrt(d2) * invCoreHalo;
                            float cf2 = cf * cf * (0.55f + beatGlow);
                            r += (130.0f + aR * 0.5f) * cf2;
                            g += (180.0f + aG * 0.5f) * cf2;
                            b += 255.0f * cf2;
                        }

                        uint r8 = (uint)Math::Clamp((int)r, 0, 255);
                        uint g8 = (uint)Math::Clamp((int)g, 0, 255);
                        uint b8 = (uint)Math::Clamp((int)b, 0, 255);
                        dstRow[x] = 0xFF000000u | (r8 << 16) | (g8 << 8) | b8;
                    }
                }
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.28f;
            pipeline.FeedbackZoom = 1.005f;
            pipeline.FeedbackDecay = 0.03f;
            pipeline.BloomEnabled = true;
            pipeline.BloomAmount = 0.42f;
            pipeline.BloomBlur = 7.5f;
            pipeline.BloomThreshold = 0.26f;
            pipeline.VignetteEnabled = true;
            pipeline.VignetteAmount = 0.24f;
        }

Arr<ushort> _lutDepth = Arr<ushort>(LutW * LutH);
Arr<byte> _lutAngle = Arr<byte>(LutW * LutH);
Arr<byte> _lutShade = Arr<byte>(LutW * LutH);
Arr<byte> _lutSector = Arr<byte>(LutW * LutH);
Arr<byte> _texCore = Arr<byte>(TexSize * TexSize);
Arr<byte> _texAccent = Arr<byte>(TexSize * TexSize);
Arr<byte> _pixels = Arr<byte>(BufW * BufH * 4);
Arr<float> _sectorBands = Arr<float>(26);
Arr<float> _ringPulse = Arr<float>(4);
Arr<bool> _ringActive = Arr<bool>(4);
int _nextRing{};
float _ringCooldown{};
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _beatPulse{};
float _time{}, _depthScroll{}, _angleScroll{}, _hueShift{};
float _width{}, _height{};
float _dpi = 96.0f;
CanvasDevice _device{};
CanvasBitmap _bitmap{};
};
}

std::unique_ptr<IAudioVisualizer> MakeRealTunnel()
{
    return std::make_unique<RealTunnelVisualizer>();
}
}
