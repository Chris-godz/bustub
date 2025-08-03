#include "primer/hyperloglog.h"

namespace bustub {

/** @brief Parameterized constructor. */
template <typename KeyType>
HyperLogLog<KeyType>::HyperLogLog(int16_t n_bits) : cardinality_(0), n_bits_(n_bits) {
  n_bits_ = n_bits > 0 ? n_bits : 0;
  registers_.resize(1 << n_bits_, 0);
}

/**
 * @brief Function that computes binary.
 *
 * @param[in] hash
 * @returns binary of a given hash
 */
template <typename KeyType>
auto HyperLogLog<KeyType>::ComputeBinary(const hash_t &hash) const -> std::bitset<BITSET_CAPACITY> {
  std::bitset<BITSET_CAPACITY> bits(hash);
  return bits;
}

/**
 * @brief Function that computes leading zeros.
 *
 * @param[in] bset - binary values of a given bitset
 * @returns leading zeros of given binary set
 */
template <typename KeyType>
auto HyperLogLog<KeyType>::PositionOfLeftmostOne(const std::bitset<BITSET_CAPACITY> &bset) const -> uint64_t {
  uint64_t count = 0;
  for (int64_t i = BITSET_CAPACITY - n_bits_ - 1; i >= 0; --i) {
    if (bset[i]) {
      break;
    }
    count++;
  }
  return count + 1;
}

/**
 * @brief Adds a value into the HyperLogLog.
 *
 * @param[in] val - value that's added into hyperloglog
 */
template <typename KeyType>
auto HyperLogLog<KeyType>::AddElem(KeyType val) -> void {
  hash_t hash = CalculateHash(val);
  std::bitset<BITSET_CAPACITY> bits = ComputeBinary(hash);
  uint64_t index = (bits >> (BITSET_CAPACITY - n_bits_)).to_ulong();
  index = std::min(index, static_cast<uint64_t>(registers_.size() - 1));
  uint64_t num = PositionOfLeftmostOne(bits);
  registers_[index] = std::max(registers_[index], num);
}

/**
 * @brief Function that computes cardinality.
 */
template <typename KeyType>
auto HyperLogLog<KeyType>::ComputeCardinality() -> void {
  double sum = 0.0;
  for (const auto &reg : registers_) {
    sum += 1.0 / (1 << reg);
  }

  double estimate = CONSTANT * (registers_.size() * registers_.size()) / sum;
  cardinality_ = static_cast<size_t>(std::floor(estimate));
}

template class HyperLogLog<int64_t>;
template class HyperLogLog<std::string>;

}  // namespace bustub
