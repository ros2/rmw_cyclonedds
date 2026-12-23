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
#ifndef IDENTIFIER_HPP_
#define IDENTIFIER_HPP_

// Name of this RMW implementation, also used as logger name. The sources are built once per
// serializer, the build system defines the name. It must match the name of the library, because
// that is what users put in RMW_IMPLEMENTATION and what rcl compares it to.
extern const char * const eclipse_cyclonedds_identifier;

#endif  // IDENTIFIER_HPP_
