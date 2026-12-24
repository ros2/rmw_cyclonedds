// Copyright 2026 Brennand Pierce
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

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "rcutils/allocator.h"
#include "rcutils/strdup.h"
#include "rmw/rmw.h"

namespace
{

constexpr size_t kGuardConditionsPerSet = 64;
constexpr size_t kIterations = 2000;

struct GuardConditionSet
{
  std::vector<rmw_guard_condition_t *> gcs;
};

class TestWaitsetCache : public ::testing::Test
{
protected:
  void SetUp() override
  {
    init_options_ = rmw_get_zero_initialized_init_options();
    ASSERT_EQ(RMW_RET_OK, rmw_init_options_init(&init_options_, rcutils_get_default_allocator()));
    init_options_.enclave = rcutils_strdup("/", rcutils_get_default_allocator());
    ASSERT_NE(nullptr, init_options_.enclave);
    context_ = rmw_get_zero_initialized_context();
    ASSERT_EQ(RMW_RET_OK, rmw_init(&init_options_, &context_));
  }

  void TearDown() override
  {
    EXPECT_EQ(RMW_RET_OK, rmw_shutdown(&context_));
    EXPECT_EQ(RMW_RET_OK, rmw_context_fini(&context_));
    EXPECT_EQ(RMW_RET_OK, rmw_init_options_fini(&init_options_));
  }

  std::unique_ptr<GuardConditionSet> make_set()
  {
    auto set = std::make_unique<GuardConditionSet>();
    for (size_t i = 0; i < kGuardConditionsPerSet; i++) {
      rmw_guard_condition_t * gc = rmw_create_guard_condition(&context_);
      if (gc == nullptr) {
        for (auto x : set->gcs) {
          rmw_destroy_guard_condition(x);
        }
        return nullptr;
      }
      set->gcs.push_back(gc);
    }
    return set;
  }

  rmw_init_options_t init_options_;
  rmw_context_t context_;
};

}  // namespace

// One thread keeps calling rmw_wait, each time on the latest set of guard conditions, while
// another thread replaces that set and destroys the previous one as soon as the waiting thread
// no longer uses it. The previous set is then still in the wait set's cache, and may be
// destroyed while the waiting thread is in rmw_wait with the new set: rmw_wait must not touch
// the destroyed guard conditions, and the new set must be attached properly.
//
// Reading a destroyed guard condition usually goes unnoticed, so this test reliably detects that
// only when built with AddressSanitizer (as a heap-use-after-free in waitset_detach).
TEST_F(TestWaitsetCache, destroy_cached_entity_while_waiting) {
  rmw_wait_set_t * wait_set = rmw_create_wait_set(&context_, 0);
  ASSERT_NE(nullptr, wait_set);

  std::mutex mutex;
  GuardConditionSet * current = nullptr;
  GuardConditionSet * in_use = nullptr;
  std::atomic<bool> done{false};
  std::atomic<size_t> failures{0};

  std::unique_ptr<GuardConditionSet> owned = make_set();
  ASSERT_NE(nullptr, owned);
  current = owned.get();

  std::thread waiter([&]() {
      std::vector<void *> storage;
      while (!done) {
        GuardConditionSet * set;
        {
          std::lock_guard<std::mutex> lock(mutex);
          set = current;
          in_use = set;
        }
        // Trigger one guard condition, so rmw_wait returning anything but OK means the set was
        // not attached correctly.
        if (rmw_trigger_guard_condition(set->gcs[0]) != RMW_RET_OK) {
          failures++;
        }
        storage.clear();
        for (auto gc : set->gcs) {
          storage.push_back(gc->data);
        }
        rmw_guard_conditions_t gcs;
        gcs.guard_condition_count = storage.size();
        gcs.guard_conditions = storage.data();
        rmw_time_t timeout = {1, 0};
        if (rmw_wait(nullptr, &gcs, nullptr, nullptr, nullptr, wait_set, &timeout) != RMW_RET_OK) {
          failures++;
        }
        {
          std::lock_guard<std::mutex> lock(mutex);
          in_use = nullptr;
        }
      }
    });

  for (size_t i = 0; i < kIterations && failures == 0; i++) {
    std::unique_ptr<GuardConditionSet> next = make_set();
    if (next == nullptr) {
      ADD_FAILURE() << "failed to create guard conditions";
      break;
    }
    std::unique_ptr<GuardConditionSet> previous = std::move(owned);
    {
      std::lock_guard<std::mutex> lock(mutex);
      current = next.get();
    }
    owned = std::move(next);
    // Wait until the waiting thread no longer uses the previous set; it may well still be in
    // the wait set's cache.
    while (true) {
      {
        std::lock_guard<std::mutex> lock(mutex);
        if (in_use != previous.get()) {
          break;
        }
      }
      std::this_thread::yield();
    }
    for (auto gc : previous->gcs) {
      EXPECT_EQ(RMW_RET_OK, rmw_destroy_guard_condition(gc));
    }
  }

  done = true;
  waiter.join();
  EXPECT_EQ(0u, failures.load());

  EXPECT_EQ(RMW_RET_OK, rmw_destroy_wait_set(wait_set));
  for (auto gc : owned->gcs) {
    EXPECT_EQ(RMW_RET_OK, rmw_destroy_guard_condition(gc));
  }
}
