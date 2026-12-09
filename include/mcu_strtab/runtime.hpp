#ifndef MCU_STRTAB_RUNTIME_HPP
#define MCU_STRTAB_RUNTIME_HPP

// Non-templated runtime views, enums, FNV-1a 32-bit hashing, and decoding /
// streaming comparison / lookup entry points for sfwa/mcu-strtab.
//
// @implements REQ-STRTAB-HLR-001, REQ-STRTAB-HLR-002
// @implements REQ-STRTAB-HLR-003, REQ-STRTAB-HLR-004
// @implements REQ-STRTAB-LLR-001, CON-STRTAB-001, CON-STRTAB-002

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace mcu_strtab {

// Sentinel returned by find() when no matching entry exists.
inline constexpr uint16_t kNotFound = 0xFFFFU;

// Maximum number of registered strings in a single table (0xFFFF is reserved
// for kNotFound).
inline constexpr uint16_t kMaxEntries = 0xFFFEU;

// Default estimated Thumb-2 .text delta (bytes) between ByteToken and
// RawPacked runtime decoders (measured 498 B on Cortex-M7 -O2) used by
// Encoding::Auto to minimize total Flash.
inline constexpr size_t kDefaultByteTokenCodeOverheadBytes = 500U;

// Default entry-count threshold above which Lookup::Auto selects LexBinary
// over Linear scan.
inline constexpr size_t kAutoLexBinaryThreshold = 24U;

// Table storage encoding policy.
enum class Encoding : uint8_t {
  // Automatically select RawPacked vs. ByteToken at compile time based on exact
  // total Flash cost (.rodata + ByteToken decoder .text delta).
  Auto = 0U,
  // Contiguous NUL-less raw bytes + uint16_t offsets (zero dictionary).
  RawPacked = 1U,
  // Byte-aligned Smaz2/BPE-style dictionary encoding with leading-bit raw
  // bypass (byte[0] < 0x80 => raw verbatim slice; byte[0] >= 0x80 => encoded
  // token stream with 0x80 mode prefix, 0x81..0xFF dictionary tokens,
  // 0x00..0x7E literal bytes, and 0x7F <raw> escape for 0x7F and >= 0x80).
  ByteToken = 2U,
};

// Table lookup index policy.
enum class Lookup : uint8_t {
  // Automatically select Linear for <= kAutoLexBinaryThreshold entries and
  // LexBinary for larger tables.
  Auto = 0U,
  // 0 B index; linear scan with streaming early-exit equality checks.
  Linear = 1U,
  // 1-2 B/entry lexicographically sorted ID table; O(log N) streaming 3-way
  // compare().
  LexBinary = 2U,
  // 5-6 B/entry sorted 32-bit FNV-1a hashes + parallel 1-2 B IDs; O(log N)
  // integer binary search + single equals() verification.
  HashBinary = 3U,
};

// Lightweight non-owning view of a RawPacked table in .rodata.
struct RawTableView {
  const uint8_t* data = nullptr;
  const uint16_t* offsets = nullptr;
  uint16_t count = 0U;
};

// Lightweight non-owning view of a ByteToken table in .rodata.
struct ByteTokenTableView {
  const uint8_t* dict_chars = nullptr;
  const uint16_t* dict_offsets = nullptr;
  const uint8_t* str_data = nullptr;
  const uint16_t* str_offsets = nullptr;
  uint16_t dict_count = 0U;
  uint16_t count = 0U;
};

// Deterministic 32-bit FNV-1a hash over arbitrary bytes.
// Safe for nullptr or zero length (returns the FNV-1a offset basis).
// @implements REQ-STRTAB-HLR-001, REQ-STRTAB-LLR-001
inline constexpr uint32_t fnv1a_32(const char* data, size_t len) noexcept {
  uint32_t hash = 2166136261U;
  if ((data == nullptr) || (len == 0U)) {
    return hash;
  }
  for (size_t i = 0U; i < len; ++i) {
    hash ^= static_cast<uint32_t>(static_cast<uint8_t>(data[i]));
    hash *= 16777619U;
  }
  return hash;
}

// Convenience overload for std::string_view.
// @implements REQ-STRTAB-HLR-001, REQ-STRTAB-LLR-001
inline constexpr uint32_t fnv1a_32(std::string_view s) noexcept {
  return fnv1a_32(s.data(), s.size());
}

// ---------------------------------------------------------------------------
// RawPacked runtime primitives (implemented in src/runtime.cpp)
// ---------------------------------------------------------------------------

// Unsigned-byte 3-way lexicographic comparison of entry `id` against
// `wire[0..wire_len)`. Returns -1 if entry < wire (or if view/id is invalid),
// 0 if equal, +1 if entry > wire.
int raw_compare(const RawTableView& view, uint16_t id, const char* wire,
                size_t wire_len) noexcept;

// Returns true iff entry `id` equals `wire[0..wire_len)`.
bool raw_equals(const RawTableView& view, uint16_t id, const char* wire,
                size_t wire_len) noexcept;

// Decodes entry `id` into caller buffer `out[0..out_cap)` with NUL termination
// when `out != nullptr && out_cap > 0`. Returns the full logical string length
// (truncated if >= out_cap), or 0 if view/id is invalid.
size_t raw_decode(const RawTableView& view, uint16_t id, char* out,
                  size_t out_cap) noexcept;

// ---------------------------------------------------------------------------
// ByteToken runtime primitives (implemented in src/runtime.cpp)
// ---------------------------------------------------------------------------

// Zero-allocation streaming 3-way lexicographic comparison of ByteToken entry
// `id` against `wire[0..wire_len)`. Returns -1 if entry < wire (or if view/id
// or token stream is invalid), 0 if equal, +1 if entry > wire.
int byte_token_compare(const ByteTokenTableView& view, uint16_t id,
                       const char* wire, size_t wire_len) noexcept;

// Returns true iff ByteToken entry `id` equals `wire[0..wire_len)`.
bool byte_token_equals(const ByteTokenTableView& view, uint16_t id,
                       const char* wire, size_t wire_len) noexcept;

// Decodes ByteToken entry `id` into caller buffer `out[0..out_cap)` with NUL
// termination when `out != nullptr && out_cap > 0`. Returns the full logical
// string length (truncated if >= out_cap), or 0 if view/id/stream is invalid.
size_t byte_token_decode(const ByteTokenTableView& view, uint16_t id, char* out,
                         size_t out_cap) noexcept;

// ---------------------------------------------------------------------------
// Lookup primitives (implemented in src/runtime.cpp)
// ---------------------------------------------------------------------------

uint16_t find_linear(const RawTableView& view, const char* wire,
                     size_t wire_len) noexcept;

uint16_t find_linear(const ByteTokenTableView& view, const char* wire,
                     size_t wire_len) noexcept;

uint16_t find_lex_binary_u8(const RawTableView& view, const uint8_t* sorted_ids,
                            const char* wire, size_t wire_len) noexcept;

uint16_t find_lex_binary_u16(const RawTableView& view,
                             const uint16_t* sorted_ids, const char* wire,
                             size_t wire_len) noexcept;

uint16_t find_lex_binary_u8(const ByteTokenTableView& view,
                            const uint8_t* sorted_ids, const char* wire,
                            size_t wire_len) noexcept;

uint16_t find_lex_binary_u16(const ByteTokenTableView& view,
                             const uint16_t* sorted_ids, const char* wire,
                             size_t wire_len) noexcept;

uint16_t find_hash_binary_u8(const RawTableView& view,
                             const uint32_t* sorted_hashes,
                             const uint8_t* sorted_ids, const char* wire,
                             size_t wire_len) noexcept;

uint16_t find_hash_binary_u16(const RawTableView& view,
                              const uint32_t* sorted_hashes,
                              const uint16_t* sorted_ids, const char* wire,
                              size_t wire_len) noexcept;

uint16_t find_hash_binary_u8(const ByteTokenTableView& view,
                             const uint32_t* sorted_hashes,
                             const uint8_t* sorted_ids, const char* wire,
                             size_t wire_len) noexcept;

uint16_t find_hash_binary_u16(const ByteTokenTableView& view,
                              const uint32_t* sorted_hashes,
                              const uint16_t* sorted_ids, const char* wire,
                              size_t wire_len) noexcept;

}  // namespace mcu_strtab

#endif
