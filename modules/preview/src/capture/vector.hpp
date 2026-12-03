#pragma once
#include <array>
#include <cmath>
namespace qcodex::preview {
    struct Vector3 {
        std::array<float, 3> values{};
        Vector3() = default;
        Vector3(float x, float y, float z) : values{x, y, z} {}
        Vector3(std::array<float, 3> v) : values(v) {}
        float x() const {
            return values[0];
        }
        float y() const {
            return values[1];
        }
        float z() const {
            return values[2];
        }
        float &operator[](std::size_t n) {
            return values[n];
        }
        float operator[](std::size_t n) const {
            return values[n];
        }
        float length() const {
            return std::sqrt(x() * x() + y() * y() + z() * z());
        }
        Vector3 normalized() const {
            return *this * (1 / length());
        }
        Vector3 operator+(Vector3 b) const {
            return {x() + b.x(), y() + b.y(), z() + b.z()};
        }
        Vector3 operator-(Vector3 b) const {
            return {x() - b.x(), y() - b.y(), z() - b.z()};
        }
        Vector3 operator-() const {
            return {-x(), -y(), -z()};
        }
        Vector3 operator*(float s) const {
            return {x() * s, y() * s, z() * s};
        }
        static Vector3 crossProduct(Vector3 a, Vector3 b) {
            return {a.y() * b.z() - a.z() * b.y(), a.z() * b.x() - a.x() * b.z(), a.x() * b.y() - a.y() * b.x()};
        }
    };
}
