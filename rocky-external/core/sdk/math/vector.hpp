#pragma once

#include <cmath>
#include <cstdint>
#include <immintrin.h>

namespace math {

struct vector2 {
    double x{ 0.0 }, y{ 0.0 };
    bool is_valid() const { return std::isfinite(x) && std::isfinite(y); }
    bool is_zero() const { return x == 0.0 && y == 0.0; }
};

struct vector3 {
    double x{ 0.0 }, y{ 0.0 }, z{ 0.0 };

    vector3() = default;
    vector3(double a, double b, double c) : x(a), y(b), z(c) {}

    vector3 operator+(const vector3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    vector3 operator-(const vector3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    vector3 operator*(double s) const { return { x * s, y * s, z * s }; }
    vector3 operator/(double s) const { return s == 0.0 ? vector3{} : vector3{ x / s, y / s, z / s }; }
    vector3& operator+=(const vector3& o) { x += o.x; y += o.y; z += o.z; return *this; }

    double dot(const vector3& o) const { return x * o.x + y * o.y + z * o.z; }

    vector3 cross(const vector3& o) const {
        return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x };
    }

    double length() const { return std::sqrt(x * x + y * y + z * z); }
    double length_squared() const { return x * x + y * y + z * z; }

    bool is_valid() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
    bool is_zero() const { return x == 0.0 && y == 0.0 && z == 0.0; }

    // RAW UE UNITS (cm). THE ONLY distance function.
    double distance(const vector3& o) const { return (*this - o).length(); }

    // Explicit, greppable metre conversion.
    double distance_metres(const vector3& o) const { return distance(o) / 100.0; }
    static double units_to_metres(double units) { return units / 100.0; }

    vector3 normalize_angles() const {
        vector3 out = *this;
        while (out.x > 180.0) out.x -= 360.0;
        while (out.x < -180.0) out.x += 360.0;
        while (out.y > 180.0) out.y -= 360.0;
        while (out.y < -180.0) out.y += 360.0;
        out.z = 0.0;
        return out;
    }

    vector3 relative(const vector3& o) const {
        return { x - o.x, y - o.y, 0.0 };
    }
};

struct vector4 {
    double x{ 0.0 }, y{ 0.0 }, z{ 0.0 }, w{ 0.0 };
    bool is_valid() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::isfinite(w); }
};

struct alignas(32) smat4_f64 {
    __m256d col0{}, col1{}, col2{}, col3{};

    vector4 transform(const vector3& v) const {
        __m256d vec = _mm256_set1_pd(0.0);
        vec = _mm256_insertf128_pd(vec, _mm_set_pd(v.y, v.x), 0);
        vec = _mm256_insertf128_pd(vec, _mm_set_pd(0.0, v.z), 1);

        __m256d r = _mm256_mul_pd(col0, vec);
        r = _mm256_fmadd_pd(col1, _mm256_permute_pd(vec, 0x5), r);
        r = _mm256_fmadd_pd(col2, _mm256_permute_pd(vec, 0xF), r);
        r = _mm256_add_pd(col3, r);

        double out[4]{};
        _mm256_storeu_pd(out, r);
        return { out[0], out[1], out[2], out[3] };
    }
};

struct alignas(sizeof(double) * 4) matrix4 {
    double m[4][4]{};

    const double* operator[](int row) const { return m[row]; }
    double* operator[](int row) { return m[row]; }

    smat4_f64 to_simd() const {
        smat4_f64 out;
        out.col0 = _mm256_loadu_pd(&m[0][0]);
        out.col1 = _mm256_loadu_pd(&m[1][0]);
        out.col2 = _mm256_loadu_pd(&m[2][0]);
        out.col3 = _mm256_loadu_pd(&m[3][0]);
        return out;
    }
};

struct triangle {
    vector3 verts[3]{};
    const vector3& operator[](int i) const { return verts[i > 2 ? 2 : (i < 0 ? 0 : i)]; }
};

struct ray {
    vector3 origin{}, direction{}, inverted_direction{};
    double distance{ 0.0 };
};

inline double degree_to_radian(double d) { return d * 3.14159265358979323846 / 180.0; }
inline double rad_to_deg(double r) { return r * 180.0 / 3.14159265358979323846; }

}
