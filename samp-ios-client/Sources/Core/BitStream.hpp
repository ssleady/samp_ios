#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>

namespace samp {

/// Minimal RakNet-compatible BitStream for reading and writing SA-MP packets and RPCs.
class BitStream {
public:
    BitStream() = default;

    BitStream(const uint8_t* data, size_t byteLength) {
        if (data && byteLength > 0) {
            buffer_.assign(data, data + byteLength);
            writeBitOffset_ = byteLength * 8;
        }
    }

    void reset() {
        buffer_.clear();
        writeBitOffset_ = 0;
        readBitOffset_ = 0;
    }

    void resetReadPointer() {
        readBitOffset_ = 0;
    }

    const uint8_t* data() const { return buffer_.data(); }
    size_t byteLength() const { return (writeBitOffset_ + 7) / 8; }
    size_t bitLength() const { return writeBitOffset_; }
    size_t unreadBits() const {
        return readBitOffset_ < writeBitOffset_ ? (writeBitOffset_ - readBitOffset_) : 0;
    }

    void writeBits(const uint8_t* input, size_t numBits) {
        if (!input || numBits == 0) return;
        ensureBits(numBits);

        size_t inputBit = 0;
        while (inputBit < numBits) {
            size_t dstByte = writeBitOffset_ >> 3;
            size_t dstBit = writeBitOffset_ & 7;
            size_t srcByte = inputBit >> 3;
            size_t srcBit = inputBit & 7;

            uint8_t bit = (input[srcByte] >> (7 - srcBit)) & 1;
            if (bit) {
                buffer_[dstByte] |= static_cast<uint8_t>(1 << (7 - dstBit));
            } else {
                buffer_[dstByte] &= static_cast<uint8_t>(~(1 << (7 - dstBit)));
            }
            ++writeBitOffset_;
            ++inputBit;
        }
    }

    void writeBytes(const void* data, size_t numBytes) {
        if (!data || numBytes == 0) return;
        if ((writeBitOffset_ & 7) == 0) {
            const auto* bytes = static_cast<const uint8_t*>(data);
            buffer_.insert(buffer_.end(), bytes, bytes + numBytes);
            writeBitOffset_ += numBytes * 8;
        } else {
            writeBits(static_cast<const uint8_t*>(data), numBytes * 8);
        }
    }

    void writeBit(bool value) {
        uint8_t b = value ? 0x80 : 0x00;
        writeBits(&b, 1);
    }

    template <typename T>
    void write(const T& value) {
        writeBytes(&value, sizeof(T));
    }

    void writeString8(const std::string& str) {
        uint8_t len = static_cast<uint8_t>(std::min<size_t>(str.size(), 255));
        write(len);
        if (len > 0) writeBytes(str.data(), len);
    }

    void writeString16(const std::string& str) {
        uint16_t len = static_cast<uint16_t>(std::min<size_t>(str.size(), 65535));
        write(len);
        if (len > 0) writeBytes(str.data(), len);
    }

    void writeString32(const std::string& str) {
        uint32_t len = static_cast<uint32_t>(str.size());
        write(len);
        if (len > 0) writeBytes(str.data(), len);
    }

    bool readBits(uint8_t* output, size_t numBits) {
        if (unreadBits() < numBits) return false;
        std::memset(output, 0, (numBits + 7) / 8);

        for (size_t i = 0; i < numBits; ++i) {
            size_t srcByte = readBitOffset_ >> 3;
            size_t srcBit = readBitOffset_ & 7;
            size_t dstByte = i >> 3;
            size_t dstBit = i & 7;

            uint8_t bit = (buffer_[srcByte] >> (7 - srcBit)) & 1;
            if (bit) {
                output[dstByte] |= static_cast<uint8_t>(1 << (7 - dstBit));
            }
            ++readBitOffset_;
        }
        return true;
    }

    bool readBytes(void* output, size_t numBytes) {
        if (unreadBits() < numBytes * 8) return false;
        if ((readBitOffset_ & 7) == 0) {
            std::memcpy(output, buffer_.data() + (readBitOffset_ >> 3), numBytes);
            readBitOffset_ += numBytes * 8;
            return true;
        }
        return readBits(static_cast<uint8_t*>(output), numBytes * 8);
    }

    bool readBit(bool& value) {
        uint8_t b = 0;
        if (!readBits(&b, 1)) return false;
        value = (b & 0x80) != 0;
        return true;
    }

    template <typename T>
    bool read(T& value) {
        return readBytes(&value, sizeof(T));
    }

    bool readString8(std::string& out) {
        uint8_t len = 0;
        if (!read(len)) return false;
        out.resize(len);
        if (len == 0) return true;
        return readBytes(&out[0], len);
    }

    bool readString32(std::string& out) {
        uint32_t len = 0;
        if (!read(len)) return false;
        if (len > 65536) return false;
        out.resize(len);
        if (len == 0) return true;
        return readBytes(&out[0], len);
    }

    void ignoreBits(size_t numBits) {
        readBitOffset_ = std::min(writeBitOffset_, readBitOffset_ + numBits);
    }

private:
    void ensureBits(size_t extraBits) {
        size_t requiredBytes = (writeBitOffset_ + extraBits + 7) / 8;
        if (requiredBytes > buffer_.size()) {
            buffer_.resize(requiredBytes, 0);
        }
    }

    std::vector<uint8_t> buffer_;
    size_t writeBitOffset_ = 0;
    size_t readBitOffset_ = 0;
};

} // namespace samp
