#include "primer/hyperloglog_presto.h"

namespace bustub {

/** @brief Parameterized constructor. */
template <typename KeyType>
HyperLogLogPresto<KeyType>::HyperLogLogPresto(int16_t n_leading_bits) : cardinality_(0) {
  n_leading_bits_ = n_leading_bits > 0 ? n_leading_bits : 0;
  dense_bucket_.resize(1 << n_leading_bits_, 0);
}

/** @brief Element is added for HLL calculation. */
template <typename KeyType>
auto HyperLogLogPresto<KeyType>::AddElem(KeyType val) -> void {
  hash_t hash = CalculateHash(val);
  auto bits = std::bitset<BITSET_CAPACITY>(hash);
  uint64_t index = bits.to_ullong() >> (BITSET_CAPACITY - n_leading_bits_);
  uint64_t count = 0;
  for (int64_t i = 0; i < BITSET_CAPACITY - n_leading_bits_; ++i) {
    if (bits[i]) {
      break;
    }
    count++;
  }
  index = std::min(index, static_cast<uint64_t>(dense_bucket_.size() - 1));
  // Update dense bucket
  std::bitset<DENSE_BUCKET_SIZE> lsb = count & 0x0F;
  std::bitset<OVERFLOW_BUCKET_SIZE> msb = count >> DENSE_BUCKET_SIZE;

  if (overflow_bucket_.count(index) != 0U) {
    // Overflow bucket exists, compare full values
    uint64_t current_full_value =
        (overflow_bucket_[index].to_ulong() << DENSE_BUCKET_SIZE) + dense_bucket_[index].to_ulong();
    if (count > current_full_value) {
      if (count > 15) {
        overflow_bucket_[index] = msb;
        dense_bucket_[index] = lsb;
      } else {
        overflow_bucket_.erase(index);
        dense_bucket_[index] = lsb;
      }
    }
  } else {
    // No overflow bucket exists
    if (count > 15) {
      overflow_bucket_[index] = msb;
      dense_bucket_[index] = lsb;
    } else if (dense_bucket_[index].to_ulong() < lsb.to_ulong()) {
      dense_bucket_[index] = lsb;
    }
  }
}

/** @brief Function to compute cardinality. */
template <typename KeyType>
auto HyperLogLogPresto<KeyType>::ComputeCardinality() -> void {
  double sum = 0.0;
  for (size_t i = 0; i < dense_bucket_.size(); ++i) {
    const auto &bucket = dense_bucket_[i];
    if (overflow_bucket_.count(i) != 0U) {
      sum += 1.0 / std::pow(2, ((overflow_bucket_[i].to_ulong() << DENSE_BUCKET_SIZE) + bucket.to_ulong()));
    } else {
      sum += 1.0 / std::pow(2, bucket.to_ulong());
    }
  }
  double estimate = CONSTANT * (dense_bucket_.size() * dense_bucket_.size()) / sum;
  cardinality_ = static_cast<size_t>(std::floor(estimate));
}

template class HyperLogLogPresto<int64_t>;
template class HyperLogLogPresto<std::string>;
}  // namespace bustub
