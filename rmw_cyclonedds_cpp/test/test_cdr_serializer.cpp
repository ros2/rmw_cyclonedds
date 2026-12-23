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

#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "fastcdr/Cdr.h"
#include "fastcdr/FastBuffer.h"
#include "rosidl_typesupport_cpp/message_type_support.hpp"
#include "rosidl_typesupport_fastrtps_cpp/identifier.hpp"
#include "rosidl_typesupport_fastrtps_cpp/message_type_support.h"
#include "rosidl_typesupport_interface/macros.h"
#include "sensor_msgs/msg/image.h"
#include "sensor_msgs/msg/image.hpp"
#include "sensor_msgs/msg/multi_dof_joint_state.h"
#include "sensor_msgs/msg/multi_dof_joint_state.hpp"
#include "sensor_msgs/msg/point_cloud2.h"
#include "sensor_msgs/msg/point_cloud2.hpp"
#include "test_msgs/message_fixtures.hpp"
#include "test_msgs/msg/arrays.h"
#include "test_msgs/msg/basic_types.h"
#include "test_msgs/msg/bounded_plain_sequences.h"
#include "test_msgs/msg/bounded_sequences.h"
#include "test_msgs/msg/builtins.h"
#include "test_msgs/msg/complex_nested_key.h"
#include "test_msgs/msg/constants.h"
#include "test_msgs/msg/defaults.h"
#include "test_msgs/msg/empty.h"
#include "test_msgs/msg/keyed_long.h"
#include "test_msgs/msg/keyed_string.h"
#include "test_msgs/msg/multi_nested.h"
#include "test_msgs/msg/nested.h"
#include "test_msgs/msg/non_keyed_with_nested_key.h"
#include "test_msgs/msg/strings.h"
#include "test_msgs/msg/unbounded_sequences.h"
#include "test_msgs/msg/w_strings.h"
#include "test_msgs/service_fixtures.hpp"

#include "CdrSerializer.hpp"
#include "TypeInfo.hpp"

using rmw_cyclonedds_cpp::CdrHeader;
using rmw_cyclonedds_cpp::CdrSerializer;
using rmw_cyclonedds_cpp::SampleOrKey;
using rmw_cyclonedds_cpp::SampleOrRequest;
using rmw_cyclonedds_cpp::ScopedMessage;
using Bytes = std::vector<byte>;
using TypeSupport = const rosidl_message_type_support_t *;

#define C_TYPE_SUPPORT(package, name) ROSIDL_GET_MSG_TYPE_SUPPORT(package, msg, name)

namespace
{
struct Serializers
{
  explicit Serializers(TypeSupport ts, SampleOrRequest variant = SampleOrRequest::Sample)
  : fastrtps(rmw_cyclonedds_cpp::make_fastrtps_cdr_serializer(ts, variant)),
    legacy(rmw_cyclonedds_cpp::make_legacy_cdr_serializer(ts, variant))
  {
  }

  std::unique_ptr<const CdrSerializer> fastrtps;
  std::unique_ptr<const CdrSerializer> legacy;
};

Bytes serialize(
  const CdrSerializer & serializer, const void * sample, SampleOrKey what = SampleOrKey::Sample)
{
  Bytes result(serializer.get_serialized_size(sample, what));
  const size_t size = serializer.serialize(result.data(), result.size(), sample, what);
  EXPECT_LE(size, result.size());
  result.resize(size);

  // the variant without header must yield the same payload
  Bytes payload(serializer.get_serialized_size(sample, what) - 4);
  payload.resize(
    serializer.serialize(payload.data(), payload.size(), sample, what, CdrHeader::Omit));
  EXPECT_EQ(Bytes(result.begin() + 4, result.end()), payload);
  return result;
}

template<typename T>
Bytes serialize_be(const T & message)
{
  auto ts = get_message_typesupport_handle(
    rosidl_typesupport_cpp::get_message_type_support_handle<T>(),
    rosidl_typesupport_fastrtps_cpp::typesupport_identifier);
  auto callbacks = static_cast<const message_type_support_callbacks_t *>(ts->data);
  Bytes result(4 + callbacks->get_serialized_size(&message));
  eprosima::fastcdr::FastBuffer buffer(reinterpret_cast<char *>(result.data()), result.size());
  eprosima::fastcdr::Cdr cdr(
    buffer, eprosima::fastcdr::Cdr::BIG_ENDIANNESS, eprosima::fastcdr::CdrVersion::XCDRv1);
  cdr.set_encoding_flag(eprosima::fastcdr::EncodingAlgorithmFlag::PLAIN_CDR);
  cdr.serialize_encapsulation();
  EXPECT_TRUE(callbacks->cdr_serialize(&message, cdr));
  result.resize(cdr.get_serialized_data_length());
  return result;
}

template<typename T>
void check_deserialize(const CdrSerializer & serializer, const Bytes & cdr, const T & expected)
{
  T actual;
  ASSERT_NO_THROW(
    serializer.deserialize(&actual, cdr.data(), cdr.size(), SampleOrKey::Sample));
  EXPECT_EQ(expected, actual);
}

void check_truncated(const CdrSerializer & serializer, TypeSupport ts, const Bytes & cdr)
{
  const auto type_info = rmw_cyclonedds_cpp::make_type_info(ts);
  const size_t step = std::max<size_t>(1, cdr.size() / 500);
  for (size_t size = 0; size < cdr.size(); size += step) {
    // copy, so that the address sanitizer notices when reading beyond the end
    const Bytes truncated(cdr.begin(), cdr.begin() + size);
    ScopedMessage message(type_info);
    EXPECT_ANY_THROW(
      serializer.deserialize(message.get(), truncated.data(), size, SampleOrKey::Sample)) <<
      "size " << size << " of " << cdr.size();
  }
}

template<typename T>
void check_message(TypeSupport ts_c, const T & message, bool same_format = true)
{
  auto ts_cpp = rosidl_typesupport_cpp::get_message_type_support_handle<T>();
  const Serializers cpp(ts_cpp);
  const Serializers c(ts_c);

  const Bytes cdr = serialize(*cpp.fastrtps, &message);
  const Bytes cdr_legacy = serialize(*cpp.legacy, &message);
  EXPECT_EQ(cpp.legacy->get_serialized_size(&message, SampleOrKey::Sample), cdr_legacy.size());
  if (same_format) {
    EXPECT_EQ(cdr_legacy, cdr);
    check_deserialize(*cpp.legacy, cdr, message);
    check_deserialize(*cpp.legacy, serialize_be(message), message);
  }
  check_deserialize(*cpp.legacy, cdr_legacy, message);
  check_deserialize(*cpp.fastrtps, cdr, message);
  check_deserialize(*cpp.fastrtps, serialize_be(message), message);

  // convert the message to C using the CDR
  const auto info_c = rmw_cyclonedds_cpp::make_type_info(ts_c);
  for (auto serializer : {c.fastrtps.get(), c.legacy.get()}) {
    const Bytes & expected = serializer == c.fastrtps.get() ? cdr : cdr_legacy;
    ScopedMessage message_c(info_c);
    ASSERT_NO_THROW(
      serializer->deserialize(
        message_c.get(), expected.data(), expected.size(), SampleOrKey::Sample));
    EXPECT_EQ(expected, serialize(*serializer, message_c.get()));
  }

  check_truncated(*cpp.fastrtps, ts_cpp, cdr);
  check_truncated(*c.fastrtps, ts_c, cdr);

  Bytes bad_header = cdr;
  bad_header[1] = byte(7);  // CDR2_LE
  T ignored;
  EXPECT_ANY_THROW(
    cpp.fastrtps->deserialize(
      &ignored, bad_header.data(), bad_header.size(), SampleOrKey::Sample));
}

template<typename T>
void check_messages(
  TypeSupport ts_c, const std::vector<std::shared_ptr<T>> & messages, bool same_format = true)
{
  ASSERT_FALSE(messages.empty());
  for (const auto & message : messages) {
    check_message(ts_c, *message, same_format);
  }
}

template<typename T>
void check_keys(TypeSupport ts_c, const std::vector<std::shared_ptr<T>> & messages)
{
  auto ts_cpp = rosidl_typesupport_cpp::get_message_type_support_handle<T>();
  const Serializers cpp(ts_cpp);
  const Serializers c(ts_c);
  EXPECT_TRUE(rmw_cyclonedds_cpp::make_type_info(ts_cpp).has_keys);
  EXPECT_TRUE(rmw_cyclonedds_cpp::make_type_info(ts_c).has_keys);

  for (const auto & message : messages) {
    const Bytes key = serialize(*cpp.fastrtps, message.get(), SampleOrKey::Key);
    ASSERT_GT(key.size(), 4u);
    EXPECT_EQ(serialize(*cpp.legacy, message.get(), SampleOrKey::Key), key);
    const Bytes key_be =
      cpp.fastrtps->extract_key_be(key.data(), key.size(), SampleOrKey::Key);
    EXPECT_NE(key, key_be);

    // cyclone rounds up the size of its data to a multiple of 4
    Bytes padded_key = key;
    padded_key.resize((key.size() + 3) / 4 * 4);

    const Bytes cdr = serialize(*cpp.fastrtps, message.get());
    const Bytes cdr_be = serialize_be(*message);
    for (auto serializer :
      {cpp.fastrtps.get(), c.fastrtps.get(), cpp.legacy.get(), c.legacy.get()})
    {
      EXPECT_EQ(key, serializer->extract_key(cdr.data(), cdr.size(), SampleOrKey::Sample));
      EXPECT_EQ(key, serializer->extract_key(cdr_be.data(), cdr_be.size(), SampleOrKey::Sample));
      EXPECT_EQ(key, serializer->extract_key(key.data(), key.size(), SampleOrKey::Key));
      EXPECT_EQ(key, serializer->extract_key(key_be.data(), key_be.size(), SampleOrKey::Key));
      EXPECT_EQ(
        key, serializer->extract_key(padded_key.data(), padded_key.size(), SampleOrKey::Key));
      EXPECT_EQ(key_be, serializer->extract_key_be(key.data(), key.size(), SampleOrKey::Key));
      EXPECT_EQ(
        key_be, serializer->extract_key_be(cdr.data(), cdr.size(), SampleOrKey::Sample));
    }

    // a message deserialized from a key has the same key
    T from_key;
    cpp.fastrtps->deserialize(&from_key, key.data(), key.size(), SampleOrKey::Key);
    EXPECT_EQ(key, serialize(*cpp.fastrtps, &from_key, SampleOrKey::Key));

    for (size_t size = 0; size < key.size(); size++) {
      const Bytes truncated(key.begin(), key.begin() + size);
      EXPECT_ANY_THROW(
        cpp.fastrtps->extract_key(truncated.data(), size, SampleOrKey::Key)) << size;
    }
  }
}

}  // namespace

#define TEST_MESSAGE(name, fixture) \
  TEST(TestCdrSerializer, name) { \
    check_messages(C_TYPE_SUPPORT(test_msgs, name), get_messages_ ## fixture()); \
  }

TEST_MESSAGE(Empty, empty)
TEST_MESSAGE(BasicTypes, basic_types)
TEST_MESSAGE(Constants, constants)
TEST_MESSAGE(Defaults, defaults)
TEST_MESSAGE(Strings, strings)
TEST_MESSAGE(Arrays, arrays)
TEST_MESSAGE(UnboundedSequences, unbounded_sequences)
TEST_MESSAGE(BoundedPlainSequences, bounded_plain_sequences)
TEST_MESSAGE(BoundedSequences, bounded_sequences)
TEST_MESSAGE(MultiNested, multi_nested)
TEST_MESSAGE(Nested, nested)
TEST_MESSAGE(Builtins, builtins)
TEST_MESSAGE(KeyedLong, keyed_long)
TEST_MESSAGE(KeyedString, keyed_string)
TEST_MESSAGE(NonKeyedWithNestedKey, non_keyed_with_nested_key)
TEST_MESSAGE(ComplexNestedKey, complex_nested_key)

// The only type for which the formats differ
TEST(TestCdrSerializer, WStrings) {
  check_messages(C_TYPE_SUPPORT(test_msgs, WStrings), get_messages_wstrings(), false);
}

TEST(TestCdrSerializer, keys) {
  check_keys(C_TYPE_SUPPORT(test_msgs, KeyedLong), get_messages_keyed_long());
  check_keys(C_TYPE_SUPPORT(test_msgs, KeyedString), get_messages_keyed_string());
  check_keys(C_TYPE_SUPPORT(test_msgs, ComplexNestedKey), get_messages_complex_nested_key());
}

TEST(TestCdrSerializer, max_serialized_key_size) {
  using rosidl_typesupport_cpp::get_message_type_support_handle;
  const Serializers keyed_long(get_message_type_support_handle<test_msgs::msg::KeyedLong>());
  EXPECT_EQ(8u, keyed_long.fastrtps->get_max_serialized_key_size());
  EXPECT_EQ(8u, keyed_long.legacy->get_max_serialized_key_size());
  const Serializers keyed_string(get_message_type_support_handle<test_msgs::msg::KeyedString>());
  EXPECT_EQ(SIZE_MAX, keyed_string.fastrtps->get_max_serialized_key_size());
  EXPECT_EQ(SIZE_MAX, keyed_string.legacy->get_max_serialized_key_size());
}

TEST(TestCdrSerializer, not_keyed) {
  auto ts =
    rosidl_typesupport_cpp::get_message_type_support_handle<test_msgs::msg::BasicTypes>();
  const Serializers serializers(ts);
  EXPECT_FALSE(rmw_cyclonedds_cpp::make_type_info(ts).has_keys);
  test_msgs::msg::BasicTypes message;
  const Bytes cdr = serialize(*serializers.fastrtps, &message);
  EXPECT_TRUE(
    serializers.fastrtps->extract_key(cdr.data(), cdr.size(), SampleOrKey::Sample).empty());
}

TEST(TestCdrSerializer, self_contained) {
  using rosidl_typesupport_cpp::get_message_type_support_handle;
  using rmw_cyclonedds_cpp::make_type_info;
  EXPECT_TRUE(
    make_type_info(
      get_message_type_support_handle<test_msgs::msg::BasicTypes>()).is_self_contained);
  EXPECT_TRUE(
    make_type_info(get_message_type_support_handle<test_msgs::msg::Nested>()).is_self_contained);
  EXPECT_FALSE(
    make_type_info(get_message_type_support_handle<test_msgs::msg::Strings>()).is_self_contained);
  // has arrays of strings
  EXPECT_FALSE(
    make_type_info(get_message_type_support_handle<test_msgs::msg::Arrays>()).is_self_contained);
  EXPECT_FALSE(
    make_type_info(
      get_message_type_support_handle<test_msgs::msg::BoundedPlainSequences>()).is_self_contained);
}

TEST(TestCdrSerializer, PointCloud2) {
  sensor_msgs::msg::PointCloud2 message;
  message.header.frame_id = "lidar";
  message.fields.resize(3);
  message.fields[0].name = "x";
  message.fields[1].name = "yy";
  message.fields[2].name = "zzz";
  message.width = 1001;
  message.height = 1;
  message.point_step = 13;
  message.data.resize(13013);
  for (size_t i = 0; i < message.data.size(); i++) {
    message.data[i] = static_cast<uint8_t>(i);
  }
  message.is_dense = true;
  check_message(C_TYPE_SUPPORT(sensor_msgs, PointCloud2), message);
}

// Has sequences of messages that are copied at once
TEST(TestCdrSerializer, MultiDOFJointState) {
  sensor_msgs::msg::MultiDOFJointState message;
  // vary the alignment of the sequences
  for (size_t length = 0; length < 9; length++) {
    message.header.frame_id = std::string(length, 'x');
    message.joint_names.assign(length, "joint");
    message.transforms.resize(length);
    message.twist.resize(length + 1);
    message.wrench.resize(2);
    double value = 0.1;
    for (auto & transform : message.transforms) {
      transform.translation.x = value++;
      transform.translation.z = value++;
      transform.rotation.x = value++;
      transform.rotation.w = value++;
    }
    for (auto & twist : message.twist) {
      twist.linear.x = value++;
      twist.angular.z = value++;
    }
    message.wrench[1].torque.y = value;
    check_message(C_TYPE_SUPPORT(sensor_msgs, MultiDOFJointState), message);
  }
}

TEST(TestCdrSerializer, large_image) {
  sensor_msgs::msg::Image message;
  message.encoding = "rgb8";
  message.data.resize(100 * 1024 * 1024 + 1, 0x5a);
  const Serializers serializers(
    rosidl_typesupport_cpp::get_message_type_support_handle<sensor_msgs::msg::Image>());
  const Bytes cdr = serialize(*serializers.fastrtps, &message);
  EXPECT_TRUE(cdr == serialize(*serializers.legacy, &message));
  sensor_msgs::msg::Image actual;
  serializers.fastrtps->deserialize(&actual, cdr.data(), cdr.size(), SampleOrKey::Sample);
  EXPECT_TRUE(message == actual);
}

TEST(TestCdrSerializer, service_request) {
  using Request = test_msgs::srv::BasicTypes::Request;
  const Serializers serializers(
    rosidl_typesupport_cpp::get_message_type_support_handle<Request>(), SampleOrRequest::Request);
  for (const auto & service : get_services_basic_types()) {
    cdds_request_wrapper_t request;
    request.header.guid = 0x0123456789abcdef;
    request.header.seq = -42;
    request.data = service.first.get();
    const Bytes cdr = serialize(*serializers.fastrtps, &request);
    EXPECT_EQ(serialize(*serializers.legacy, &request), cdr);

    for (auto serializer : {serializers.fastrtps.get(), serializers.legacy.get()}) {
      Request actual;
      cdds_request_wrapper_t actual_wrapper{{0, 0}, &actual};
      serializer->deserialize(&actual_wrapper, cdr.data(), cdr.size(), SampleOrKey::Sample);
      EXPECT_EQ(request.header.guid, actual_wrapper.header.guid);
      EXPECT_EQ(request.header.seq, actual_wrapper.header.seq);
      EXPECT_EQ(*service.first, actual);
    }
  }
}

TEST(TestCdrSerializer, buffer_too_small) {
  const Serializers serializers(
    rosidl_typesupport_cpp::get_message_type_support_handle<test_msgs::msg::BasicTypes>());
  test_msgs::msg::BasicTypes message;
  Bytes cdr(serializers.fastrtps->get_serialized_size(&message, SampleOrKey::Sample) - 1);
  EXPECT_ANY_THROW(
    serializers.fastrtps->serialize(cdr.data(), cdr.size(), &message, SampleOrKey::Sample));
}
