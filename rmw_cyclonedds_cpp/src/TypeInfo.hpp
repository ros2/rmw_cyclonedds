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
#ifndef TYPEINFO_HPP_
#define TYPEINFO_HPP_

#include <cstddef>
#include <memory>

#include "rosidl_runtime_c/message_type_support_struct.h"

namespace rmw_cyclonedds_cpp
{
enum class TypeGenerator
{
  ROSIDL_C,
  ROSIDL_Cpp,
};

/// Properties of the in-memory representation of a message, taken from introspection.
struct TypeInfo
{
  TypeGenerator generator;
  size_t size_of;
  /// Any of the top-level members is annotated with @key
  bool has_keys;
  /// The message holds no pointers, i.e. copying the bytes copies the message
  bool is_self_contained;

  /// Initialize the message in zeroed memory of at least size_of bytes
  void (* init)(const void * members, void * message);
  void (* fini)(const void * members, void * message);
  const void * members;
};

/// Throws std::runtime_error if no introspection type support is available.
TypeInfo make_type_info(const rosidl_message_type_support_t * type_supports);

/// Owns an initialized message of a type only known at runtime.
class ScopedMessage
{
public:
  explicit ScopedMessage(const TypeInfo & type_info);
  ~ScopedMessage();
  ScopedMessage(const ScopedMessage &) = delete;
  ScopedMessage & operator=(const ScopedMessage &) = delete;

  void * get() {return m_storage.get();}

private:
  const TypeInfo & m_type_info;
  std::unique_ptr<unsigned char[]> m_storage;
};
}  // namespace rmw_cyclonedds_cpp

#endif  // TYPEINFO_HPP_
