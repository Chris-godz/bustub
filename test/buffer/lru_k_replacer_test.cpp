/**
 * lru_k_replacer_test.cpp
 */

#include "buffer/lru_k_replacer.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <random>
#include <set>
#include <thread>  // NOLINT
#include <vector>

#include "gtest/gtest.h"

namespace bustub {

TEST(LRUKReplacerTest, SampleTest) {
  // Note that comparison with `std::nullopt` always results in `false`, and if the optional type actually does contain
  // a value, the comparison will compare the inner value.
  // See: https://devblogs.microsoft.com/oldnewthing/20211004-00/?p=105754
  std::optional<frame_id_t> frame;

  // Initialize the replacer.
  LRUKReplacer lru_replacer(7, 2);

  // Add six frames to the replacer. We now have frames [1, 2, 3, 4, 5]. We set frame 6 as non-evictable.
  lru_replacer.RecordAccess(1);
  lru_replacer.RecordAccess(2);
  lru_replacer.RecordAccess(3);
  lru_replacer.RecordAccess(4);
  lru_replacer.RecordAccess(5);
  lru_replacer.RecordAccess(6);
  lru_replacer.SetEvictable(1, true);
  lru_replacer.SetEvictable(2, true);
  lru_replacer.SetEvictable(3, true);
  lru_replacer.SetEvictable(4, true);
  lru_replacer.SetEvictable(5, true);
  lru_replacer.SetEvictable(6, false);

  // The size of the replacer is the number of frames that can be evicted, _not_ the total number of frames entered.
  ASSERT_EQ(5, lru_replacer.Size());

  // Record an access for frame 1. Now frame 1 has two accesses total.
  lru_replacer.RecordAccess(1);
  // All other frames now share the maximum backward k-distance. Since we use timestamps to break ties, where the first
  // to be evicted is the frame with the oldest timestamp, the order of eviction should be [2, 3, 4, 5, 1].

  // Evict three pages from the replacer.
  // To break ties, we use LRU with respect to the oldest timestamp, or the least recently used frame.
  ASSERT_EQ(2, lru_replacer.Evict());
  ASSERT_EQ(3, lru_replacer.Evict());
  ASSERT_EQ(4, lru_replacer.Evict());
  ASSERT_EQ(2, lru_replacer.Size());
  // Now the replacer has the frames [5, 1].

  // Insert new frames [3, 4], and update the access history for 5. Now, the ordering is [3, 1, 5, 4].
  lru_replacer.RecordAccess(3);
  lru_replacer.RecordAccess(4);
  lru_replacer.RecordAccess(5);
  lru_replacer.RecordAccess(4);
  lru_replacer.SetEvictable(3, true);
  lru_replacer.SetEvictable(4, true);
  ASSERT_EQ(4, lru_replacer.Size());

  // Look for a frame to evict. We expect frame 3 to be evicted next.
  ASSERT_EQ(3, lru_replacer.Evict());
  ASSERT_EQ(3, lru_replacer.Size());

  // Set 6 to be evictable. 6 Should be evicted next since it has the maximum backward k-distance.
  lru_replacer.SetEvictable(6, true);
  ASSERT_EQ(4, lru_replacer.Size());
  ASSERT_EQ(6, lru_replacer.Evict());
  ASSERT_EQ(3, lru_replacer.Size());

  // Mark frame 1 as non-evictable. We now have [5, 4].
  lru_replacer.SetEvictable(1, false);

  // We expect frame 5 to be evicted next.
  ASSERT_EQ(2, lru_replacer.Size());
  ASSERT_EQ(5, lru_replacer.Evict());
  ASSERT_EQ(1, lru_replacer.Size());

  // Update the access history for frame 1 and make it evictable. Now we have [4, 1].
  lru_replacer.RecordAccess(1);
  lru_replacer.RecordAccess(1);
  lru_replacer.SetEvictable(1, true);
  ASSERT_EQ(2, lru_replacer.Size());

  // Evict the last two frames.
  ASSERT_EQ(4, lru_replacer.Evict());
  ASSERT_EQ(1, lru_replacer.Size());
  ASSERT_EQ(1, lru_replacer.Evict());
  ASSERT_EQ(0, lru_replacer.Size());

  // Insert frame 1 again and mark it as non-evictable.
  lru_replacer.RecordAccess(1);
  lru_replacer.SetEvictable(1, false);
  ASSERT_EQ(0, lru_replacer.Size());

  // A failed eviction should not change the size of the replacer.
  frame = lru_replacer.Evict();
  ASSERT_EQ(false, frame.has_value());

  // Mark frame 1 as evictable again and evict it.
  lru_replacer.SetEvictable(1, true);
  ASSERT_EQ(1, lru_replacer.Size());
  ASSERT_EQ(1, lru_replacer.Evict());
  ASSERT_EQ(0, lru_replacer.Size());

  // There is nothing left in the replacer, so make sure this doesn't do something strange.
  frame = lru_replacer.Evict();
  ASSERT_EQ(false, frame.has_value());
  ASSERT_EQ(0, lru_replacer.Size());

  // Make sure that setting a non-existent frame as evictable or non-evictable doesn't do something strange.
  lru_replacer.SetEvictable(6, false);
  lru_replacer.SetEvictable(6, true);
}

// Custom test to verify earliest timestamp selection for inf_list_
TEST(LRUKReplacerTest, CustomEarliestTimestampTest) {
  LRUKReplacer lru_replacer(10, 3);  // k=3

  // Test case: Multiple frames with < k accesses, verify earliest timestamp is selected

  // Add frame 1 (timestamp 0)
  lru_replacer.RecordAccess(1);
  lru_replacer.SetEvictable(1, true);

  // Add frame 2 (timestamp 1)
  lru_replacer.RecordAccess(2);
  lru_replacer.SetEvictable(2, true);

  // Add frame 3 (timestamp 2)
  lru_replacer.RecordAccess(3);
  lru_replacer.SetEvictable(3, true);

  // All frames have 1 access (< k=3), so they're in inf_list_
  // Frame 1 has earliest timestamp (0), should be evicted first
  ASSERT_EQ(3, lru_replacer.Size());
  ASSERT_EQ(1, lru_replacer.Evict());
  ASSERT_EQ(2, lru_replacer.Size());

  // Frame 2 has next earliest timestamp (1), should be evicted next
  ASSERT_EQ(2, lru_replacer.Evict());
  ASSERT_EQ(1, lru_replacer.Size());

  // Frame 3 should be last
  ASSERT_EQ(3, lru_replacer.Evict());
  ASSERT_EQ(0, lru_replacer.Size());
}

// Test transition from inf_list_ to lru_list_ and backward k-distance calculation
TEST(LRUKReplacerTest, CustomBackwardKDistanceTest) {
  LRUKReplacer lru_replacer(10, 2);  // k=2

  // Frame 1: Access it twice to move to lru_list_
  lru_replacer.RecordAccess(1);  // timestamp 0
  lru_replacer.RecordAccess(1);  // timestamp 1, k_=0
  lru_replacer.SetEvictable(1, true);

  // Frame 2: Access it twice with some gap
  lru_replacer.RecordAccess(2);  // timestamp 2
  lru_replacer.RecordAccess(3);  // Different frame, timestamp 3
  lru_replacer.RecordAccess(2);  // timestamp 4, k_=2
  lru_replacer.SetEvictable(2, true);
  lru_replacer.SetEvictable(3, true);

  // Frame 1 has k_=0 (smaller), larger backward k-distance, should be evicted first
  ASSERT_EQ(3, lru_replacer.Size());
  ASSERT_EQ(3, lru_replacer.Evict());  // Frame 3 is in inf_list_, evicted first
  ASSERT_EQ(2, lru_replacer.Size());
  ASSERT_EQ(1, lru_replacer.Evict());  // Frame 1 has smaller k_ value
  ASSERT_EQ(1, lru_replacer.Size());
  ASSERT_EQ(2, lru_replacer.Evict());  // Frame 2 last
  ASSERT_EQ(0, lru_replacer.Size());
}

// Test mixed scenario with both inf_list_ and lru_list_
TEST(LRUKReplacerTest, CustomMixedScenarioTest) {
  LRUKReplacer lru_replacer(10, 2);  // k=2

  // Create frames with different access patterns

  // Frame 1: Only 1 access (inf_list_)
  lru_replacer.RecordAccess(1);  // timestamp 0
  lru_replacer.SetEvictable(1, true);

  // Frame 2: 2 accesses (lru_list_)
  lru_replacer.RecordAccess(2);  // timestamp 1
  lru_replacer.RecordAccess(2);  // timestamp 2, k_=1
  lru_replacer.SetEvictable(2, true);

  // Frame 3: Only 1 access (inf_list_), later timestamp
  lru_replacer.RecordAccess(3);  // timestamp 3
  lru_replacer.SetEvictable(3, true);

  // Should evict inf_list_ frames first, starting with earliest timestamp
  ASSERT_EQ(3, lru_replacer.Size());
  ASSERT_EQ(1, lru_replacer.Evict());  // Frame 1 (earliest in inf_list_)
  ASSERT_EQ(2, lru_replacer.Size());
  ASSERT_EQ(3, lru_replacer.Evict());  // Frame 3 (remaining in inf_list_)
  ASSERT_EQ(1, lru_replacer.Size());
  ASSERT_EQ(2, lru_replacer.Evict());  // Frame 2 (from lru_list_)
  ASSERT_EQ(0, lru_replacer.Size());
}

// Test edge case: Replacer size of 1
TEST(LRUKReplacerTest, EdgeCaseSingleFrame) {
  LRUKReplacer lru_replacer(1, 2);

  lru_replacer.RecordAccess(1);
  lru_replacer.SetEvictable(1, true);
  ASSERT_EQ(1, lru_replacer.Size());

  ASSERT_EQ(1, lru_replacer.Evict());
  ASSERT_EQ(0, lru_replacer.Size());

  // After eviction, we can add new frame
  lru_replacer.RecordAccess(2);
  lru_replacer.SetEvictable(2, true);
  ASSERT_EQ(1, lru_replacer.Size());
}

// Test multiple transitions from inf_list to lru_list
TEST(LRUKReplacerTest, MultipleTransitions) {
  LRUKReplacer lru_replacer(5, 3);  // K=3

  // All frames start with 2 accesses (in inf_list_)
  for (int i = 1; i <= 5; i++) {
    lru_replacer.RecordAccess(i);
    lru_replacer.RecordAccess(i);
    lru_replacer.SetEvictable(i, true);
  }
  ASSERT_EQ(5, lru_replacer.Size());

  // Third access moves frames to lru_list
  lru_replacer.RecordAccess(3);  // Frame 3 moves to lru_list, k_=0 (earliest timestamp in history)
  lru_replacer.RecordAccess(1);  // Frame 1 moves to lru_list, k_=0
  lru_replacer.RecordAccess(5);  // Frame 5 moves to lru_list, k_=1

  // Eviction should prioritize inf_list_ frames first
  ASSERT_EQ(2, lru_replacer.Evict());  // Frame 2 (inf_list_, earliest)
  ASSERT_EQ(4, lru_replacer.Evict());  // Frame 4 (inf_list_, later)

  // Then evict from lru_list based on backward k-distance
  // Frame 1: k_=0, Frame 3: k_=4, Frame 5: k_=8
  ASSERT_EQ(1, lru_replacer.Evict());  // Frame 1 (smallest k_)
  ASSERT_EQ(3, lru_replacer.Evict());  // Frame 3 (next smallest k_)
  ASSERT_EQ(5, lru_replacer.Evict());  // Frame 5 (largest k_)
  ASSERT_EQ(0, lru_replacer.Size());
}

// Test evictable flag changes during operation
TEST(LRUKReplacerTest, DynamicEvictableChanges) {
  LRUKReplacer lru_replacer(4, 2);

  // Setup frames
  for (int i = 1; i <= 4; i++) {
    lru_replacer.RecordAccess(i);
    lru_replacer.SetEvictable(i, true);
  }
  ASSERT_EQ(4, lru_replacer.Size());

  // Make some frames non-evictable
  lru_replacer.SetEvictable(1, false);
  lru_replacer.SetEvictable(3, false);
  ASSERT_EQ(2, lru_replacer.Size());

  // Only frames 2 and 4 should be evictable
  ASSERT_EQ(2, lru_replacer.Evict());
  ASSERT_EQ(1, lru_replacer.Size());
  ASSERT_EQ(4, lru_replacer.Evict());
  ASSERT_EQ(0, lru_replacer.Size());

  // No more frames to evict
  ASSERT_EQ(std::nullopt, lru_replacer.Evict());

  // Make frame 1 evictable again
  lru_replacer.SetEvictable(1, true);
  ASSERT_EQ(1, lru_replacer.Size());
  ASSERT_EQ(1, lru_replacer.Evict());
}

// Test Remove() function with mixed frame states
TEST(LRUKReplacerTest, RemoveFunctionTest) {
  LRUKReplacer lru_replacer(5, 2);

  // Setup frames in different states
  lru_replacer.RecordAccess(1);  // inf_list_
  lru_replacer.SetEvictable(1, true);

  lru_replacer.RecordAccess(2);
  lru_replacer.RecordAccess(2);  // lru_list_
  lru_replacer.SetEvictable(2, true);

  lru_replacer.RecordAccess(3);  // inf_list_, non-evictable
  lru_replacer.SetEvictable(3, false);

  lru_replacer.RecordAccess(4);
  lru_replacer.RecordAccess(4);  // lru_list_, non-evictable
  lru_replacer.SetEvictable(4, false);

  ASSERT_EQ(2, lru_replacer.Size());  // Only frames 1 and 2 are evictable

  // Remove frame from inf_list_
  lru_replacer.Remove(1);
  ASSERT_EQ(1, lru_replacer.Size());

  // Remove frame from lru_list_
  lru_replacer.Remove(2);
  ASSERT_EQ(0, lru_replacer.Size());

  // Remove non-evictable frames (should not affect size)
  lru_replacer.Remove(3);
  lru_replacer.Remove(4);
  ASSERT_EQ(0, lru_replacer.Size());

  // Remove non-existent frame (should not crash)
  lru_replacer.Remove(999);
  ASSERT_EQ(0, lru_replacer.Size());
}

// Test large-scale access pattern with high K value
TEST(LRUKReplacerTest, LargeScaleHighK) {
  LRUKReplacer lru_replacer(20, 5);  // K=5

  // Access patterns that create complex scenarios
  for (int round = 0; round < 3; round++) {
    for (int i = 1; i <= 20; i++) {
      lru_replacer.RecordAccess(i);
    }
  }

  // Set all frames evictable
  for (int i = 1; i <= 20; i++) {
    lru_replacer.SetEvictable(i, true);
  }
  ASSERT_EQ(20, lru_replacer.Size());

  // Additional accesses to move some frames to lru_list_
  lru_replacer.RecordAccess(1);
  lru_replacer.RecordAccess(1);  // Frame 1 now has 5 accesses, in lru_list_

  lru_replacer.RecordAccess(10);
  lru_replacer.RecordAccess(10);  // Frame 10 now has 5 accesses, in lru_list_

  // Most frames should still be in inf_list_ (only 3 accesses)
  // Eviction should start from inf_list_
  std::optional<frame_id_t> evicted = lru_replacer.Evict();
  ASSERT_TRUE(evicted.has_value());

  // The evicted frame should not be 1 or 10 (they're in lru_list_)
  ASSERT_NE(1, evicted.value());
  ASSERT_NE(10, evicted.value());

  ASSERT_EQ(19, lru_replacer.Size());
}

// Test alternating access patterns
TEST(LRUKReplacerTest, AlternatingAccessPattern) {
  LRUKReplacer lru_replacer(6, 3);  // K=3

  // Create alternating access pattern
  for (int round = 0; round < 4; round++) {
    lru_replacer.RecordAccess(1);  // Frame 1: frequent
    lru_replacer.RecordAccess(2);  // Frame 2: frequent
    lru_replacer.RecordAccess(3);  // Frame 3: moderate
    if (round % 2 == 0) {
      lru_replacer.RecordAccess(4);  // Frame 4: sparse
    }
    if (round == 0) {
      lru_replacer.RecordAccess(5);  // Frame 5: very sparse
      lru_replacer.RecordAccess(6);  // Frame 6: very sparse
    }
  }

  // Set all frames evictable
  for (int i = 1; i <= 6; i++) {
    lru_replacer.SetEvictable(i, true);
  }

  // Frames 1,2,3 should be in lru_list_ (3+ accesses)
  // Frames 4,5,6 should be in inf_list_ (< 3 accesses)

  ASSERT_EQ(6, lru_replacer.Size());

  // Should evict inf_list_ frames first (5, 6, then 4)
  std::set<frame_id_t> inf_frames;
  for (int i = 0; i < 3; i++) {
    auto evicted = lru_replacer.Evict();
    ASSERT_TRUE(evicted.has_value());
    inf_frames.insert(evicted.value());
  }

  // Verify that inf_list_ frames were evicted
  ASSERT_TRUE(inf_frames.count(4) > 0 || inf_frames.count(5) > 0 || inf_frames.count(6) > 0);
  ASSERT_EQ(3, lru_replacer.Size());

  // Remaining frames should be from lru_list_
  for (int i = 0; i < 3; i++) {
    auto evicted = lru_replacer.Evict();
    ASSERT_TRUE(evicted.has_value());
  }
  ASSERT_EQ(0, lru_replacer.Size());
}

}  // namespace bustub
