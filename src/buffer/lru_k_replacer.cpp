//===----------------------------------------------------------------------===//
//
//                         BusTub
//
// lru_k_replacer.cpp
//
// Identification: src/buffer/lru_k_replacer.cpp
//
// Copyright (c) 2015-2022, Carnegie Mellon University Database Group
//
//===----------------------------------------------------------------------===//

#include "buffer/lru_k_replacer.h"
#include <algorithm>
#include "common/exception.h"

namespace bustub {

LRUKReplacer::LRUKReplacer(size_t num_frames, size_t k) : replacer_size_(num_frames), k_(k) {}

auto LRUKReplacer::Evict() -> std::optional<frame_id_t> {
  std::scoped_lock lock(latch_);

  // First try to evict from inf_list_ (frames with less than k accesses)
  // inf_list_ is ordered by earliest timestamp, so check from front to back
  for (auto it = inf_list_.begin(); it != inf_list_.end(); ++it) {
    if (it->is_evictable_) {
      frame_id_t fid = it->fid_;
      inf_list_.erase(it);
      node_store_.erase(fid);
      curr_size_--;
      return fid;
    }
  }

  // If no frame in inf_list_ can be evicted, try lru_list_
  // Find the frame with largest backward k-distance (smallest k_ value)
  auto victim_iter = lru_list_.end();
  size_t min_k_timestamp = SIZE_MAX;

  for (auto it = lru_list_.begin(); it != lru_list_.end(); ++it) {
    if (it->is_evictable_ && it->k_ < min_k_timestamp) {
      min_k_timestamp = it->k_;
      victim_iter = it;
    }
  }

  if (victim_iter != lru_list_.end()) {
    frame_id_t fid = victim_iter->fid_;
    lru_list_.erase(victim_iter);
    node_store_.erase(fid);
    curr_size_--;
    return fid;
  }

  return std::nullopt;
}

void LRUKReplacer::RecordAccess(frame_id_t frame_id, [[maybe_unused]] AccessType access_type) {
  std::scoped_lock lock(latch_);

  auto iter = node_store_.find(frame_id);
  if (iter != node_store_.end()) {
    auto iter_node = iter->second;

    if (iter_node->history_.size() == k_ - 1) {
      // Moving from inf_list_ to lru_list_
      iter_node->history_.push_front(current_timestamp_++);
      iter_node->k_ = iter_node->history_.back();
      lru_list_.splice(lru_list_.end(), inf_list_, iter_node);  // Add to end of lru_list_

    } else if (iter_node->history_.size() == k_) {
      // Already in lru_list_, update history and k_
      iter_node->history_.push_front(current_timestamp_++);
      iter_node->history_.pop_back();
      iter_node->k_ = iter_node->history_.back();
      // No need to move position, eviction will still find the right victim

    } else {
      // Still in inf_list_, just update history (position doesn't change)
      iter_node->history_.push_front(current_timestamp_++);
    }
    return;
  }

  // New frame - add to end of inf_list_ (will have latest timestamp, so should be last to evict)
  BUSTUB_ASSERT(curr_size_ < replacer_size_, "Replacer size exceeded");
  inf_list_.emplace_back(frame_id);
  inf_list_.back().history_.push_front(current_timestamp_++);
  node_store_[frame_id] = std::prev(inf_list_.end());
}

void LRUKReplacer::SetEvictable(frame_id_t frame_id, bool set_evictable) {
  std::scoped_lock lock(latch_);

  auto iter = node_store_.find(frame_id);
  if (iter == node_store_.end()) {
    return;  // Frame not found, nothing to do
  }
  auto iter_node = iter->second;
  if (set_evictable && !iter_node->is_evictable_) {
    iter_node->is_evictable_ = true;
    curr_size_++;
  } else if (!set_evictable && iter_node->is_evictable_) {
    iter_node->is_evictable_ = false;
    curr_size_--;
  }
}

void LRUKReplacer::Remove(frame_id_t frame_id) {
  std::scoped_lock lock(latch_);

  auto iter = node_store_.find(frame_id);
  if (iter == node_store_.end()) {
    return;  // Frame not found, nothing to remove
  }
  auto iter_node = iter->second;
  if (iter_node->is_evictable_) {
    curr_size_--;
  }
  node_store_.erase(iter);
  if (iter_node->history_.size() < k_) {
    inf_list_.erase(iter_node);
  } else {
    lru_list_.erase(iter_node);
  }
}

auto LRUKReplacer::Size() -> size_t {
  std::scoped_lock lock(latch_);
  return curr_size_;
}

}  // namespace bustub
