#pragma once

// The small part of the .NET base library that the X-Files visualizers lean on, with the same
// names and the same results, so their code carries over without being reinterpreted.

#include <algorithm>
#include <array>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace XAmp::Visuals
{
using byte = std::uint8_t;
using sbyte = std::int8_t;
using ushort = std::uint16_t;
using uint = std::uint32_t;
using ulong = std::uint64_t;
using string = std::string;

// A C# array: a reference to shared storage, so copies alias the same elements.
template <class T>
class Arr
{
public:
    Arr() = default;
    Arr(std::nullptr_t) {}
    explicit Arr(int n) : m_data(new T[static_cast<std::size_t>(n)]()), m_length(n) {}
    Arr(std::initializer_list<T> values) : Arr(static_cast<int>(values.size()))
    {
        std::copy(values.begin(), values.end(), m_data.get());
    }

    T& operator[](int i) const { return m_data.get()[i]; }
    [[nodiscard]] int GetLength() const noexcept { return m_length; }
    __declspec(property(get = GetLength)) int Length;
    [[nodiscard]] T* Data() const noexcept { return m_data.get(); }
    [[nodiscard]] T* begin() const noexcept { return m_data.get(); }
    [[nodiscard]] T* end() const noexcept { return m_data.get() + m_length; }
    friend bool operator==(const Arr& a, std::nullptr_t) noexcept { return !a.m_data; }

private:
    std::shared_ptr<T[]> m_data;
    int m_length = 0;
};

// Rectangular arrays (`float[,]` and `float[,,]`), indexed as a(i, j).
template <class T>
class Grid
{
public:
    Grid() = default;
    Grid(std::nullptr_t) {}
    explicit Grid(int a, int b, int c = 1) : m_data(a * b * c), m_b(b), m_c(c) {}
    Grid(std::initializer_list<std::initializer_list<T>> rows)
        : Grid(static_cast<int>(rows.size()), static_cast<int>(rows.begin()->size()))
    {
        int i = 0;
        for (const auto& row : rows)
            for (const T& v : row)
                m_data[i++] = v;
    }
    T& operator()(int i, int j, int k = 0) const { return m_data[(i * m_b + j) * m_c + k]; }
    friend bool operator==(const Grid& a, std::nullptr_t) noexcept { return a.m_data == nullptr; }

private:
    Arr<T> m_data;
    int m_b = 0;
    int m_c = 0;
};

template <class T>
Arr<T> MakeArray(std::initializer_list<T> values)
{
    return Arr<T>(values);
}

template <class T>
class List
{
public:
    List() : m_items(std::make_shared<std::vector<T>>()) {}
    explicit List(int capacity) : List() { m_items->reserve(static_cast<std::size_t>(capacity)); }

    void Add(T value) const { m_items->push_back(std::move(value)); }
    void Clear() const { m_items->clear(); }
    T& operator[](int i) const { return (*m_items)[static_cast<std::size_t>(i)]; }
    [[nodiscard]] int GetCount() const noexcept { return static_cast<int>(m_items->size()); }
    __declspec(property(get = GetCount)) int Count;
    [[nodiscard]] Arr<T> ToArray() const
    {
        Arr<T> out(GetCount());
        std::copy(m_items->begin(), m_items->end(), out.begin());
        return out;
    }
    template <class Compare>
    void Sort(Compare compare) const
    {
        std::stable_sort(m_items->begin(), m_items->end(), [&](const T& a, const T& b) { return compare(a, b) < 0; });
    }
    [[nodiscard]] auto begin() const { return m_items->begin(); }
    [[nodiscard]] auto end() const { return m_items->end(); }

private:
    std::shared_ptr<std::vector<T>> m_items;
};

template <class T>
int CompareTo(const T& a, const T& b) noexcept
{
    return a < b ? -1 : (b < a ? 1 : 0);
}

namespace Array
{
template <class T>
void Clear(const Arr<T>& a, int from, int count)
{
    std::fill_n(a.Data() + from, count, T{});
}
template <class T>
void Copy(const Arr<T>& from, const Arr<T>& to, int count)
{
    std::copy_n(from.Data(), count, to.Data());
}
template <class T>
void Copy(const Arr<T>& from, int fromAt, const Arr<T>& to, int toAt, int count)
{
    std::copy_n(from.Data() + fromAt, count, to.Data() + toAt);
}
template <class T, class Compare>
void Sort(const Arr<T>& a, Compare compare)
{
    std::stable_sort(a.begin(), a.end(), [&](const T& x, const T& y) { return compare(x, y) < 0; });
}
// Keys and items sorted together, as Array.Sort(keys, items, index, length).
template <class K, class V>
void Sort(const Arr<K>& keys, const Arr<V>& items, int from, int count)
{
    std::vector<std::pair<K, V>> both(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i)
        both[static_cast<std::size_t>(i)] = { keys[from + i], items[from + i] };
    std::sort(both.begin(), both.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (int i = 0; i < count; ++i)
    {
        keys[from + i] = both[static_cast<std::size_t>(i)].first;
        items[from + i] = both[static_cast<std::size_t>(i)].second;
    }
}
}

namespace Math
{
inline constexpr double PI = 3.14159265358979323846;
template <class A, class B>
constexpr auto Min(A a, B b) { using C = std::common_type_t<A, B>; return C(b) < C(a) ? C(b) : C(a); }
template <class A, class B>
constexpr auto Max(A a, B b) { using C = std::common_type_t<A, B>; return C(a) < C(b) ? C(b) : C(a); }
template <class V, class L, class H>
constexpr auto Clamp(V v, L lo, H hi)
{
    using C = std::common_type_t<V, L, H>;
    return C(v) < C(lo) ? C(lo) : (C(hi) < C(v) ? C(hi) : C(v));
}
template <class T>
constexpr T Abs(T v) { return v < T(0) ? static_cast<T>(-v) : v; }
inline double Sin(double v) { return std::sin(v); }
inline double Cos(double v) { return std::cos(v); }
inline double Tan(double v) { return std::tan(v); }
inline double Atan2(double a, double b) { return std::atan2(a, b); }
inline double Sqrt(double v) { return std::sqrt(v); }
inline double Pow(double a, double b) { return std::pow(a, b); }
inline double Exp(double v) { return std::exp(v); }
inline double Log10(double v) { return std::log10(v); }
inline double Floor(double v) { return std::floor(v); }
inline double Ceiling(double v) { return std::ceil(v); }
inline double Round(double v) { return std::nearbyint(v); }
template <class T>
constexpr int Sign(T v) { return v > T(0) ? 1 : (v < T(0) ? -1 : 0); }
}

namespace MathF
{
inline constexpr float PI = 3.14159265f;
inline float Abs(float v) { return std::fabs(v); }
inline float Sin(float v) { return std::sin(v); }
inline float Cos(float v) { return std::cos(v); }
inline float Tan(float v) { return std::tan(v); }
inline float Atan2(float a, float b) { return std::atan2(a, b); }
inline float Sqrt(float v) { return std::sqrt(v); }
inline float Pow(float a, float b) { return std::pow(a, b); }
inline float Exp(float v) { return std::exp(v); }
inline float Floor(float v) { return std::floor(v); }
inline float Ceiling(float v) { return std::ceil(v); }
inline float Round(float v) { return std::nearbyint(v); }
inline float Min(float a, float b) { return b < a ? b : a; }
inline float Max(float a, float b) { return a < b ? b : a; }
}

// C#'s `%`, which also works on floating point.
template <class A, class B>
constexpr auto Mod(A a, B b)
{
    if constexpr (std::is_floating_point_v<A> || std::is_floating_point_v<B>)
    {
        using C = std::common_type_t<A, B>;
        return static_cast<C>(std::fmod(static_cast<C>(a), static_cast<C>(b)));
    }
    else
    {
        return a % b;
    }
}

// System.Random's seeded generator, number for number. Copies share one sequence, as in C#.
class Random
{
public:
    Random() : Random(static_cast<int>(reinterpret_cast<std::uintptr_t>(this) >> 4)) {}
    Random(std::nullptr_t) {}
    explicit Random(int seed) : m_state(std::make_shared<State>())
    {
        auto& m_seed = m_state->seed;
        const int magnitude = seed == INT32_MIN ? INT32_MAX : std::abs(seed);
        int mj = 161803398 - magnitude;
        if (mj < 0)
            mj += INT32_MAX;
        m_seed[55] = mj;
        int mk = 1;
        for (int i = 1; i < 55; ++i)
        {
            const int ii = (21 * i) % 55;
            m_seed[static_cast<std::size_t>(ii)] = mk;
            mk = mj - mk;
            if (mk < 0)
                mk += INT32_MAX;
            mj = m_seed[static_cast<std::size_t>(ii)];
        }
        for (int k = 1; k < 5; ++k)
        {
            for (int i = 1; i < 56; ++i)
            {
                const auto a = static_cast<std::uint32_t>(m_seed[static_cast<std::size_t>(i)]);
                const auto b = static_cast<std::uint32_t>(m_seed[static_cast<std::size_t>(1 + (i + 30) % 55)]);
                int v = static_cast<int>(a - b);
                if (v < 0)
                    v += INT32_MAX;
                m_seed[static_cast<std::size_t>(i)] = v;
            }
        }
    }

    double NextDouble() { return Sample() * (1.0 / INT32_MAX); }
    int Next(int max) { return static_cast<int>(NextDouble() * max); }
    int Next(int min, int max) { return static_cast<int>(NextDouble() * (static_cast<double>(max) - min)) + min; }
    int Next() { return Sample(); }
    friend bool operator==(const Random& r, std::nullptr_t) noexcept { return !r.m_state; }

private:
    struct State
    {
        std::array<int, 56> seed{};
        int next = 0;
        int nextp = 21;
    };

    int Sample()
    {
        auto& [m_seed, m_next, m_nextp] = *m_state;
        if (++m_next >= 56)
            m_next = 1;
        if (++m_nextp >= 56)
            m_nextp = 1;
        int v = m_seed[static_cast<std::size_t>(m_next)] - m_seed[static_cast<std::size_t>(m_nextp)];
        if (v == INT32_MAX)
            --v;
        if (v < 0)
            v += INT32_MAX;
        m_seed[static_cast<std::size_t>(m_next)] = v;
        return v;
    }

    std::shared_ptr<State> m_state;
};

// What a C# `finally` holds, done when the block is left.
template <class F>
class Finally
{
public:
    explicit Finally(F f) : m_f(std::move(f)) {}
    ~Finally() { m_f(); }
    Finally(const Finally&) = delete;
    Finally& operator=(const Finally&) = delete;

private:
    F m_f;
};

struct TimeSpan
{
    double TotalSeconds = 0.0;
};
}
