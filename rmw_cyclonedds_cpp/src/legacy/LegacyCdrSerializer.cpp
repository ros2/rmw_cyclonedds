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
#include <memory>
#include <vector>

#include "CdrSerializer.hpp"
#include "Serialization.hpp"
#include "TypeSupport2.hpp"

namespace rmw_cyclonedds_cpp
{
class LegacyCdrSerializer final : public CdrSerializer
{
public:
  LegacyCdrSerializer(
    const rosidl_message_type_support_t * type_supports, SampleOrRequest variant)
  : m_value_type(make_message_value_type(type_supports)),
    m_writer(make_cdr_writer(m_value_type.get(), variant)),
    m_reader(make_cdr_reader(m_value_type.get(), variant))
  {
  }

  size_t get_serialized_size(const void * sample, SampleOrKey what) const override
  {
    return m_writer->get_serialized_size(sample, what);
  }

  size_t get_max_serialized_key_size() const override
  {
    return m_writer->get_max_serialized_size(SampleOrKey::Key);
  }

  size_t serialize(
    void * dst, size_t, const void * sample, SampleOrKey what, CdrHeader header) const override
  {
    // get_serialized_size is exact, so the capacity need not be checked again
    return m_writer->serialize(dst, sample, what, header);
  }

  void deserialize(
    void * sample, const void * cdr, size_t cdr_size, SampleOrKey what) const override
  {
    m_reader->deserialize(sample, cdr, cdr_size, what);
  }

  std::vector<byte> extract_key(
    const void * cdr, size_t cdr_size, SampleOrKey what) const override
  {
    std::vector<byte> key;
    m_reader->extractkey(key, cdr, cdr_size, what);
    return key;
  }

  std::vector<byte> extract_key_be(
    const void * cdr, size_t cdr_size, SampleOrKey what) const override
  {
    std::vector<byte> key;
    m_reader->extractkey_be(key, cdr, cdr_size, what);
    return key;
  }

  size_t print(
    char * dst, size_t dst_size, const void * cdr, size_t cdr_size,
    SampleOrKey what) const override
  {
    return m_reader->print(dst, dst_size, cdr, cdr_size, what);
  }

private:
  const std::unique_ptr<const StructValueType> m_value_type;
  const std::unique_ptr<const BaseCDRWriter> m_writer;
  const std::unique_ptr<const BaseCDRReader> m_reader;
};

std::unique_ptr<const CdrSerializer> make_legacy_cdr_serializer(
  const rosidl_message_type_support_t * type_supports, SampleOrRequest variant)
{
  return std::make_unique<LegacyCdrSerializer>(type_supports, variant);
}
}  // namespace rmw_cyclonedds_cpp
