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
#include "TypeInfo.hpp"

#include <memory>
#include <stdexcept>
#include <string>

#include "rcutils/error_handling.h"
#include "rosidl_runtime_c/message_initialization.h"
#include "rosidl_runtime_cpp/message_initialization.hpp"
#include "rosidl_typesupport_introspection_c/identifier.h"
#include "rosidl_typesupport_introspection_c/message_introspection.h"
#include "rosidl_typesupport_introspection_cpp/field_types.hpp"
#include "rosidl_typesupport_introspection_cpp/identifier.hpp"
#include "rosidl_typesupport_introspection_cpp/message_introspection.hpp"

namespace rmw_cyclonedds_cpp
{
using MembersC = rosidl_typesupport_introspection_c__MessageMembers;
using MembersCpp = rosidl_typesupport_introspection_cpp::MessageMembers;

template<typename Members>
static bool is_self_contained(const Members & members)
{
  for (uint32_t i = 0; i < members.member_count_; i++) {
    const auto & member = members.members_[i];
    if (member.is_array_ && (member.array_size_ == 0 || member.is_upper_bound_)) {
      return false;
    }
    // the type ids are shared between C and C++
    switch (member.type_id_) {
      case rosidl_typesupport_introspection_cpp::ROS_TYPE_STRING:
      case rosidl_typesupport_introspection_cpp::ROS_TYPE_WSTRING:
        return false;
      case rosidl_typesupport_introspection_cpp::ROS_TYPE_MESSAGE:
        if (!is_self_contained(*static_cast<const Members *>(member.members_->data))) {
          return false;
        }
        break;
      default:
        break;
    }
  }
  return true;
}

template<typename Members>
static bool has_keys(const Members & members)
{
  for (uint32_t i = 0; i < members.member_count_; i++) {
    if (members.members_[i].is_key_) {
      return true;
    }
  }
  return false;
}

static void init_message(const MembersC & members, void * message)
{
  members.init_function(message, ROSIDL_RUNTIME_C_MSG_INIT_ZERO);
}

static void init_message(const MembersCpp & members, void * message)
{
  members.init_function(message, rosidl_runtime_cpp::MessageInitialization::ZERO);
}

template<typename Members>
static TypeInfo make_type_info(TypeGenerator generator, const void * untyped_members)
{
  const auto & members = *static_cast<const Members *>(untyped_members);
  TypeInfo info;
  info.generator = generator;
  info.size_of = members.size_of_;
  info.has_keys = has_keys(members);
  info.is_self_contained = is_self_contained(members);
  info.init = [](const void * m, void * message) {
      init_message(*static_cast<const Members *>(m), message);
    };
  info.fini = [](const void * m, void * message) {
      static_cast<const Members *>(m)->fini_function(message);
    };
  info.members = untyped_members;
  return info;
}

TypeInfo make_type_info(const rosidl_message_type_support_t * type_supports)
{
  if (auto ts = get_message_typesupport_handle(
      type_supports, rosidl_typesupport_introspection_c__identifier))
  {
    return make_type_info<MembersC>(TypeGenerator::ROSIDL_C, ts->data);
  }
  const rcutils_error_string_t error_c = rcutils_get_error_string();
  rcutils_reset_error();

  if (auto ts = get_message_typesupport_handle(
      type_supports, rosidl_typesupport_introspection_cpp::typesupport_identifier))
  {
    return make_type_info<MembersCpp>(TypeGenerator::ROSIDL_Cpp, ts->data);
  }
  const rcutils_error_string_t error_cpp = rcutils_get_error_string();
  rcutils_reset_error();

  throw std::runtime_error(
          std::string("introspection type support not available. Got:\n    ") +
          error_c.str + "\n    " + error_cpp.str + "\nwhile fetching it");
}

ScopedMessage::ScopedMessage(const TypeInfo & type_info)
: m_type_info(type_info),
  m_storage(new unsigned char[type_info.size_of]())
{
  m_type_info.init(m_type_info.members, m_storage.get());
}

ScopedMessage::~ScopedMessage()
{
  m_type_info.fini(m_type_info.members, m_storage.get());
}
}  // namespace rmw_cyclonedds_cpp
