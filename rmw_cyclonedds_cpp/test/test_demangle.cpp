// Copyright 2026 Rahul-cs50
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

#include <string>

#include "demangle.hpp"

// Any DDS application on the domain can create a topic called "rt", "rq" or "rr",
// and the graph queries demangle every discovered topic name.
TEST(TestDemangle, bare_prefix_is_not_a_ros_name)
{
  for (const std::string prefix : {"rt", "rq", "rr"}) {
    EXPECT_EQ(prefix, _demangle_if_ros_topic(prefix));
    EXPECT_EQ("", _demangle_ros_topic_from_topic(prefix));
    EXPECT_EQ("", _demangle_service_from_topic(prefix));
    EXPECT_EQ("", _demangle_service_request_from_topic(prefix));
    EXPECT_EQ("", _demangle_service_reply_from_topic(prefix));
  }
}

TEST(TestDemangle, topic)
{
  EXPECT_EQ("/chatter", _demangle_if_ros_topic("rt/chatter"));
  EXPECT_EQ("/", _demangle_if_ros_topic("rt/"));
  EXPECT_EQ("/srv", _demangle_if_ros_topic("rq/srv"));
  EXPECT_EQ("rtx/chatter", _demangle_if_ros_topic("rtx/chatter"));
  EXPECT_EQ("plain", _demangle_if_ros_topic("plain"));
  EXPECT_EQ("", _demangle_if_ros_topic(""));

  EXPECT_EQ("/chatter", _demangle_ros_topic_from_topic("rt/chatter"));
  EXPECT_EQ("/", _demangle_ros_topic_from_topic("rt/"));
  EXPECT_EQ("", _demangle_ros_topic_from_topic("rtx/chatter"));
  EXPECT_EQ("", _demangle_ros_topic_from_topic("rq/srvRequest"));
  EXPECT_EQ("", _demangle_ros_topic_from_topic("plain"));
  EXPECT_EQ("", _demangle_ros_topic_from_topic(""));
}

TEST(TestDemangle, service)
{
  EXPECT_EQ("/add", _demangle_service_from_topic("rq/addRequest"));
  EXPECT_EQ("/add", _demangle_service_from_topic("rr/addReply"));
  EXPECT_EQ("/add", _demangle_service_request_from_topic("rq/addRequest"));
  EXPECT_EQ("/add", _demangle_service_reply_from_topic("rr/addReply"));
  EXPECT_EQ("", _demangle_service_request_from_topic("rr/addReply"));
  EXPECT_EQ("", _demangle_service_from_topic("rt/chatter"));
  EXPECT_EQ("", _demangle_service_from_topic(""));
}

TEST(TestDemangle, type)
{
  EXPECT_EQ("std_msgs/msg/String", _demangle_if_ros_type("std_msgs::msg::dds_::String_"));
  EXPECT_EQ("M::S", _demangle_if_ros_type("M::S"));
  EXPECT_EQ("_", _demangle_if_ros_type("_"));
  EXPECT_EQ("", _demangle_if_ros_type(""));
}
