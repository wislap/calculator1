#pragma once

#include <array>
#include <cstddef>
#include <cstring>
#include <string_view>

template <std::size_t N>
class FixedString {
    static_assert(N > 0);

public:
    constexpr FixedString() = default;

    explicit FixedString(std::string_view value)
    {
        assign(value);
    }

    void clear()
    {
        data_[0] = '\0';
        size_ = 0;
    }

    void assign(std::string_view value)
    {
        const std::size_t len = value.size() < capacity() ? value.size() : capacity();
        std::memcpy(data_.data(), value.data(), len);
        data_[len] = '\0';
        size_ = len;
    }

    bool append(std::string_view value)
    {
        const std::size_t room = capacity() - size_;
        const std::size_t len = value.size() < room ? value.size() : room;
        std::memcpy(data_.data() + size_, value.data(), len);
        size_ += len;
        data_[size_] = '\0';
        return len == value.size();
    }

    [[nodiscard]] constexpr std::size_t capacity() const
    {
        return N - 1;
    }

    [[nodiscard]] std::size_t size() const
    {
        return size_;
    }

    [[nodiscard]] bool empty() const
    {
        return size_ == 0;
    }

    [[nodiscard]] const char *c_str() const
    {
        return data_.data();
    }

    [[nodiscard]] std::string_view view() const
    {
        return {data_.data(), size_};
    }

    [[nodiscard]] bool equals(std::string_view value) const
    {
        return view() == value;
    }

private:
    std::array<char, N> data_ {};
    std::size_t size_ = 0;
};
