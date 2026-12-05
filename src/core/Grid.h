#pragma once
#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

#ifndef MORPHOGEN_BOUNDS_CHECKS
#define MORPHOGEN_BOUNDS_CHECKS 0
#endif

namespace morphogen {

template <class T> class Grid2D
{
    static_assert(
        !std::is_same<T, bool>::value,
        "Grid2D<bool> is not supported: std::vector<bool> is not contiguous, use std::uint8_t");

  public:
    Grid2D(int nx, int ny, T initial = T{})
        : nx_(nx), ny_(ny), values_(checkedSize(nx, ny), initial)
    {}

    int nx() const
    {
        return nx_;
    }

    int ny() const
    {
        return ny_;
    }

    std::size_t size() const
    {
        return values_.size();
    }

    std::size_t index(int i, int j) const
    {
        return static_cast<std::size_t>(i) +
               static_cast<std::size_t>(nx_) * static_cast<std::size_t>(j);
    }

    void coords(std::size_t n, int& i, int& j) const
    {
        const std::size_t nx = static_cast<std::size_t>(nx_);
        i = static_cast<int>(n % nx);
        j = static_cast<int>(n / nx);
    }

    T& at(int i, int j)
    {
        checkBounds(i, j);
        return values_[index(i, j)];
    }

    const T& at(int i, int j) const
    {
        checkBounds(i, j);
        return values_[index(i, j)];
    }

    void fill(T value)
    {
        std::fill(values_.begin(), values_.end(), value);
    }

    T minValue() const
    {
        return *std::min_element(values_.begin(), values_.end());
    }

    T maxValue() const
    {
        return *std::max_element(values_.begin(), values_.end());
    }

    T* data()
    {
        return values_.data();
    }

    const T* data() const
    {
        return values_.data();
    }

  private:
    static std::size_t checkedSize(int nx, int ny)
    {
        if (nx < 1 || ny < 1) {
            throw std::invalid_argument("Grid2D size must be at least 1 x 1, got " +
                                        std::to_string(nx) + " x " + std::to_string(ny));
        }
        return static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny);
    }

    void checkBounds([[maybe_unused]] int i, [[maybe_unused]] int j) const
    {
#if MORPHOGEN_BOUNDS_CHECKS
        if (i < 0 || i >= nx_ || j < 0 || j >= ny_) {
            throw std::out_of_range("Grid2D::at(" + std::to_string(i) + ", " + std::to_string(j) +
                                    ") is outside a " + std::to_string(nx_) + " x " +
                                    std::to_string(ny_) + " grid");
        }
#endif
    }

    int nx_;
    int ny_;
    std::vector<T> values_;
};

template <class T> class Grid3D
{
    static_assert(
        !std::is_same<T, bool>::value,
        "Grid3D<bool> is not supported: std::vector<bool> is not contiguous, use std::uint8_t");

  public:
    Grid3D(int nx, int ny, int nz, T initial = T{})
        : nx_(nx), ny_(ny), nz_(nz), values_(checkedSize(nx, ny, nz), initial)
    {}

    int nx() const
    {
        return nx_;
    }

    int ny() const
    {
        return ny_;
    }

    int nz() const
    {
        return nz_;
    }

    std::size_t size() const
    {
        return values_.size();
    }

    std::size_t index(int i, int j, int k) const
    {
        return static_cast<std::size_t>(i) +
               static_cast<std::size_t>(nx_) *
                   (static_cast<std::size_t>(j) +
                    static_cast<std::size_t>(ny_) * static_cast<std::size_t>(k));
    }

    void coords(std::size_t n, int& i, int& j, int& k) const
    {
        const std::size_t nx = static_cast<std::size_t>(nx_);
        const std::size_t ny = static_cast<std::size_t>(ny_);
        i = static_cast<int>(n % nx);
        j = static_cast<int>((n / nx) % ny);
        k = static_cast<int>(n / (nx * ny));
    }

    T& at(int i, int j, int k)
    {
        checkBounds(i, j, k);
        return values_[index(i, j, k)];
    }

    const T& at(int i, int j, int k) const
    {
        checkBounds(i, j, k);
        return values_[index(i, j, k)];
    }

    void fill(T value)
    {
        std::fill(values_.begin(), values_.end(), value);
    }

    T minValue() const
    {
        return *std::min_element(values_.begin(), values_.end());
    }

    T maxValue() const
    {
        return *std::max_element(values_.begin(), values_.end());
    }

    T* data()
    {
        return values_.data();
    }

    const T* data() const
    {
        return values_.data();
    }

  private:
    static std::size_t checkedSize(int nx, int ny, int nz)
    {
        if (nx < 1 || ny < 1 || nz < 1) {
            throw std::invalid_argument("Grid3D size must be at least 1 x 1 x 1, got " +
                                        std::to_string(nx) + " x " + std::to_string(ny) + " x " +
                                        std::to_string(nz));
        }
        return static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny) *
               static_cast<std::size_t>(nz);
    }

    void checkBounds([[maybe_unused]] int i, [[maybe_unused]] int j, [[maybe_unused]] int k) const
    {
#if MORPHOGEN_BOUNDS_CHECKS
        if (i < 0 || i >= nx_ || j < 0 || j >= ny_ || k < 0 || k >= nz_) {
            throw std::out_of_range("Grid3D::at(" + std::to_string(i) + ", " + std::to_string(j) +
                                    ", " + std::to_string(k) + ") is outside a " +
                                    std::to_string(nx_) + " x " + std::to_string(ny_) + " x " +
                                    std::to_string(nz_) + " grid");
        }
#endif
    }

    int nx_;
    int ny_;
    int nz_;
    std::vector<T> values_;
};

template <class T> Grid2D<T> sliceZ(const Grid3D<T>& grid, int k)
{
    if (k < 0 || k >= grid.nz()) {
        throw std::out_of_range("sliceZ: k = " + std::to_string(k) +
                                " is outside a grid with nz = " + std::to_string(grid.nz()));
    }
    Grid2D<T> slice(grid.nx(), grid.ny());
    const T* layer = grid.data() + grid.index(0, 0, k);
    std::copy(layer, layer + slice.size(), slice.data());
    return slice;
}

}
