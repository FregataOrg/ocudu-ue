// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/bounded_bitset.h"
#include "ocudu/adt/span.h"
#include "ocudu/ocuduvec/copy.h"

namespace ocudu {

namespace detail {

class bit_buffer_base
{
protected:
  /// Internal storage word.
  using word_t = uint8_t;

  /// Number of bits in one word.
  static constexpr unsigned bits_per_word = sizeof(word_t) * 8;

  /// Calculates the number of words required for a given number of bits.
  static constexpr unsigned calculate_nof_words(unsigned nof_bits)
  {
    return (nof_bits + (bits_per_word - 1)) / bits_per_word;
  }

  /// Determines the number of words that are currently used.
  unsigned nof_words() const { return calculate_nof_words(size()); }

  /// Determines the number of words that are fully occupied by bits.
  unsigned nof_full_words() const { return size() / bits_per_word; }

  /// Current size in bits.
  size_t current_size;

public:
  /// Constructor specifying the size of buffer.
  bit_buffer_base(size_t current_size_ = 0) : current_size(current_size_) {}

  /// Gets the current bit buffer size.
  size_t size() const { return current_size; }

  /// Determines whether the bit buffer is empty.
  bool is_empty() const { return current_size == 0; }
};

} // namespace detail

/// Describes a reader class that extracts bits packed in a bit buffer.
class bit_buffer_reader : public detail::bit_buffer_base
{
public:
  /// \brief Replaces the internal data container and sets the current size.
  /// \remark The previous data container will still contain the data present before calling this method.
  void set_buffer(span<const word_t> new_buffer, unsigned new_size)
  {
    buffer       = new_buffer;
    current_size = new_size;
  }

  /// Creates a bit buffer reader from a buffer and a size.
  bit_buffer_reader(span<const word_t> buffer_, size_t current_size_ = 0) :
    detail::bit_buffer_base(current_size_), buffer(buffer_)
  {
    ocudu_assert(nof_words() <= buffer.size(),
                 "The current size (i.e., {}) requires {} words which exceeds the maximum number of words (i.e., {}).",
                 current_size,
                 nof_words(),
                 buffer.size());
  }

  /// Creates a bit buffer reader from a view of bytes.
  static bit_buffer_reader from_bytes(span<const word_t> bytes) { return {bytes, bytes.size() * bits_per_word}; }

  /// \brief Extracts a consecutive \c count number of bits starting at \c startpos.
  ///
  /// Extracts \c count bits starting at \c startpos position and stores them at the \c count least significant bits.
  ///
  /// \tparam Integer Integer type of the bits to insert.
  /// \param[in] startpos Starting bit position.
  /// \param[in] count    Number of bits to insert.
  /// \return The corresponding bits occupying the \c count least significant bits.
  ///  \remark An assertion is triggered if the number of bits is larger than the number of bits per word.
  ///  \remark An assertion is triggered if range of bits exceed the maximum size of the buffer.
  template <typename Integer = uint8_t>
  Integer extract(unsigned startpos, unsigned count) const
  {
    ocudu_assert(count <= bits_per_word,
                 "The number of bits to insert (i.e., {}) exceeds the number of bits per word (i.e., {}).",
                 count,
                 static_cast<unsigned>(bits_per_word));
    ocudu_assert(startpos + count <= size(),
                 "The bit range starting at {} for {} bits exceed the buffer size (i.e., {}).",
                 startpos,
                 count,
                 size());
    unsigned start_word = startpos / bits_per_word;
    unsigned start_mod  = startpos % bits_per_word;

    // If the operation does not cross boundaries between words.
    if (start_mod == 0) {
      return buffer[start_word] >> (bits_per_word - count);
    }

    // If the insertion only affects to one word.
    if (start_mod + count <= bits_per_word) {
      return (buffer[start_word] >> (bits_per_word - start_mod - count)) & mask_lsb_ones<Integer>(count);
    }

    // Concatenates two bytes in a 32-bit register and then extracts a word with the requested number of bits.
    using extended_word_t = uint32_t;
    extended_word_t word  = static_cast<extended_word_t>(buffer[start_word]) << bits_per_word;
    word |= static_cast<extended_word_t>(buffer[start_word + 1]);
    word = word >> (2 * bits_per_word - start_mod - count);
    word &= mask_lsb_ones<extended_word_t>(count);

    return static_cast<Integer>(word);
  }

  /// \brief Gets an entire byte.
  /// \remark The byte index must not point to a word that is not fully occupied by bits.
  const uint8_t get_byte(unsigned i_byte) const
  {
    ocudu_assert(i_byte < nof_full_words(),
                 "The byte index {} exceeds the number of full words (i.e., {}).",
                 i_byte,
                 nof_full_words());
    return buffer[i_byte];
  }

private:
  /// Data storage.
  span<const word_t> buffer;
};

/// Describes a bit buffer that contains packed bits.
class bit_buffer : public detail::bit_buffer_base
{
protected:
  // using word_t = detail::word_t;

  /// \brief Replaces the internal data container and sets the current size.
  /// \remark The previous data container will still contain the data present before calling this method.
  void set_buffer(span<word_t> new_buffer, unsigned new_size)
  {
    buffer       = new_buffer;
    current_size = new_size;
  }

  /// Default constructor - it creates a bit buffer with an invalid data storage.
  bit_buffer() : buffer({}) {}

  /// Creates a bit buffer from a buffer and a size.
  bit_buffer(span<word_t> buffer_, unsigned current_size_ = 0) : detail::bit_buffer_base(current_size_), buffer(buffer_)
  {
  }

public:
  /// Returns the maximum number of bits that can be stored in this buffer view.
  unsigned capacity() const { return static_cast<unsigned>(buffer.size() * bits_per_word); }

  /// Resizes the logical bit length within the current buffer capacity.
  void resize(unsigned new_size)
  {
    ocudu_assert(
        new_size <= capacity(), "The new size (i.e., {}) exceeds the memory size (i.e., {}).", new_size, capacity());
    current_size = new_size;
  }

  /// Creates a bit buffer from a view of bytes.
  static bit_buffer from_bytes(span<word_t> bytes) { return {bytes, unsigned(bytes.size()) * bits_per_word}; }

  /// Returns a reader object for this bit buffer.
  bit_buffer_reader get_reader() const { return {buffer, current_size}; }

  /// Fill with zeros.
  void zero() { std::fill_n(buffer.begin(), nof_words(), 0); }

  /// Zeroes the first \c nof_bits and resets the current size to zero.
  void zero(unsigned nof_bits)
  {
    ocudu_assert(
        nof_bits <= capacity(), "The zero range (i.e., {}) exceeds the memory size (i.e., {}).", nof_bits, capacity());
    std::fill_n(buffer.begin(), calculate_nof_words(nof_bits), 0);
    current_size = 0;
  }

  /// Returns a raw pointer to the underlying bytes.
  word_t* data() { return buffer.data(); }

  /// Returns a const raw pointer to the underlying bytes.
  const word_t* data() const { return buffer.data(); }

  /// Fill with ones.
  void one()
  {
    unsigned nof_full = nof_full_words();
    word_t   val      = (1U << bits_per_word) - 1;
    std::fill_n(buffer.begin(), nof_full, val);

    unsigned tail_bits = size() - nof_full * bits_per_word;
    if (tail_bits == 0) {
      return;
    }
    val              = (1U << tail_bits) - 1;
    buffer[nof_full] = val << (bits_per_word - tail_bits);
  }

  /// \brief Inserts the \c count least significant bits from \c value_ starting at \c startpos.
  /// \tparam Integer Integer type of the bits to insert.
  /// \param[in] value_   Consecutive bits to insert.
  /// \param[in] startpos Starting bit position.
  /// \param[in] count    Number of bits to insert.
  ///  \remark An assertion is triggered if the number of bits is larger than the number of bits per word.
  ///  \remark An assertion is triggered if \c value_ exceeds the number of bits to insert.
  ///  \remark An assertion is triggered if range of bits exceed the maximum size of the buffer.
  template <typename Integer>
  void insert(Integer value_, unsigned startpos, unsigned count)
  {
    ocudu_assert(count <= bits_per_word,
                 "The number of bits to insert (i.e., {}) exceeds the number of bits per word (i.e., {}).",
                 count,
                 static_cast<unsigned>(bits_per_word));
    ocudu_assert(value_ < (1U << count),
                 "The value (i.e., {}) number of bits exceeds the number of bits to insert (i.e., {}).",
                 value_,
                 count);
    ocudu_assert(startpos + count <= size(),
                 "The bit range starting at {} for {} bits exceed the buffer size (i.e., {}).",
                 startpos,
                 count,
                 size());
    unsigned start_word = startpos / bits_per_word;
    unsigned start_mod  = startpos % bits_per_word;
    word_t   value      = static_cast<word_t>(value_);

    ocudu_assert(
        value_ <= mask_lsb_ones<word_t>(count),
        "The value (i.e., {}) number of bits exceeds the number of bits that can be fitted inside a word (i.e., {}).",
        value,
        mask_lsb_ones<word_t>(count));

    // If the start bit is aligned with the beginning of the word.
    if (start_mod == 0) {
      buffer[start_word] = (buffer[start_word] & mask_msb_zeros<word_t>(count)) | (value << (bits_per_word - count));
      return;
    }

    // If the insertion only affects to one word.
    if (start_mod + count <= bits_per_word) {
      // Extract word.
      word_t word = buffer[start_word];
      // Mask bits that are used.
      word &= static_cast<word_t>(mask_msb_ones<word_t>(start_mod) |
                                  mask_lsb_ones<word_t>(bits_per_word - start_mod - count));
      // Insert bits.
      word |= value << (bits_per_word - start_mod - count);
      // Insert word.
      buffer[start_word] = word;
      return;
    }

    buffer[start_word] =
        (buffer[start_word] & mask_msb_ones<word_t>(start_mod)) | (value >> (start_mod + count - bits_per_word));
    buffer[start_word + 1] = (buffer[start_word + 1] & mask_msb_zeros<word_t>(start_mod + count - bits_per_word)) |
                             (value << (2 * bits_per_word - start_mod - count));
  }

  /// \brief Extracts a consecutive \c count number of bits starting at \c startpos.
  ///
  /// Extracts \c count bits starting at \c startpos position and stores them at the \c count least significant bits.
  ///
  /// \tparam Integer Integer type of the bits to insert.
  /// \param[in] startpos Starting bit position.
  /// \param[in] count    Number of bits to insert.
  /// \return The corresponding bits occupying the \c count least significant bits.
  ///  \remark An assertion is triggered if the number of bits is larger than the number of bits per word.
  ///  \remark An assertion is triggered if range of bits exceed the maximum size of the buffer.
  template <typename Integer = uint8_t>
  Integer extract(unsigned startpos, unsigned count) const
  {
    return get_reader().extract(startpos, count);
  }

  /// \brief Gets an entire byte.
  /// \remark The byte index must not point to a word that is not fully occupied by bits.
  const uint8_t get_byte(unsigned i_byte) const { return get_reader().get_byte(i_byte); }

  /// Appends \c nof_bits from \c src (MSB-first indexing), starting at \c src_bit_off.
  void append_bits(const word_t* src, unsigned nof_bits, unsigned src_bit_off = 0)
  {
    if (nof_bits == 0) {
      return;
    }

    if (is_byte_aligned(current_size) && is_byte_aligned(src_bit_off) && is_byte_aligned(nof_bits)) {
      append_bits_aligned(src, nof_bits, src_bit_off);
      return;
    }

    const unsigned new_size = checked_append_new_size(nof_bits);

    const auto src_reader =
        bit_buffer_reader::from_bytes(span<const word_t>(src, calculate_nof_words(src_bit_off + nof_bits)));

    unsigned remaining_bits = nof_bits;
    unsigned dst_bit        = static_cast<unsigned>(current_size);
    unsigned src_bit        = src_bit_off;

    current_size = new_size;

    auto append_chunk = [&](unsigned chunk_bits) {
      insert(src_reader.extract<uint8_t>(src_bit, chunk_bits), dst_bit, chunk_bits);
      dst_bit += chunk_bits;
      src_bit += chunk_bits;
      remaining_bits -= chunk_bits;
    };

    if (same_byte_offset(dst_bit, src_bit)) {
      const unsigned dst_mod     = dst_bit % bits_per_word;
      const unsigned prefix_bits = (dst_mod == 0U) ? 0U : std::min(remaining_bits, bits_per_word - dst_mod);
      if (prefix_bits != 0U) {
        append_chunk(prefix_bits);
      }

      const unsigned middle_bytes = remaining_bits / bits_per_word;
      if (middle_bytes != 0U) {
        ocuduvec::copy(span<word_t>(data() + dst_bit / bits_per_word, middle_bytes),
                       span<const word_t>(src + src_bit / bits_per_word, middle_bytes));
        const unsigned copied_bits = middle_bytes * bits_per_word;
        dst_bit += copied_bits;
        src_bit += copied_bits;
        remaining_bits -= copied_bits;
      }
    }

    while (remaining_bits != 0U) {
      const unsigned dst_mod    = dst_bit % bits_per_word;
      const unsigned chunk_bits = std::min(remaining_bits, bits_per_word - dst_mod);
      append_chunk(chunk_bits);
    }
  }

  /// Fast-path append for byte-aligned source offset and bit count.
  void append_bits_aligned(const word_t* src, unsigned nof_bits, unsigned src_bit_off = 0)
  {
    ocudu_assert(is_byte_aligned(current_size), "Destination start bit must be byte-aligned");
    ocudu_assert(is_byte_aligned(src_bit_off), "Source start bit must be byte-aligned");
    ocudu_assert(is_byte_aligned(nof_bits), "Number of bits must be byte-aligned");

    const unsigned new_size = checked_append_new_size(nof_bits);

    const word_t* src_begin = src + src_bit_off / bits_per_word;
    const word_t* src_end   = src_begin + nof_bits / bits_per_word;
    const word_t* dst_begin = data() + current_size / bits_per_word;
    const word_t* dst_end   = dst_begin + nof_bits / bits_per_word;
    ocudu_assert((dst_end <= src_begin) || (src_end <= dst_begin),
                 "Source and destination ranges must not overlap for aligned append.");
    ocuduvec::copy(span<word_t>(data() + current_size / bits_per_word, nof_bits / bits_per_word),
                   span<const word_t>(src + src_bit_off / bits_per_word, nof_bits / bits_per_word));
    current_size = new_size;
  }

  /// Appends all bits from \c src.
  void append_bits(const bit_buffer& src) { append_bits(src, static_cast<unsigned>(src.current_size), 0); }

  /// Appends the first \c nof_bits from \c src.
  void append_bits(const bit_buffer& src, unsigned nof_bits) { append_bits(src, nof_bits, 0); }

  /// Appends \c nof_bits from \c src starting at \c src_bit_off.
  void append_bits(const bit_buffer& src, unsigned nof_bits, unsigned src_bit_off)
  {
    ocudu_assert(src_bit_off + nof_bits <= src.current_size,
                 src_range_error_fmt,
                 src_bit_off,
                 src_bit_off + nof_bits,
                 src.current_size);
    append_bits(src.data(), nof_bits, src_bit_off);
  }

  /// Copies \c nof_bits from this buffer starting at \c src_bit_off into \p dst.
  void extract_bits_to(bit_buffer& dst, unsigned src_bit_off, unsigned nof_bits) const
  {
    ocudu_assert(
        src_bit_off + nof_bits <= current_size, src_range_error_fmt, src_bit_off, src_bit_off + nof_bits, current_size);
    dst.zero(nof_bits);
    dst.append_bits(*this, nof_bits, src_bit_off);
  }

  /// \brief Sets an entire byte.
  /// \remark The byte index must not point to a word that is not fully occupied by bits.
  void set_byte(uint8_t byte, unsigned i_byte)
  {
    ocudu_assert(i_byte < nof_full_words(),
                 "The byte index {} exceeds the number of full words (i.e., {}).",
                 i_byte,
                 nof_full_words());
    buffer[i_byte] = byte;
  }

  /// Creates another bit buffer pointing at the first \c count bits.
  bit_buffer first(unsigned count)
  {
    ocudu_assert(size() >= count,
                 "The buffer size (i.e., {}) must be greater than or equal to the number of bits (i.e., {}).",
                 size(),
                 count);
    return bit_buffer(buffer, count);
  }

  /// Creates a read-only bit buffer pointing at the first \c count bits.
  bit_buffer first(unsigned count) const
  {
    ocudu_assert(size() >= count,
                 "The buffer size (i.e., {}) must be greater than or equal to the number of bits (i.e., {}).",
                 size(),
                 count);
    return bit_buffer(buffer, count);
  }

  /// \brief Creates another bit buffer pointing at the last \c count bits.
  /// \remark An assertion is triggered if the bits are not aligned with a bit word boundary.
  bit_buffer last(unsigned count)
  {
    ocudu_assert((size() - count) % bits_per_word == 0, "Only bit word boundaries are supported.");

    unsigned buffer_start = (size() - count) / bits_per_word;
    unsigned buffer_len   = divide_ceil(count, bits_per_word);

    return bit_buffer(buffer.subspan(buffer_start, buffer_len), count);
  }

  /// Creates a read-only bit buffer pointing at the first \c count bits.
  bit_buffer last(unsigned count) const
  {
    ocudu_assert((size() - count) % bits_per_word == 0, "Only bit word boundaries are supported.");

    unsigned buffer_start = (size() - count) / bits_per_word;
    unsigned buffer_len   = divide_ceil(count, bits_per_word);

    return bit_buffer(buffer.subspan(buffer_start, buffer_len), count);
  }

  /// Converts the bit buffer into a binary string.
  template <typename OutputIt>
  OutputIt to_bin_string(OutputIt&& mem_buffer) const
  {
    unsigned byte_remainder = current_size % bits_per_word;
    if (byte_remainder == 0) {
      fmt::format_to(mem_buffer, "{:08B}", buffer.first(nof_words()));
      return mem_buffer;
    }

    if (nof_words() > 1) {
      fmt::format_to(mem_buffer, "{:08B}", buffer.first(nof_words() - 1));
    }

    fmt::format_to(mem_buffer, " {:0{}B}", buffer[nof_words() - 1] >> (bits_per_word - byte_remainder), byte_remainder);
    return mem_buffer;
  }

  /// Converts the bit buffer into a hexadecimal string.
  template <typename OutputIt>
  OutputIt to_hex_string(OutputIt&& mem_buffer) const
  {
    fmt::format_to(mem_buffer, "{:02X}", buffer.first(nof_words()));
    return mem_buffer;
  }

  /// Copy assign operator.
  bit_buffer& operator=(const bit_buffer& other)
  {
    buffer       = other.buffer;
    current_size = other.current_size;
    return *this;
  }

  /// Equal to operator.
  bool operator==(const bit_buffer& other) const
  {
    if (size() != other.size()) {
      return false;
    }

    // Compare full words.
    unsigned nof_complete_words = size() / bits_per_word;
    if (!std::equal(buffer.begin(), buffer.begin() + nof_complete_words, other.buffer.begin())) {
      return false;
    }

    // Check the remaining number of bits to compare.
    unsigned remainder = size() - nof_complete_words * bits_per_word;
    if (remainder == 0) {
      return true;
    }

    // Compare the remaining number of bits.
    return extract(bits_per_word * nof_complete_words, remainder) ==
           other.extract(bits_per_word * nof_complete_words, remainder);
  }

  /// Not equal to operator.
  bool operator!=(const bit_buffer& other) const { return !(*this == other); }

  /// Gets the storage read-write buffer view for advanced usage.
  span<word_t> get_buffer() { return buffer.first(nof_words()); }

  /// Gets the storage read-only buffer view for advanced usage.
  span<const word_t> get_buffer() const { return buffer.first(nof_words()); }

private:
  static bool is_byte_aligned(unsigned nof_bits) { return (nof_bits % bits_per_word) == 0U; }

  static bool same_byte_offset(unsigned lhs, unsigned rhs) { return (lhs % bits_per_word) == (rhs % bits_per_word); }

  unsigned checked_append_new_size(unsigned nof_bits) const
  {
    const unsigned new_size = static_cast<unsigned>(current_size) + nof_bits;
    ocudu_assert(new_size <= capacity(),
                 "Append of {} bits exceeds buffer capacity {} (current size: {}).",
                 nof_bits,
                 capacity(),
                 current_size);
    return new_size;
  }

  static constexpr const char* src_range_error_fmt = "Source range [{}, {}) exceeds source size {}";

  /// Data storage.
  span<word_t> buffer;
};

/// \brief Implements a bit buffer that uses static memory.
/// \tparam SizeInBits Maximum size in bits.
template <unsigned SizeInBits>
class static_bit_buffer : public bit_buffer
{
public:
  /// Default static bit buffer constructor of size zero.
  static_bit_buffer(unsigned nof_bits = 0) : bit_buffer(buffer, nof_bits) {}

  static_bit_buffer(static_bit_buffer& other) = delete;

  static_bit_buffer(static_bit_buffer&& other) : bit_buffer(buffer, other.size()) {}

  /// Resizes the bit buffer.
  void resize(unsigned new_size)
  {
    ocudu_assert(
        new_size <= SizeInBits, "The new size (i.e., {}) exceeds the memory size (i.e., {}).", new_size, SizeInBits);
    set_buffer(buffer, new_size);
  }

private:
  /// Static memory container.
  std::array<bit_buffer::word_t, calculate_nof_words(SizeInBits)> buffer;
};

/// Implements a bit buffer that uses dynamic memory.
class dynamic_bit_buffer : public bit_buffer
{
public:
  /// Creates a dynamic bit buffer that contains \c nof_bits.
  dynamic_bit_buffer(unsigned nof_bits = 0) : buffer(calculate_nof_words(nof_bits)) { set_buffer(buffer, nof_bits); }

  /// Resizes the bit buffer.
  void resize(unsigned new_size)
  {
    buffer.resize(calculate_nof_words(new_size));
    set_buffer(buffer, new_size);
  }

private:
  /// Dynamic memory container.
  std::vector<bit_buffer::word_t> buffer;
};

} // namespace ocudu

namespace fmt {

template <>
struct formatter<ocudu::bit_buffer> {
  enum { hexadecimal, binary } mode = binary;

  template <typename ParseContext>
  auto parse(ParseContext& ctx)
  {
    auto it = ctx.begin();
    while (it != ctx.end() and *it != '}') {
      if (*it == 'x') {
        mode = hexadecimal;
      }
      ++it;
    }

    return it;
  }

  template <typename FormatContext>
  auto format(const ocudu::bit_buffer& s, FormatContext& ctx) const
  {
    if (mode == hexadecimal) {
      return s.template to_hex_string<decltype(std::declval<FormatContext>().out())>(ctx.out());
    }
    return s.template to_bin_string<decltype(std::declval<FormatContext>().out())>(ctx.out());
  }
};

} // namespace fmt
