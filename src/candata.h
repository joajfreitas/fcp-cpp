#ifndef __CANDATA_H__
#define __CANDATA_H__

#include <array>
#include <cassert>
#include <cstddef>
#include <stdexcept>
#include <stdint.h>

class CanData {
public:
    CanData() = default;

    CanData(uint32_t sid, uint8_t dlc, std::array<uint8_t, 8> data, bool extended_frame)
    : sid(sid & 0x1FFFFFFF)
    , extended_frame(extended_frame)
    , dlc(dlc)
    , data(data)
    {
        assert(dlc <= 8);
        assert(extended_frame || this->sid <= 0x7FF);
    }

    CanData(uint32_t sid, uint8_t dlc, uint64_t word, bool extended_frame)
    : sid(sid & 0x1FFFFFFF)
    , extended_frame(extended_frame)
    , dlc(dlc)
    , data(set_data(word))
    {
        assert(dlc <= 8);
        assert(extended_frame || this->sid <= 0x7FF);
    }

    CanData(uint32_t sid, uint8_t dlc, std::array<uint8_t, 8> data)
        : CanData(sid, dlc, data, is_extended_frame(sid))
    {
    }

    CanData(uint32_t sid, uint8_t dlc, uint64_t word)
        : CanData(sid, dlc, word, is_extended_frame(sid))
    {
    }

    /**return sid;
     * @brief Get the SID of the CanData object.
     *
     * @return uint32_t
     * @details The SID is a unique identifier for the message.
     */
    uint32_t get_sid() const { return sid; }

    /**
     * @brief Check if the frame is an extended frame id
     *
     * @return Boolean
     * @details The extended frame id is used for messages that are larger than
     * the standard frame id. The standard frame id is 11 bits, while the extended
     * frame id is 29 bits.
     */
    bool is_extended_frame() const { return extended_frame; }

    /**
     * @brief Get the data array of the CanData object.
     *
     * @return std::array<uint8_t, 8>
     * @details No more than 8 data elements are allowed in the array.
     */
    const std::array<uint8_t, 8>& get_data() const { return data; }

    /**
     * @brief Get the data at a specific index of the CanData object.
     *
     * @param index The index of the data to get.
     *
     * @return uint8_t
     * @throws std::out_of_range if the index is out of range.
     */
    uint8_t get_data(uint8_t index) const { return data.at(index); }

    /**
     * @brief Get the data length code (DLC) of the CanData object.
     *
     * @return uint8_t
     * @details The DLC is the number of data bytes in the message.
     * @details The DLC value are between 0-8
     */
    uint8_t get_dlc() const { return dlc; }

    uint64_t get_word() const
    {
        uint64_t w = 0;
        for (size_t i = 0; i < 8 && i < dlc; ++i)
            w |= (uint64_t)data[i] << (8 * i);
        return w;
    }

private:
    uint32_t sid = 0;
    bool extended_frame = false;
    uint8_t dlc = 8;
    std::array<uint8_t, 8> data = { 0, 0, 0, 0, 0, 0, 0, 0 };

    static std::array<uint8_t, 8> set_data(const uint64_t word) {
        std::array<uint8_t, 8> data = {
            static_cast<uint8_t>((word >> 0) & 0xFF),
            static_cast<uint8_t>((word >> 8) & 0xFF),
            static_cast<uint8_t>((word >> 16) & 0xFF),
            static_cast<uint8_t>((word >> 24) & 0xFF),
            static_cast<uint8_t>((word >> 32) & 0xFF),
            static_cast<uint8_t>((word >> 40) & 0xFF),
            static_cast<uint8_t>((word >> 48) & 0xFF),
            static_cast<uint8_t>((word >> 56) & 0xFF)
        };

        return data;
    }

    static constexpr bool is_extended_frame(uint32_t sid)
    {
        return sid & 0x80000000;
    }
};

#endif
