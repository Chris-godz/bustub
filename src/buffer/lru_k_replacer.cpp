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

  if (!inf_list_.empty()) {
    // reverse iterate through inf_list_ to find the first evictable frame
    for (auto it = inf_list_.rbegin(); it != inf_list_.rend(); ++it) {
      if (it->is_evictable_) {
        frame_id_t fid = it->fid_;
        inf_list_.erase(std::next(it).base());
        node_store_.erase(fid);
        curr_size_--;
        return fid;
      }
    }
  } else if (!lru_list_.empty()) {
    // iterate through lru_list_ to find the LRU-K node with the largest backward k-distance
    auto min_iter = lru_list_.begin();
    for (auto it = lru_list_.begin(); it != lru_list_.end(); ++it) {
      if (it->k_ < min_iter->k_ && it->is_evictable_) {
        min_iter = it;
      }
    }
    if (min_iter->is_evictable_) {
      frame_id_t fid = min_iter->fid_;
      lru_list_.erase(min_iter);
      node_store_.erase(fid);
      curr_size_--;
      return fid;
    }
  }
  return std::nullopt;
}

void LRUKReplacer::RecordAccess(frame_id_t frame_id, [[maybe_unused]] AccessType access_type) {
  std::scoped_lock lock(latch_);

  auto iter = node_store_.find(frame_id);
  if (iter != node_store_.end()) {
    auto iter_node = iter->second;
    if (iter_node->history_.size() == k_ - 1) {
      iter_node->history_.push_front(current_timestamp_++);
      iter_node->k_ = iter_node->history_.back();
      lru_list_.splice(lru_list_.begin(), inf_list_, iter_node);
    } else if (iter_node->history_.size() == k_) {
      iter_node->history_.push_front(current_timestamp_++);
      iter_node->history_.pop_back();
      iter_node->k_ = iter_node->history_.back();
    } else {
      iter_node->history_.push_front(current_timestamp_++);
      inf_list_.splice(inf_list_.begin(), inf_list_, iter_node);
    }
    return;
  }
  BUSTUB_ASSERT(curr_size_ < replacer_size_, "Replacer size exceeded");
  inf_list_.emplace_front(frame_id);
  inf_list_.front().history_.push_front(current_timestamp_++);
  node_store_[frame_id] = inf_list_.begin();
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
