// Runtime comparison, bounded decoding, and deterministic lookup routines for
// sfwa/mcu-strtab. Zero heap allocation, zero mutable globals, zero recursion,
// zero exceptions/RTTI, strict alignment safe.
//
// @implements REQ-STRTAB-HLR-002, REQ-STRTAB-HLR-003, REQ-STRTAB-HLR-004
// @implements REQ-STRTAB-LLR-002, REQ-STRTAB-LLR-003, REQ-STRTAB-LLR-004
// @implements REQ-STRTAB-LLR-005, REQ-STRTAB-LLR-006, REQ-STRTAB-LLR-007
// @implements REQ-STRTAB-LLR-008, CON-STRTAB-001, CON-STRTAB-002

#include "mcu_strtab/runtime.hpp"

namespace mcu_strtab {
namespace {

constexpr uint8_t kRawBypassLimit = 0x80U;
constexpr uint8_t kModePrefixByte = 0x80U;
constexpr uint8_t kTokenBaseByte = 0x81U;
constexpr uint8_t kEscapeByte = 0x7FU;

// Compares [bytes, bytes + len) against wire[wi..wlen).
// Returns 0 if every byte matched (advancing wi by len), -1 if entry < wire,
// or +1 if entry > wire (including wire ending before entry).
int compare_chunk(const uint8_t* bytes, size_t len, const char* wire,
                  size_t wlen, size_t& wi) noexcept {
  for (size_t k = 0U; k < len; ++k) {
    if (wi == wlen) {
      return 1;
    }
    const uint8_t entry_byte = bytes[k];
    const uint8_t wire_byte = static_cast<uint8_t>(wire[wi]);
    if (entry_byte != wire_byte) {
      return (entry_byte < wire_byte) ? -1 : 1;
    }
    ++wi;
  }
  return 0;
}

int compare_raw_slice(const uint8_t* bytes, size_t len, const char* wire,
                      size_t wlen) noexcept {
  size_t wi = 0U;
  const int rc = compare_chunk(bytes, len, wire, wlen, wi);
  if (rc != 0) {
    return rc;
  }
  return (wi < wlen) ? -1 : 0;
}

void write_nul(char* out, size_t out_cap, size_t pos) noexcept {
  if ((out != nullptr) && (out_cap > 0U)) {
    const size_t term_pos = (pos < out_cap) ? pos : (out_cap - 1U);
    out[term_pos] = '\0';
  }
}

void emit_chunk(const uint8_t* bytes, size_t len, char* out, size_t out_cap,
                size_t& total_len) noexcept {
  const bool can_write = (out != nullptr) && (out_cap > 1U);
  const size_t max_chars = can_write ? (out_cap - 1U) : 0U;
  for (size_t k = 0U; k < len; ++k) {
    if (total_len < max_chars) {
      out[total_len] = static_cast<char>(bytes[k]);
    }
    ++total_len;
  }
}

// Binary search over strictly sorted 32-bit hashes.
// Returns matching slot index in [0, count), or count if not found.
size_t find_hash_slot(const uint32_t* sorted_hashes, uint16_t count,
                      uint32_t target_hash) noexcept {
  size_t lo = 0U;
  size_t hi = static_cast<size_t>(count);
  while (lo < hi) {
    const size_t mid = lo + ((hi - lo) >> 1U);
    const uint32_t h = sorted_hashes[mid];
    if (h == target_hash) {
      return mid;
    }
    if (h < target_hash) {
      lo = mid + 1U;
    } else {
      hi = mid;
    }
  }
  return static_cast<size_t>(count);
}

int compare_view(const RawTableView& view, uint16_t id, const char* wire,
                 size_t wire_len) noexcept {
  return raw_compare(view, id, wire, wire_len);
}

int compare_view(const ByteTokenTableView& view, uint16_t id, const char* wire,
                 size_t wire_len) noexcept {
  return byte_token_compare(view, id, wire, wire_len);
}

template <typename ViewT, typename IdT>
uint16_t find_lex_binary_impl(const ViewT& view, const IdT* sorted_ids,
                              const char* wire, size_t wire_len) noexcept {
  if (sorted_ids == nullptr) {
    return kNotFound;
  }
  size_t lo = 0U;
  size_t hi = static_cast<size_t>(view.count);
  while (lo < hi) {
    const size_t mid = lo + ((hi - lo) >> 1U);
    const uint16_t id = static_cast<uint16_t>(sorted_ids[mid]);
    const int cmp = compare_view(view, id, wire, wire_len);
    if (cmp == 0) {
      return id;
    }
    if (cmp < 0) {
      lo = mid + 1U;
    } else {
      hi = mid;
    }
  }
  return kNotFound;
}

template <typename ViewT, typename IdT>
uint16_t find_hash_binary_impl(const ViewT& view, const uint32_t* sorted_hashes,
                               const IdT* sorted_ids, const char* wire,
                               size_t wire_len) noexcept {
  if ((sorted_hashes == nullptr) || (sorted_ids == nullptr)) {
    return kNotFound;
  }
  const uint32_t target = fnv1a_32(wire, wire_len);
  const size_t slot = find_hash_slot(sorted_hashes, view.count, target);
  if (slot >= static_cast<size_t>(view.count)) {
    return kNotFound;
  }
  const uint16_t id = static_cast<uint16_t>(sorted_ids[slot]);
  return (compare_view(view, id, wire, wire_len) == 0) ? id : kNotFound;
}

}  // namespace

// @implements REQ-STRTAB-HLR-002, REQ-STRTAB-LLR-002
int raw_compare(const RawTableView& view, uint16_t id, const char* wire,
                size_t wire_len) noexcept {
  if ((view.data == nullptr) || (view.offsets == nullptr) ||
      (id >= view.count)) {
    return -1;
  }
  const uint16_t begin = view.offsets[id];
  const uint16_t end = view.offsets[static_cast<size_t>(id) + 1U];
  if (begin > end) {
    return -1;
  }
  const size_t wlen = (wire == nullptr) ? 0U : wire_len;
  return compare_raw_slice(view.data + begin, static_cast<size_t>(end - begin),
                           wire, wlen);
}

// @implements REQ-STRTAB-HLR-002, REQ-STRTAB-LLR-002
bool raw_equals(const RawTableView& view, uint16_t id, const char* wire,
                size_t wire_len) noexcept {
  return raw_compare(view, id, wire, wire_len) == 0;
}

// @implements REQ-STRTAB-HLR-002, REQ-STRTAB-LLR-003
size_t raw_decode(const RawTableView& view, uint16_t id, char* out,
                  size_t out_cap) noexcept {
  if ((view.data == nullptr) || (view.offsets == nullptr) ||
      (id >= view.count)) {
    write_nul(out, out_cap, 0U);
    return 0U;
  }
  const uint16_t begin = view.offsets[id];
  const uint16_t end = view.offsets[static_cast<size_t>(id) + 1U];
  if (begin > end) {
    write_nul(out, out_cap, 0U);
    return 0U;
  }
  size_t total_len = 0U;
  emit_chunk(view.data + begin, static_cast<size_t>(end - begin), out, out_cap,
             total_len);
  write_nul(out, out_cap, total_len);
  return total_len;
}

// @implements REQ-STRTAB-HLR-003, REQ-STRTAB-LLR-004
int byte_token_compare(const ByteTokenTableView& view, uint16_t id,
                       const char* wire, size_t wire_len) noexcept {
  if ((view.str_data == nullptr) || (view.str_offsets == nullptr) ||
      (id >= view.count)) {
    return -1;
  }
  const uint16_t begin = view.str_offsets[id];
  const uint16_t end = view.str_offsets[static_cast<size_t>(id) + 1U];
  if (begin > end) {
    return -1;
  }
  const size_t wlen = (wire == nullptr) ? 0U : wire_len;
  if (begin == end) {
    return (wlen == 0U) ? 0 : -1;
  }
  if (view.str_data[begin] < kRawBypassLimit) {
    return compare_raw_slice(view.str_data + begin,
                             static_cast<size_t>(end - begin), wire, wlen);
  }

  size_t pos = static_cast<size_t>(begin);
  const size_t end_pos = static_cast<size_t>(end);
  if (view.str_data[pos] == kModePrefixByte) {
    ++pos;
  }

  size_t wi = 0U;
  while (pos < end_pos) {
    const uint8_t b = view.str_data[pos];
    ++pos;
    if (b >= kTokenBaseByte) {
      const uint16_t tok = static_cast<uint16_t>(b - kTokenBaseByte);
      if ((view.dict_chars == nullptr) || (view.dict_offsets == nullptr) ||
          (tok >= view.dict_count)) {
        return -1;
      }
      const uint16_t db = view.dict_offsets[tok];
      const uint16_t de = view.dict_offsets[static_cast<size_t>(tok) + 1U];
      if (db > de) {
        return -1;
      }
      const int rc = compare_chunk(
          view.dict_chars + db, static_cast<size_t>(de - db), wire, wlen, wi);
      if (rc != 0) {
        return rc;
      }
    } else {
      uint8_t lit = b;
      if (b == kEscapeByte) {
        if (pos >= end_pos) {
          return -1;
        }
        lit = view.str_data[pos];
        ++pos;
      }
      const int rc = compare_chunk(&lit, 1U, wire, wlen, wi);
      if (rc != 0) {
        return rc;
      }
    }
  }
  return (wi < wlen) ? -1 : 0;
}

// @implements REQ-STRTAB-HLR-003, REQ-STRTAB-LLR-004
bool byte_token_equals(const ByteTokenTableView& view, uint16_t id,
                       const char* wire, size_t wire_len) noexcept {
  return byte_token_compare(view, id, wire, wire_len) == 0;
}

// @implements REQ-STRTAB-HLR-003, REQ-STRTAB-LLR-005
size_t byte_token_decode(const ByteTokenTableView& view, uint16_t id, char* out,
                         size_t out_cap) noexcept {
  if ((view.str_data == nullptr) || (view.str_offsets == nullptr) ||
      (id >= view.count)) {
    write_nul(out, out_cap, 0U);
    return 0U;
  }
  const uint16_t begin = view.str_offsets[id];
  const uint16_t end = view.str_offsets[static_cast<size_t>(id) + 1U];
  if (begin >= end) {
    write_nul(out, out_cap, 0U);
    return 0U;
  }
  size_t total_len = 0U;
  if (view.str_data[begin] < kRawBypassLimit) {
    emit_chunk(view.str_data + begin, static_cast<size_t>(end - begin), out,
               out_cap, total_len);
    write_nul(out, out_cap, total_len);
    return total_len;
  }

  size_t pos = static_cast<size_t>(begin);
  const size_t end_pos = static_cast<size_t>(end);
  if (view.str_data[pos] == kModePrefixByte) {
    ++pos;
  }
  while (pos < end_pos) {
    const uint8_t b = view.str_data[pos];
    ++pos;
    if (b >= kTokenBaseByte) {
      const uint16_t tok = static_cast<uint16_t>(b - kTokenBaseByte);
      if ((view.dict_chars == nullptr) || (view.dict_offsets == nullptr) ||
          (tok >= view.dict_count)) {
        write_nul(out, out_cap, 0U);
        return 0U;
      }
      const uint16_t db = view.dict_offsets[tok];
      const uint16_t de = view.dict_offsets[static_cast<size_t>(tok) + 1U];
      if (db > de) {
        write_nul(out, out_cap, 0U);
        return 0U;
      }
      emit_chunk(view.dict_chars + db, static_cast<size_t>(de - db), out,
                 out_cap, total_len);
    } else {
      uint8_t lit = b;
      if (b == kEscapeByte) {
        if (pos >= end_pos) {
          write_nul(out, out_cap, 0U);
          return 0U;
        }
        lit = view.str_data[pos];
        ++pos;
      }
      emit_chunk(&lit, 1U, out, out_cap, total_len);
    }
  }
  write_nul(out, out_cap, total_len);
  return total_len;
}

// @implements REQ-STRTAB-HLR-004, REQ-STRTAB-LLR-006
uint16_t find_linear(const RawTableView& view, const char* wire,
                     size_t wire_len) noexcept {
  for (uint16_t id = 0U; id < view.count; ++id) {
    if (raw_equals(view, id, wire, wire_len)) {
      return id;
    }
  }
  return kNotFound;
}

// @implements REQ-STRTAB-HLR-004, REQ-STRTAB-LLR-006
uint16_t find_linear(const ByteTokenTableView& view, const char* wire,
                     size_t wire_len) noexcept {
  for (uint16_t id = 0U; id < view.count; ++id) {
    if (byte_token_equals(view, id, wire, wire_len)) {
      return id;
    }
  }
  return kNotFound;
}

// @implements REQ-STRTAB-HLR-004, REQ-STRTAB-LLR-007
uint16_t find_lex_binary_u8(const RawTableView& view, const uint8_t* sorted_ids,
                            const char* wire, size_t wire_len) noexcept {
  return find_lex_binary_impl(view, sorted_ids, wire, wire_len);
}

// @implements REQ-STRTAB-HLR-004, REQ-STRTAB-LLR-007
uint16_t find_lex_binary_u16(const RawTableView& view,
                             const uint16_t* sorted_ids, const char* wire,
                             size_t wire_len) noexcept {
  return find_lex_binary_impl(view, sorted_ids, wire, wire_len);
}

// @implements REQ-STRTAB-HLR-004, REQ-STRTAB-LLR-007
uint16_t find_lex_binary_u8(const ByteTokenTableView& view,
                            const uint8_t* sorted_ids, const char* wire,
                            size_t wire_len) noexcept {
  return find_lex_binary_impl(view, sorted_ids, wire, wire_len);
}

// @implements REQ-STRTAB-HLR-004, REQ-STRTAB-LLR-007
uint16_t find_lex_binary_u16(const ByteTokenTableView& view,
                             const uint16_t* sorted_ids, const char* wire,
                             size_t wire_len) noexcept {
  return find_lex_binary_impl(view, sorted_ids, wire, wire_len);
}

// @implements REQ-STRTAB-HLR-004, REQ-STRTAB-LLR-008
uint16_t find_hash_binary_u8(const RawTableView& view,
                             const uint32_t* sorted_hashes,
                             const uint8_t* sorted_ids, const char* wire,
                             size_t wire_len) noexcept {
  return find_hash_binary_impl(view, sorted_hashes, sorted_ids, wire, wire_len);
}

// @implements REQ-STRTAB-HLR-004, REQ-STRTAB-LLR-008
uint16_t find_hash_binary_u16(const RawTableView& view,
                              const uint32_t* sorted_hashes,
                              const uint16_t* sorted_ids, const char* wire,
                              size_t wire_len) noexcept {
  return find_hash_binary_impl(view, sorted_hashes, sorted_ids, wire, wire_len);
}

// @implements REQ-STRTAB-HLR-004, REQ-STRTAB-LLR-008
uint16_t find_hash_binary_u8(const ByteTokenTableView& view,
                             const uint32_t* sorted_hashes,
                             const uint8_t* sorted_ids, const char* wire,
                             size_t wire_len) noexcept {
  return find_hash_binary_impl(view, sorted_hashes, sorted_ids, wire, wire_len);
}

// @implements REQ-STRTAB-HLR-004, REQ-STRTAB-LLR-008
uint16_t find_hash_binary_u16(const ByteTokenTableView& view,
                              const uint32_t* sorted_hashes,
                              const uint16_t* sorted_ids, const char* wire,
                              size_t wire_len) noexcept {
  return find_hash_binary_impl(view, sorted_hashes, sorted_ids, wire, wire_len);
}

}  // namespace mcu_strtab
