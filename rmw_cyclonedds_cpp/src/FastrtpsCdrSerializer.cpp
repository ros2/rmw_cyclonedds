// Copyright 2026 Open Source Robotics Foundation, Inc.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "fastcdr/Cdr.h"
#include "fastcdr/FastBuffer.h"
#include "rcutils/error_handling.h"
#include "rosidl_typesupport_fastrtps_c/identifier.h"
#include "rosidl_typesupport_fastrtps_cpp/identifier.hpp"
#include "rosidl_typesupport_fastrtps_cpp/message_type_support.h"

#include "CdrSerializer.hpp"
#include "TypeInfo.hpp"

namespace rmw_cyclonedds_cpp
{
using eprosima::fastcdr::Cdr;
using eprosima::fastcdr::CdrVersion;
using eprosima::fastcdr::EncodingAlgorithmFlag;
using eprosima::fastcdr::FastBuffer;

static const message_type_support_callbacks_t * get_callbacks(
  const rosidl_message_type_support_t * type_supports)
{
  // The callbacks expect the message structs of their own language, so this must find the same
  // language as make_type_info does. A handle only ever supports one of the two.
  auto ts =
    get_message_typesupport_handle(type_supports, rosidl_typesupport_fastrtps_c__identifier);
  if (ts == nullptr) {
    const rcutils_error_string_t error_c = rcutils_get_error_string();
    rcutils_reset_error();
    ts = get_message_typesupport_handle(
      type_supports, rosidl_typesupport_fastrtps_cpp::typesupport_identifier);
    if (ts == nullptr) {
      const rcutils_error_string_t error_cpp = rcutils_get_error_string();
      rcutils_reset_error();
      throw std::runtime_error(
              std::string("fastrtps type support not available. Got:\n    ") +
              error_c.str + "\n    " + error_cpp.str + "\nwhile fetching it");
    }
  }
  return static_cast<const message_type_support_callbacks_t *>(ts->data);
}

class FastrtpsCdrSerializer final : public CdrSerializer
{
public:
  FastrtpsCdrSerializer(
    const rosidl_message_type_support_t * type_supports, SampleOrRequest variant)
  : m_type_info(make_type_info(type_supports)),
    m_callbacks(get_callbacks(type_supports)),
    m_key_callbacks(m_callbacks->key_callbacks),
    m_variant(variant)
  {
  }

  size_t get_serialized_size(const void * sample, SampleOrKey what) const override
  {
    const void * message = get_message(sample);
    if (what == SampleOrKey::Key) {
      return cdr_header_size +
             (m_key_callbacks ? m_key_callbacks->get_serialized_size_key(message) : 0);
    }
    // the size of the request header is a multiple of the maximum alignment
    static_assert(sizeof(cdds_request_header_t) == 16, "unexpected padding");
    return cdr_header_size +
           (m_variant == SampleOrRequest::Request ? sizeof(cdds_request_header_t) : 0) +
           m_callbacks->get_serialized_size(message);
  }

  size_t get_max_serialized_key_size() const override
  {
    if (m_key_callbacks == nullptr) {
      return cdr_header_size;
    }
    bool is_unbounded = false;
    const size_t size = m_key_callbacks->max_serialized_size_key(is_unbounded);
    return is_unbounded ? SIZE_MAX : cdr_header_size + size;
  }

  size_t serialize(
    void * dst, size_t dst_size, const void * sample, SampleOrKey what,
    CdrHeader header) const override
  {
    if (what == SampleOrKey::Key) {
      return serialize_key(dst, dst_size, get_message(sample), Cdr::DEFAULT_ENDIAN, header);
    }

    FastBuffer buffer(static_cast<char *>(dst), dst_size);
    Cdr cdr(buffer, Cdr::DEFAULT_ENDIAN, CdrVersion::XCDRv1);
    begin_serialize(cdr, header);
    if (m_variant == SampleOrRequest::Request) {
      const auto & request = *static_cast<const cdds_request_wrapper_t *>(sample);
      cdr << request.header.guid << request.header.seq;
    }
    if (!m_callbacks->cdr_serialize(get_message(sample), cdr)) {
      throw std::runtime_error("CDR serialization failed");
    }
    return cdr.get_serialized_data_length();
  }

  void deserialize(
    void * sample, const void * cdr_data, size_t cdr_size, SampleOrKey what) const override
  {
    if (what == SampleOrKey::Key && m_key_callbacks == nullptr) {
      return;
    }
    check_header(cdr_data, cdr_size);
    FastBuffer buffer(static_cast<char *>(const_cast<void *>(cdr_data)), cdr_size);
    Cdr cdr(buffer, Cdr::DEFAULT_ENDIAN, CdrVersion::XCDRv1);
    cdr.read_encapsulation();
    void * message = const_cast<void *>(get_message(sample));
    if (what == SampleOrKey::Sample && m_variant == SampleOrRequest::Request) {
      auto & request = *static_cast<cdds_request_wrapper_t *>(sample);
      cdr >> request.header.guid >> request.header.seq;
    }
    deserialize_message(cdr, message, what);
  }

  std::vector<byte> extract_key(
    const void * cdr_data, size_t cdr_size, SampleOrKey what) const override
  {
    return extract_key(cdr_data, cdr_size, what, Cdr::DEFAULT_ENDIAN);
  }

  std::vector<byte> extract_key_be(
    const void * cdr_data, size_t cdr_size, SampleOrKey what) const override
  {
    return extract_key(cdr_data, cdr_size, what, Cdr::BIG_ENDIANNESS);
  }

  size_t print(
    char * dst, size_t dst_size, const void *, size_t cdr_size, SampleOrKey what) const override
  {
    if (dst_size == 0) {
      return 0;
    }
    // The generated code can't print. The caller already printed the key.
    const int n = std::snprintf(
      dst, dst_size, "(%s, %zu bytes)", what == SampleOrKey::Key ? "key" : "sample", cdr_size);
    return n < 0 ? 0 : std::min(static_cast<size_t>(n), dst_size - 1);
  }

private:
  const void * get_message(const void * sample) const
  {
    return m_variant == SampleOrRequest::Request ?
           static_cast<const cdds_request_wrapper_t *>(sample)->data : sample;
  }

  static void check_header(const void * cdr_data, size_t cdr_size)
  {
    // Only accept CDR_BE and CDR_LE. Fast CDR would also accept XCDR2 and parameter lists.
    auto header = static_cast<const unsigned char *>(cdr_data);
    if (cdr_size < cdr_header_size) {
      throw std::runtime_error("CDR deserialization: truncated input");
    }
    if (header[0] != 0 || header[1] > 1) {
      throw std::runtime_error("CDR deserialization: unrecognized header");
    }
  }

  static void begin_serialize(Cdr & cdr, CdrHeader header)
  {
    cdr.set_encoding_flag(EncodingAlgorithmFlag::PLAIN_CDR);
    if (header == CdrHeader::Include) {
      cdr.serialize_encapsulation();
    }
  }

  void deserialize_message(Cdr & cdr, void * message, SampleOrKey what) const
  {
    const bool ok = (what == SampleOrKey::Key) ?
      m_key_callbacks->cdr_deserialize_key(cdr, message) :
      m_callbacks->cdr_deserialize(cdr, message);
    if (!ok) {
      throw std::runtime_error("CDR deserialization failed");
    }
  }

  size_t serialize_key(
    void * dst, size_t dst_size, const void * message, Cdr::Endianness endianness,
    CdrHeader header) const
  {
    // Fast CDR skips alignment gaps without writing them, but keys are compared bytewise
    std::memset(dst, 0, dst_size);
    FastBuffer buffer(static_cast<char *>(dst), dst_size);
    Cdr cdr(buffer, endianness, CdrVersion::XCDRv1);
    begin_serialize(cdr, header);
    if (m_key_callbacks && !m_key_callbacks->cdr_serialize_key(message, cdr)) {
      throw std::runtime_error("CDR key serialization failed");
    }
    return cdr.get_serialized_data_length();
  }

  std::vector<byte> extract_key(
    const void * cdr_data, size_t cdr_size, SampleOrKey what, Cdr::Endianness endianness) const
  {
    if (m_key_callbacks == nullptr) {
      return {};
    }
    // The generated code can't skip members, so this needs the complete message
    ScopedMessage message(m_type_info);
    cdds_request_wrapper_t request{{0, 0}, message.get()};
    deserialize(
      m_variant == SampleOrRequest::Request ? &request : message.get(), cdr_data, cdr_size, what);

    std::vector<byte> key(
      cdr_header_size + m_key_callbacks->get_serialized_size_key(message.get()));
    key.resize(
      serialize_key(key.data(), key.size(), message.get(), endianness, CdrHeader::Include));
    return key;
  }

  const TypeInfo m_type_info;
  const message_type_support_callbacks_t * const m_callbacks;
  const message_type_support_key_callbacks_t * const m_key_callbacks;
  const SampleOrRequest m_variant;
};

std::unique_ptr<const CdrSerializer> make_fastrtps_cdr_serializer(
  const rosidl_message_type_support_t * type_supports, SampleOrRequest variant)
{
  return std::make_unique<FastrtpsCdrSerializer>(type_supports, variant);
}
}  // namespace rmw_cyclonedds_cpp
