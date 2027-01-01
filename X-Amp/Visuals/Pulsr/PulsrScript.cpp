#include "PulsrScript.h"
#include "PulsrStage.h"

#include <Windows.h>
#define USE_EDGEMODE_JSRT
#include <jsrt.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace XAmp::Visuals::Pulsr
{
struct Script::Shared
{
    std::string look;
    int width = 0;
    int height = 0;

    std::mutex lock;
    std::condition_variable asked;
    std::condition_variable answered;
    std::vector<float> left;
    std::vector<float> right;
    float owed = 0.0f;
    bool due = false;
    bool busy = true;
    bool quit = false;
    std::deque<Order> ready;
    std::string error;
};

namespace
{
constexpr double kSampleRate = 48000.0;
// Sound kept for the script while it is busy; older than this, it has nothing to show for it.
constexpr std::size_t kMostSound = 48000;
// Seconds between two lines in the log on how a script keeps up.
constexpr double kTellsEvery = 10.0;

std::string ReadAsset(const std::string& name)
{
    std::ifstream file(AssetPath(name), std::ios::binary);
    if (!file)
        throw std::runtime_error("the file " + name + " is missing");
    return std::string(std::istreambuf_iterator<char>(file), {});
}

// A picture file as rows of RGBA from the top, its colours multiplied by how much they cover.
std::vector<std::uint8_t> ReadPicture(const std::string& name, unsigned width, unsigned height)
{
    using Microsoft::WRL::ComPtr;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    std::vector<std::uint8_t> pixels(std::size_t{ width } * height * 4);
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    if (SUCCEEDED(hr)) hr = wic->CreateDecoderFromFilename(AssetPath(name).c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder);
    if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);
    if (SUCCEEDED(hr)) hr = wic->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr)) hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr)) hr = converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data());
    if (FAILED(hr))
        throw std::runtime_error("the picture " + name + " could not be read");
    return pixels;
}

std::wstring Wide(const std::string& text)
{
    std::wstring wide(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size()));
    return wide;
}

// The engine itself, with what scripts/pulsr/browser.js asks of its host. Lives on one thread.
class Engine
{
public:
    std::deque<Order> orders;
    std::string error;
    double now = 0.0;

    Engine()
    {
        Check(JsCreateRuntime(JsRuntimeAttributeNone, nullptr, &m_runtime), "start the engine");
        JsContextRef context = nullptr;
        Check(JsCreateContext(m_runtime, &context), "make a context");
        Check(JsSetCurrentContext(context), "enter the context");
        Check(JsSetPromiseContinuationCallback(
            [](JsValueRef task, void* state)
            {
                JsAddRef(task, nullptr);
                static_cast<Engine*>(state)->m_tasks.push_back(task);
            }, this), "take promises");

        JsGetUndefinedValue(&m_undefined);
        JsValueRef global = nullptr;
        JsGetGlobalObject(&global);
        Set(global, L"globalThis", global);
        JsValueRef host = nullptr;
        JsCreateObject(&host);
        Set(global, L"host", host);
        Give(host, L"now", [](Engine& e, JsValueRef*, int) { JsValueRef v = nullptr; JsDoubleToNumber(e.now, &v); return v; });
        Give(host, L"log", [](Engine& e, JsValueRef* a, int) { Say(e.Text(a[0])); return e.m_undefined; });
        Give(host, L"fail", [](Engine& e, JsValueRef* a, int) { e.error = e.Text(a[0]); return e.m_undefined; });
        Give(host, L"make", [](Engine& e, JsValueRef* a, int)
        {
            Order order;
            order.what = e.Text(a[0]);
            order.id = static_cast<std::uint32_t>(Number(a[1]));
            order.text = e.Text(a[2]);
            e.orders.push_back(std::move(order));
            return e.m_undefined;
        });
        Give(host, L"data", [](Engine& e, JsValueRef* a, int)
        {
            Order order;
            order.kind = Order::Kind::Data;
            order.what = e.Text(a[0]);
            order.id = static_cast<std::uint32_t>(Number(a[1]));
            if (order.what == "texture")
                order.text = e.Text(a[2]);
            else
                order.at = static_cast<std::uint32_t>(Number(a[2]));
            order.pitch = static_cast<std::uint32_t>(Number(a[3]));
            BYTE* bytes = nullptr;
            unsigned size = 0;
            const auto from = static_cast<std::size_t>(Number(a[5]));
            const auto count = static_cast<std::size_t>(Number(a[6]));
            if (JsGetArrayBufferStorage(a[4], &bytes, &size) == JsNoError && from + count <= size)
                order.bytes.assign(bytes + from, bytes + from + count);
            else
                e.error = "the script sent something that is not bytes";
            e.orders.push_back(std::move(order));
            return e.m_undefined;
        });
        Give(host, L"submit", [](Engine& e, JsValueRef* a, int)
        {
            BYTE* bytes = nullptr;
            unsigned size = 0;
            JsTypedArrayType type{};
            int each = 0;
            if (JsGetTypedArrayStorage(a[0], &bytes, &size, &type, &each) == JsNoError && each == 8)
            {
                Order order;
                order.kind = Order::Kind::Submit;
                order.numbers.resize(size / 8);
                std::memcpy(order.numbers.data(), bytes, size);
                e.orders.push_back(std::move(order));
            }
            return e.m_undefined;
        });
        Give(host, L"sheet", [](Engine& e, JsValueRef* a, int)
        {
            const auto width = static_cast<unsigned>(Number(a[0]));
            const auto height = static_cast<unsigned>(Number(a[1]));
            try
            {
                return e.Bytes(ReadPicture("sheet-" + std::to_string(width) + "x" + std::to_string(height) + ".png", width, height));
            }
            catch (const std::exception& why)
            {
                e.error = why.what();
                return e.Bytes(std::vector<std::uint8_t>(std::size_t{ width } * height * 4));
            }
        });
        Give(host, L"file", [](Engine& e, JsValueRef* a, int)
        {
            try
            {
                const std::string file = ReadAsset(e.Text(a[0]));
                return e.Bytes({ file.begin(), file.end() });
            }
            catch (const std::exception& why)
            {
                e.error = why.what();
                return e.m_undefined;
            }
        });
    }

    ~Engine()
    {
        JsSetCurrentContext(JS_INVALID_REFERENCE);
        if (m_runtime != JS_INVALID_RUNTIME_HANDLE)
            JsDisposeRuntime(m_runtime);
    }

    void Run(const std::wstring& code)
    {
        JsValueRef result = nullptr;
        Look(JsRunScript(code.c_str(), JS_SOURCE_CONTEXT_NONE, L"pulsr", &result));
        Settle();
    }

    // Calls one of the functions of the script's `pulsr`.
    void Call(const wchar_t* name, std::vector<JsValueRef> arguments)
    {
        JsValueRef global = nullptr;
        JsGetGlobalObject(&global);
        const JsValueRef pulsr = Get(global, L"pulsr");
        arguments.insert(arguments.begin(), pulsr);
        JsValueRef result = nullptr;
        Look(JsCallFunction(Get(pulsr, name), arguments.data(), static_cast<unsigned short>(arguments.size()), &result));
        Settle();
    }

    static JsValueRef Value(double number)
    {
        JsValueRef v = nullptr;
        JsDoubleToNumber(number, &v);
        return v;
    }
    static JsValueRef Value(const std::string& text)
    {
        const std::wstring wide = Wide(text);
        JsValueRef v = nullptr;
        JsPointerToString(wide.c_str(), wide.size(), &v);
        return v;
    }
    static JsValueRef Value(const std::vector<float>& numbers)
    {
        JsValueRef v = nullptr;
        JsCreateTypedArray(JsArrayTypeFloat32, JS_INVALID_REFERENCE, 0, static_cast<unsigned>(numbers.size()), &v);
        BYTE* bytes = nullptr;
        unsigned size = 0;
        if (JsGetTypedArrayStorage(v, &bytes, &size, nullptr, nullptr) == JsNoError && size > 0)
            std::memcpy(bytes, numbers.data(), size);
        return v;
    }

private:
    using Given = JsValueRef (*)(Engine&, JsValueRef*, int);
    static constexpr int kMostArguments = 7;

    JsRuntimeHandle m_runtime = JS_INVALID_RUNTIME_HANDLE;
    JsValueRef m_undefined = nullptr;
    std::deque<JsValueRef> m_tasks;
    std::deque<std::pair<Engine*, Given>> m_given;

    static void Check(JsErrorCode code, const char* what)
    {
        if (code != JsNoError)
            throw std::runtime_error(std::string("could not ") + what + " (" + std::to_string(code) + ")");
    }

    static double Number(JsValueRef v)
    {
        double number = 0.0;
        JsNumberToDouble(v, &number);
        return number;
    }

    std::string Text(JsValueRef v)
    {
        JsValueRef text = nullptr;
        const wchar_t* chars = nullptr;
        std::size_t length = 0;
        if (JsConvertValueToString(v, &text) != JsNoError || JsStringToPointer(text, &chars, &length) != JsNoError)
            return {};
        std::string out(static_cast<std::size_t>(WideCharToMultiByte(CP_UTF8, 0, chars, static_cast<int>(length), nullptr, 0, nullptr, nullptr)), '\0');
        WideCharToMultiByte(CP_UTF8, 0, chars, static_cast<int>(length), out.data(), static_cast<int>(out.size()), nullptr, nullptr);
        return out;
    }

    JsValueRef Bytes(const std::vector<std::uint8_t>& from)
    {
        JsValueRef v = nullptr;
        JsCreateArrayBuffer(static_cast<unsigned>(from.size()), &v);
        BYTE* bytes = nullptr;
        unsigned size = 0;
        if (JsGetArrayBufferStorage(v, &bytes, &size) == JsNoError && size > 0)
            std::memcpy(bytes, from.data(), size);
        return v;
    }

    static void Set(JsValueRef object, const wchar_t* name, JsValueRef value)
    {
        JsPropertyIdRef id = nullptr;
        JsGetPropertyIdFromName(name, &id);
        JsSetProperty(object, id, value, true);
    }
    static JsValueRef Get(JsValueRef object, const wchar_t* name)
    {
        JsPropertyIdRef id = nullptr;
        JsValueRef value = nullptr;
        JsGetPropertyIdFromName(name, &id);
        JsGetProperty(object, id, &value);
        return value;
    }

    void Give(JsValueRef host, const wchar_t* name, Given function)
    {
        m_given.emplace_back(this, function);
        JsValueRef made = nullptr;
        JsCreateFunction(
            [](JsValueRef, bool, JsValueRef* arguments, unsigned short count, void* state) -> JsValueRef
            {
                const auto& [engine, run] = *static_cast<std::pair<Engine*, Given>*>(state);
                // The first is `this`. Any left out are undefined.
                JsValueRef own[kMostArguments];
                for (int i = 0; i < kMostArguments; ++i)
                    own[i] = i + 1 < count ? arguments[i + 1] : engine->m_undefined;
                return run(*engine, own, count - 1);
            }, &m_given.back(), &made);
        Set(host, name, made);
    }

    // Notes what the script threw, if it did.
    void Look(JsErrorCode code)
    {
        if (code == JsNoError)
            return;
        JsValueRef thrown = nullptr;
        if (JsGetAndClearException(&thrown) != JsNoError)
        {
            error = "the engine stopped (" + std::to_string(code) + ")";
            return;
        }
        const JsValueRef stack = Get(thrown, L"stack");
        JsValueType type = JsUndefined;
        if (stack)
            JsGetValueType(stack, &type);
        error = Text(type == JsString ? stack : thrown).substr(0, 600);
    }

    // Runs what promises have waiting.
    void Settle()
    {
        while (!m_tasks.empty() && error.empty())
        {
            const JsValueRef task = m_tasks.front();
            m_tasks.pop_front();
            JsValueRef self[] = { m_undefined };
            JsValueRef result = nullptr;
            Look(JsCallFunction(task, self, 1, &result));
            JsRelease(task, nullptr);
        }
    }
};
}

Script::Script(std::string look, int width, int height) : m_shared(std::make_shared<Shared>())
{
    m_shared->look = std::move(look);
    m_shared->width = width;
    m_shared->height = height;
    std::thread([shared = m_shared]
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        (void)CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::string error;
        const auto hand = [&](Engine& engine)
        {
            const std::scoped_lock hold(shared->lock);
            std::move(engine.orders.begin(), engine.orders.end(), std::back_inserter(shared->ready));
            engine.orders.clear();
            shared->busy = false;
            shared->answered.notify_all();
        };
        try
        {
            Engine engine;
            engine.Run(Wide(ReadAsset("pulsr.js")));
            if (engine.error.empty())
                engine.Call(L"open", { Engine::Value(shared->look), Engine::Value(double(shared->width)), Engine::Value(double(shared->height)) });
            hand(engine);
            // How it keeps up, told now and then.
            using Clock = std::chrono::steady_clock;
            auto since = Clock::now();
            double worked = 0.0;
            int made = 0;
            while (engine.error.empty())
            {
                std::vector<float> left;
                std::vector<float> right;
                float seconds = 0.0f;
                int width = 0;
                int height = 0;
                {
                    std::unique_lock hold(shared->lock);
                    shared->asked.wait(hold, [&] { return shared->due || shared->quit; });
                    if (shared->quit)
                        break;
                    left.swap(shared->left);
                    right.swap(shared->right);
                    seconds = std::exchange(shared->owed, 0.0f);
                    width = shared->width;
                    height = shared->height;
                    shared->due = false;
                    shared->busy = true;
                }
                const auto began = Clock::now();
                engine.now += seconds * 1000.0;
                engine.Call(L"hear", { Engine::Value(left), Engine::Value(right), Engine::Value(double(left.size())), Engine::Value(kSampleRate) });
                if (engine.error.empty())
                    engine.Call(L"frame", { Engine::Value(double(width)), Engine::Value(double(height)), Engine::Value(double(seconds)) });
                hand(engine);
                const auto ended = Clock::now();
                worked += std::chrono::duration<double, std::milli>(ended - began).count();
                ++made;
                if (const double passed = std::chrono::duration<double>(ended - since).count(); passed > kTellsEvery)
                {
                    char line[128]{};
                    std::snprintf(line, sizeof(line), "%s: %.1f pictures a second, %.1f ms each", shared->look.c_str(), made / passed, worked / made);
                    Say(line);
                    since = ended;
                    worked = 0.0;
                    made = 0;
                }
            }
            error = engine.error;
        }
        catch (const std::exception& why)
        {
            error = why.what();
        }
        const std::scoped_lock hold(shared->lock);
        shared->error = error;
        shared->busy = false;
        shared->quit = true;
        shared->answered.notify_all();
        CoUninitialize();
    }).detach();
}

Script::~Script()
{
    const std::scoped_lock hold(m_shared->lock);
    m_shared->quit = true;
    m_shared->asked.notify_all();
}

void Script::Push(const float* left, const float* right, std::size_t count)
{
    const std::scoped_lock hold(m_shared->lock);
    for (auto [to, from] : { std::pair{ &m_shared->left, left }, std::pair{ &m_shared->right, right } })
    {
        to->insert(to->end(), from, from + count);
        if (to->size() > kMostSound)
            to->erase(to->begin(), to->end() - kMostSound);
    }
}

void Script::Ask(int width, int height, float deltaSeconds)
{
    const std::scoped_lock hold(m_shared->lock);
    m_shared->width = width;
    m_shared->height = height;
    m_shared->owed += deltaSeconds;
    m_shared->due = true;
    m_shared->asked.notify_all();
}

std::deque<Order> Script::Take(bool wait)
{
    std::unique_lock hold(m_shared->lock);
    if (wait)
        m_shared->answered.wait(hold, [&] { return m_shared->quit || (!m_shared->due && !m_shared->busy); });
    return std::exchange(m_shared->ready, {});
}

std::string Script::Error() const
{
    const std::scoped_lock hold(m_shared->lock);
    return m_shared->error;
}
}
