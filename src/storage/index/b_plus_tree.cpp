#include "storage/index/b_plus_tree.h"
#include "storage/index/b_plus_tree_debug.h"

namespace bustub {

INDEX_TEMPLATE_ARGUMENTS
BPLUSTREE_TYPE::BPlusTree(std::string name, page_id_t header_page_id, BufferPoolManager *buffer_pool_manager,
                          const KeyComparator &comparator, int leaf_max_size, int internal_max_size)
    : index_name_(std::move(name)),
      bpm_(buffer_pool_manager),
      comparator_(std::move(comparator)),
      leaf_max_size_(leaf_max_size),
      internal_max_size_(internal_max_size),
      header_page_id_(header_page_id) {
  WritePageGuard guard = bpm_->WritePage(header_page_id_);
  auto root_page = guard.AsMut<BPlusTreeHeaderPage>();
  root_page->root_page_id_ = INVALID_PAGE_ID;
}

/**
 * Helper function to decide whether current b+tree is empty
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::IsEmpty() const -> bool {
  ReadPageGuard guard = bpm_->ReadPage(header_page_id_);
  auto head_page = guard.As<BPlusTreeHeaderPage>();
  return head_page->root_page_id_ == INVALID_PAGE_ID;
}

/**
 * Binary search function for key lookup in B+ tree pages.
 * Different search strategies and return formats for internal and leaf nodes.
 * @param page The page to search in
 * @param key The key to search for
 * @return Index of the key in the array (leaf node) or index of the page_id to search next (internal node)
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::KeyBinarySearch(const BPlusTreePage *page, const KeyType &key) -> int {
  int left_bound;
  int right_bound;

  if (page->IsLeafPage()) {
    auto leaf_page = static_cast<const LeafPage *>(page);
    left_bound = 0, right_bound = leaf_page->GetSize() - 1;
    while (left_bound <= right_bound) {
      int middle_index = (left_bound + right_bound) >> 1;
      if (comparator_(key, leaf_page->KeyAt(middle_index)) == 0) {
        return middle_index;
      }
      if (comparator_(key, leaf_page->KeyAt(middle_index)) < 0) {
        right_bound = middle_index - 1;
      } else {
        left_bound = middle_index + 1;
      }
    }
  } else {
    auto internal_page = static_cast<const InternalPage *>(page);
    left_bound = 1, right_bound = internal_page->GetSize() - 1;
    int page_size = internal_page->GetSize();
    // Handle special case where key is smaller than the first key in internal node
    if (comparator_(key, internal_page->KeyAt(left_bound)) < 0) {
      return 0;
    }
    while (left_bound <= right_bound) {
      int middle_index = (left_bound + right_bound) >> 1;
      if (comparator_(internal_page->KeyAt(middle_index), key) <= 0) {
        if (middle_index + 1 >= page_size || comparator_(internal_page->KeyAt(middle_index + 1), key) > 0) {
          return middle_index;
        }
        left_bound = middle_index + 1;
      } else {
        right_bound = middle_index - 1;
      }
    }
  }

  return -1;
}

/**
 * Function to find the insertion position in a leaf page during insert operation.
 * @param page The leaf page to search in
 * @param key The key to find insertion position for
 * @return The index where the key should be inserted
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::FindInsertIndexInLeafPage(const LeafPage *page, const KeyType &key) -> int {
  int left_bound;
  int right_bound;

  left_bound = 0, right_bound = page->GetSize() - 1;
  int page_size = page->GetSize();
  if (comparator_(key, page->KeyAt(left_bound)) < 0) {
    return 0;
  }
  while (left_bound <= right_bound) {
    int middle_index = (left_bound + right_bound) >> 1;
    if (comparator_(page->KeyAt(middle_index), key) < 0) {
      if (middle_index + 1 >= page_size || comparator_(page->KeyAt(middle_index + 1), key) >= 0) {
        return middle_index + 1;
      }
      left_bound = middle_index + 1;
    } else {
      right_bound = middle_index - 1;
    }
  }

  return -1;
}

/**
 * Function to borrow a key-value pair from the left sibling node.
 * @param page Current page that needs borrowing
 * @param left_page Left sibling page to borrow from
 * @param parent_page Parent page containing both siblings
 * @param index Index of current page in parent
 */
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::BorrowFromLeft(BPlusTreePage *page, BPlusTreePage *left_page, BPlusTreePage *parent_page,
                                    int index) {
  auto parent_internal_page = static_cast<InternalPage *>(parent_page);
  int size = page->GetSize();
  int left_size = left_page->GetSize();

  if (page->IsLeafPage()) {
    auto leaf_page = static_cast<LeafPage *>(page);
    auto left_leaf_page = static_cast<LeafPage *>(left_page);

    // Move elements to make space for the borrowed element
    for (int i = size - 1; i >= 0; i--) {
      leaf_page->SetKeyAt(i + 1, leaf_page->KeyAt(i));
      leaf_page->SetValueAt(i + 1, leaf_page->ValueAt(i));
    }
    leaf_page->SetKeyAt(0, left_leaf_page->KeyAt(left_size - 1));
    leaf_page->SetValueAt(0, left_leaf_page->ValueAt(left_size - 1));
    left_leaf_page->SetSize(left_size - 1);
    leaf_page->SetSize(size + 1);
    parent_internal_page->SetKeyAt(index, leaf_page->KeyAt(0));
  } else {
    auto internal_page = static_cast<InternalPage *>(page);
    auto left_internal_page = static_cast<InternalPage *>(left_page);

    for (int i = size - 1; i >= 0; i--) {
      if (i > 0) {
        internal_page->SetKeyAt(i + 1, internal_page->KeyAt(i));
      }
      internal_page->SetValueAt(i + 1, internal_page->ValueAt(i));
    }
    internal_page->SetKeyAt(1, parent_internal_page->KeyAt(index));
    internal_page->SetValueAt(0, left_internal_page->ValueAt(left_size - 1));
    parent_internal_page->SetKeyAt(index, left_internal_page->KeyAt(left_size - 1));
    left_internal_page->SetSize(left_size - 1);
    internal_page->SetSize(size + 1);
  }
}

/**
 * Function to borrow a key-value pair from the right sibling node.
 * @param page Current page that needs borrowing
 * @param right_page Right sibling page to borrow from
 * @param parent_page Parent page containing both siblings
 * @param index Index of current page in parent
 */
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::BorrowFromRight(BPlusTreePage *page, BPlusTreePage *right_page, BPlusTreePage *parent_page,
                                     int index) {
  auto parent_internal_page = static_cast<InternalPage *>(parent_page);
  int size = page->GetSize();
  int right_size = right_page->GetSize();

  if (page->IsLeafPage()) {
    auto leaf_page = static_cast<LeafPage *>(page);
    auto right_leaf_page = static_cast<LeafPage *>(right_page);

    leaf_page->SetKeyAt(size, right_leaf_page->KeyAt(0));
    leaf_page->SetValueAt(size, right_leaf_page->ValueAt(0));
    for (int i = 0; i < right_size - 1; i++) {
      right_leaf_page->SetKeyAt(i, right_leaf_page->KeyAt(i + 1));
      right_leaf_page->SetValueAt(i, right_leaf_page->ValueAt(i + 1));
    }
    right_leaf_page->SetSize(right_size - 1);
    leaf_page->SetSize(size + 1);
    parent_internal_page->SetKeyAt(index + 1, right_leaf_page->KeyAt(0));
  } else {
    auto internal_page = static_cast<InternalPage *>(page);
    auto right_internal_page = static_cast<InternalPage *>(right_page);

    internal_page->SetKeyAt(size, parent_internal_page->KeyAt(index + 1));
    internal_page->SetValueAt(size, right_internal_page->ValueAt(0));
    parent_internal_page->SetKeyAt(index + 1, right_internal_page->KeyAt(1));
    for (int i = 0; i < right_size; i++) {
      if (i > 0) {
        right_internal_page->SetKeyAt(i, right_internal_page->KeyAt(i + 1));
      }
      right_internal_page->SetValueAt(i, right_internal_page->ValueAt(i + 1));
    }
    right_internal_page->SetSize(right_size - 1);
    internal_page->SetSize(size + 1);
  }
}

/**
 * Function to merge current page with left sibling node.
 * @param page Current page to be merged
 * @param left_page Left sibling page to merge with
 * @param parent_page Parent page containing both siblings
 * @param index Index of current page in parent
 */
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::MergeWithLeft(BPlusTreePage *page, BPlusTreePage *left_page, BPlusTreePage *parent_page,
                                   int index) {
  int left_size = left_page->GetSize();
  int size = page->GetSize();
  int parent_size = parent_page->GetSize();
  auto parent_internal_page = static_cast<InternalPage *>(parent_page);

  if (page->IsLeafPage()) {
    auto leaf_page = static_cast<LeafPage *>(page);
    auto left_leaf_page = static_cast<LeafPage *>(left_page);
    for (int i = 0; i < size; i++) {
      left_leaf_page->SetKeyAt(i + left_size, leaf_page->KeyAt(i));
      left_leaf_page->SetValueAt(i + left_size, leaf_page->ValueAt(i));
    }
    left_leaf_page->SetSize(left_size + size);
    // Update next_page_id for leaf node linking
    left_leaf_page->SetNextPageId(leaf_page->GetNextPageId());
  } else {
    auto internal_page = static_cast<InternalPage *>(page);
    auto left_internal_page = static_cast<InternalPage *>(left_page);
    KeyType middle_key = parent_internal_page->KeyAt(index);
    left_internal_page->SetKeyAt(left_size, middle_key);
    left_internal_page->SetValueAt(left_size, internal_page->ValueAt(0));
    for (int i = 1; i < size; i++) {
      left_internal_page->SetKeyAt(i + left_size, internal_page->KeyAt(i));
      left_internal_page->SetValueAt(i + left_size, internal_page->ValueAt(i));
    }
    left_internal_page->SetSize(left_size + size);
  }

  // Update parent node by removing the merged key
  for (int i = index; i < parent_size - 1; i++) {
    parent_internal_page->SetKeyAt(i, parent_internal_page->KeyAt(i + 1));
    parent_internal_page->SetValueAt(i, parent_internal_page->ValueAt(i + 1));
  }
  parent_internal_page->SetSize(parent_size - 1);
}

/**
 * Function to merge current page with right sibling node.
 * @param page Current page to be merged
 * @param right_page Right sibling page to merge with
 * @param parent_page Parent page containing both siblings
 * @param index Index of current page in parent
 */
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::MergeWithRight(BPlusTreePage *page, BPlusTreePage *right_page, BPlusTreePage *parent_page,
                                    int index) {
  int right_size = right_page->GetSize();
  int size = page->GetSize();
  int parent_size = parent_page->GetSize();
  auto parent_internal_page = static_cast<InternalPage *>(parent_page);

  if (page->IsLeafPage()) {
    auto leaf_page = static_cast<LeafPage *>(page);
    auto right_leaf_page = static_cast<LeafPage *>(right_page);
    for (int i = 0; i < right_size; i++) {
      leaf_page->SetKeyAt(i + size, right_leaf_page->KeyAt(i));
      leaf_page->SetValueAt(i + size, right_leaf_page->ValueAt(i));
    }
    leaf_page->SetSize(right_size + size);
    // Update next_page_id for leaf node linking
    leaf_page->SetNextPageId(right_leaf_page->GetNextPageId());
  } else {
    auto internal_page = static_cast<InternalPage *>(page);
    auto right_internal_page = static_cast<InternalPage *>(right_page);
    KeyType middle_key = parent_internal_page->KeyAt(index + 1);
    internal_page->SetKeyAt(size, middle_key);
    internal_page->SetValueAt(size, right_internal_page->ValueAt(0));
    for (int i = 1; i < right_size; i++) {
      internal_page->SetKeyAt(i + size, right_internal_page->KeyAt(i));
      internal_page->SetValueAt(i + size, right_internal_page->ValueAt(i));
    }
    internal_page->SetSize(right_size + size);
  }

  // Update parent node by removing the merged key
  for (int i = index + 1; i < parent_size - 1; i++) {
    parent_internal_page->SetKeyAt(i, parent_internal_page->KeyAt(i + 1));
    parent_internal_page->SetValueAt(i, parent_internal_page->ValueAt(i + 1));
  }
  parent_internal_page->SetSize(parent_size - 1);
}

/*****************************************************************************
 * SEARCH
 *****************************************************************************/
/**
 * Return the only value that associated with input key
 * This method is used for point query
 * @param key The key to search for
 * @param result Vector to store the found value
 * @return true if key exists, false otherwise
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::GetValue(const KeyType &key, std::vector<ValueType> *result) -> bool {
  Context ctx;

  ReadPageGuard guard = bpm_->ReadPage(header_page_id_);
  auto head_page = guard.As<BPlusTreeHeaderPage>();
  ctx.root_page_id_ = head_page->root_page_id_;
  guard.Drop();

  if (ctx.root_page_id_ == INVALID_PAGE_ID) {
    return false;
  }

  // Navigate to leaf node
  ctx.read_set_.push_back(bpm_->ReadPage(ctx.root_page_id_));
  auto page = ctx.read_set_.back().As<BPlusTreePage>();
  while (!page->IsLeafPage()) {
    int index = KeyBinarySearch(page, key);
    if (index == -1) {
      return false;
    }
    auto internal_page = static_cast<const InternalPage *>(page);
    page_id_t page_id = internal_page->ValueAt(index);
    ctx.read_set_.push_back(bpm_->ReadPage(page_id));
    page = ctx.read_set_.back().As<BPlusTreePage>();
    ctx.read_set_.pop_front();
  }

  // Search in leaf node
  int index = KeyBinarySearch(page, key);
  if (index == -1) {
    return false;
  }
  auto leaf_page = static_cast<const LeafPage *>(page);
  result->push_back(leaf_page->ValueAt(index));

  return true;
}

/*****************************************************************************
 * INSERTION
 *****************************************************************************/
/**
 * Insert constant key & value pair into b+ tree
 * If current tree is empty, start new tree, update root page id and insert
 * entry, otherwise insert into leaf page.
 * @param key The key to insert
 * @param value The value to insert
 * @return false if duplicate key exists, true otherwise
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::Insert(const KeyType &key, const ValueType &value) -> bool {
  Context ctx;

  WritePageGuard tmp_head_guard = bpm_->WritePage(header_page_id_);
  ctx.header_page_ = std::make_optional(std::move(tmp_head_guard));
  ctx.root_page_id_ = ctx.header_page_->As<BPlusTreeHeaderPage>()->root_page_id_;

  // Case 1: Empty tree
  if (ctx.root_page_id_ == INVALID_PAGE_ID) {
    // Create root node which is also a leaf node
    page_id_t root_page_id = bpm_->NewPage();
    WritePageGuard root_guard = bpm_->WritePage(root_page_id);
    auto root_page = root_guard.AsMut<LeafPage>();
    root_page->Init(leaf_max_size_);
    root_page->SetKeyAt(0, key);
    root_page->SetValueAt(0, value);
    root_page->SetSize(1);

    auto head_page = ctx.header_page_->AsMut<BPlusTreeHeaderPage>();
    head_page->root_page_id_ = root_page_id;
    return true;
  }

  // Case 2: Non-empty tree
  // Optimistic locking - find leaf node to insert
  BPlusTreePage *op_write_page = nullptr;
  ctx.read_set_.push_back(bpm_->ReadPage(ctx.root_page_id_));
  auto op_page = ctx.read_set_.back().As<BPlusTreePage>();
  // If root is leaf, upgrade to write lock
  if (op_page->IsLeafPage()) {
    ctx.read_set_.pop_back();
    ctx.write_set_.push_back(bpm_->WritePage(ctx.root_page_id_));
    op_page = ctx.write_set_.back().As<BPlusTreePage>();
  }
  ctx.header_page_ = std::nullopt;
  page_id_t page_id = ctx.root_page_id_;

  while (!op_page->IsLeafPage()) {
    int index = KeyBinarySearch(op_page, key);
    if (index == -1) {
      return false;
    }
    auto internal_page = static_cast<const InternalPage *>(op_page);
    page_id = internal_page->ValueAt(index);
    // Latch crabbing
    ctx.read_set_.push_back(bpm_->ReadPage(page_id));
    op_page = ctx.read_set_.back().As<BPlusTreePage>();
    // If current node is leaf, upgrade read lock to write lock
    if (op_page->IsLeafPage()) {
      ctx.read_set_.pop_back();
      ctx.write_set_.push_back(bpm_->WritePage(page_id));
      op_page = ctx.write_set_.back().As<BPlusTreePage>();
    }
    ctx.read_set_.pop_front();
  }

  op_write_page = ctx.write_set_.back().AsMut<BPlusTreePage>();

  if (op_write_page->GetSize() < op_write_page->GetMaxSize()) {
    auto leaf_page = static_cast<LeafPage *>(op_write_page);
    int insert_index = FindInsertIndexInLeafPage(leaf_page, key);

    // Return false if no valid insertion position found
    if (insert_index == -1) {
      return false;
    }
    // Return false if key already exists
    if (comparator_(leaf_page->KeyAt(insert_index), key) == 0) {
      return false;
    }

    int size = leaf_page->GetSize();
    for (int i = size; i > insert_index; i--) {
      leaf_page->SetKeyAt(i, leaf_page->KeyAt(i - 1));
      leaf_page->SetValueAt(i, leaf_page->ValueAt(i - 1));
    }
    leaf_page->SetKeyAt(insert_index, key);
    leaf_page->SetValueAt(insert_index, value);
    leaf_page->SetSize(size + 1);
    return true;
  }
  // Release write page guard if condition not met
  ctx.write_set_.clear();

  // Pessimistic locking - latch crabbing
  // Find leaf node to insert
  WritePageGuard head_guard = bpm_->WritePage(header_page_id_);
  ctx.header_page_ = std::make_optional(std::move(head_guard));
  // Re-acquire root page id in case it was modified by other threads
  ctx.root_page_id_ = ctx.header_page_->As<BPlusTreeHeaderPage>()->root_page_id_;

  WritePageGuard write_page_guard = bpm_->WritePage(ctx.root_page_id_);
  auto page = write_page_guard.AsMut<BPlusTreePage>();
  ctx.write_set_.push_back(std::move(write_page_guard));
  // Latch grabbing
  if (page->GetSize() < page->GetMaxSize()) {
    ctx.header_page_ = std::nullopt;
  }

  while (!page->IsLeafPage()) {
    int index = KeyBinarySearch(page, key);
    if (index == -1) {
      return false;
    }
    auto internal_page = static_cast<InternalPage *>(page);
    page_id_t page_id = internal_page->ValueAt(index);
    ctx.write_set_.push_back(bpm_->WritePage(page_id));
    ctx.index_set_.push_back(index);
    page = ctx.write_set_.back().AsMut<BPlusTreePage>();
    if (page->GetSize() < page->GetMaxSize()) {
      // Release header page first
      if (ctx.header_page_.has_value()) {
        ctx.header_page_ = std::nullopt;
      }
      while (ctx.write_set_.size() > 1) {
        ctx.write_set_.pop_front();
      }
    }
  }

  // Find insertion position
  auto leaf_page = static_cast<LeafPage *>(page);
  int insert_index = FindInsertIndexInLeafPage(leaf_page, key);

  // Return false if no valid insertion position found
  if (insert_index == -1) {
    return false;
  }
  // Return false if key already exists
  if (comparator_(leaf_page->KeyAt(insert_index), key) == 0) {
    return false;
  }

  // If leaf node is not full, insert directly
  if (leaf_page->GetSize() < leaf_page->GetMaxSize()) {
    // Release internal node guards as they are no longer needed
    while (ctx.write_set_.size() > 1) {
      ctx.write_set_.pop_front();
    }

    int size = leaf_page->GetSize();
    for (int i = size; i > insert_index; i--) {
      leaf_page->SetKeyAt(i, leaf_page->KeyAt(i - 1));
      leaf_page->SetValueAt(i, leaf_page->ValueAt(i - 1));
    }
    leaf_page->SetKeyAt(insert_index, key);
    leaf_page->SetValueAt(insert_index, value);
    leaf_page->SetSize(size + 1);
    ctx.write_set_.pop_front();
    return true;
  }

  // If leaf node is full, need to split
  // Calculate split sizes - first node gets ceil((max_size + 1) / 2) entries
  int first_size = (leaf_page->GetMaxSize() + 2) / 2;
  int second_size = leaf_page->GetMaxSize() + 1 - first_size;
  page_id_t new_leaf_id = bpm_->NewPage();
  WritePageGuard new_leaf_guard = bpm_->WritePage(new_leaf_id);
  auto new_leaf_page = new_leaf_guard.AsMut<LeafPage>();
  ctx.write_set_.push_back(std::move(new_leaf_guard));
  new_leaf_page->Init(leaf_max_size_);
  new_leaf_page->SetSize(second_size);
  leaf_page->SetSize(first_size);
  // Update next_page_id for leaf node linking
  new_leaf_page->SetNextPageId(leaf_page->GetNextPageId());
  leaf_page->SetNextPageId(new_leaf_id);

  // Handle insertion based on whether the position is in the old or new leaf node
  if (insert_index < first_size) {
    for (int i = 0; i < second_size; i++) {
      new_leaf_page->SetKeyAt(i, leaf_page->KeyAt(i + first_size - 1));
      new_leaf_page->SetValueAt(i, leaf_page->ValueAt(i + first_size - 1));
    }
    for (int i = first_size - 1; i > insert_index; i--) {
      leaf_page->SetKeyAt(i, leaf_page->KeyAt(i - 1));
      leaf_page->SetValueAt(i, leaf_page->ValueAt(i - 1));
    }
    leaf_page->SetKeyAt(insert_index, key);
    leaf_page->SetValueAt(insert_index, value);
  } else {
    for (int i = 0; i < insert_index - first_size; i++) {
      new_leaf_page->SetKeyAt(i, leaf_page->KeyAt(i + first_size));
      new_leaf_page->SetValueAt(i, leaf_page->ValueAt(i + first_size));
    }
    new_leaf_page->SetKeyAt(insert_index - first_size, key);
    new_leaf_page->SetValueAt(insert_index - first_size, value);
    for (int i = insert_index - first_size + 1; i < second_size; i++) {
      new_leaf_page->SetKeyAt(i, leaf_page->KeyAt(i + first_size - 1));
      new_leaf_page->SetValueAt(i, leaf_page->ValueAt(i + first_size - 1));
    }
  }

  // Process internal node updates after leaf node split
  // Get the key to insert into the parent internal node (first key of new leaf)
  KeyType insert_key = new_leaf_page->KeyAt(0);
  // Release guards for both leaf nodes
  ctx.write_set_.pop_back();
  ctx.write_set_.pop_back();
  // Store page IDs of the split nodes
  page_id_t first_split_page_id = ctx.root_page_id_;
  page_id_t second_split_page_id = new_leaf_id;
  // Flag to determine if a new root needs to be created
  bool new_root_flag = true;

  while (!ctx.write_set_.empty()) {
    int insert_index = ctx.index_set_.back() + 1;
    auto internal_page = ctx.write_set_.back().AsMut<InternalPage>();
    int size = internal_page->GetSize();

    if (size < internal_page->GetMaxSize()) {
      for (int i = size; i > insert_index; i--) {
        internal_page->SetKeyAt(i, internal_page->KeyAt(i - 1));
        internal_page->SetValueAt(i, internal_page->ValueAt(i - 1));
      }
      internal_page->SetKeyAt(insert_index, insert_key);
      internal_page->SetValueAt(insert_index, second_split_page_id);
      // Update node size
      internal_page->SetSize(size + 1);
      new_root_flag = false;
      ctx.write_set_.clear();
      ctx.index_set_.clear();
      break;
    }

    // When internal node is full, continue splitting
    // Calculate split sizes - first node gets ceil((max_size + 1) / 2) entries
    int first_size = (internal_page->GetMaxSize() + 2) / 2;
    int second_size = internal_page->GetMaxSize() + 1 - first_size;
    page_id_t new_internal_id = bpm_->NewPage();
    WritePageGuard new_internal_guard = bpm_->WritePage(new_internal_id);
    auto new_internal_page = new_internal_guard.AsMut<InternalPage>();
    ctx.write_set_.push_back(std::move(new_internal_guard));
    new_internal_page->Init(internal_max_size_);
    // Update node sizes
    new_internal_page->SetSize(second_size);
    internal_page->SetSize(first_size);

    // The middle key is not kept in either node, but propagated up to parent
    if (insert_index < first_size) {
      KeyType tmp_key = internal_page->KeyAt(first_size - 1);
      for (int i = 0; i < second_size; i++) {
        // Index 0 position has no key, handle separately
        if (i > 0) {
          new_internal_page->SetKeyAt(i, internal_page->KeyAt(i + first_size - 1));
        }
        new_internal_page->SetValueAt(i, internal_page->ValueAt(i + first_size - 1));
      }
      for (int i = first_size - 1; i > insert_index; i--) {
        internal_page->SetKeyAt(i, internal_page->KeyAt(i - 1));
        internal_page->SetValueAt(i, internal_page->ValueAt(i - 1));
      }
      internal_page->SetKeyAt(insert_index, insert_key);
      internal_page->SetValueAt(insert_index, second_split_page_id);
      // Update insert_key for propagation
      insert_key = tmp_key;
    } else {
      for (int i = 0; i < insert_index - first_size; i++) {
        if (i > 0) {
          new_internal_page->SetKeyAt(i, internal_page->KeyAt(i + first_size));
        }
        new_internal_page->SetValueAt(i, internal_page->ValueAt(i + first_size));
      }
      KeyType tmp_key;
      // Handle case where insert_index equals first_size
      if (insert_index > first_size) {
        new_internal_page->SetKeyAt(insert_index - first_size, insert_key);
        tmp_key = internal_page->KeyAt(first_size);
      } else {
        // If insert_index equals first_size
        tmp_key = insert_key;
      }
      new_internal_page->SetValueAt(insert_index - first_size, second_split_page_id);
      for (int i = insert_index - first_size + 1; i < second_size; i++) {
        new_internal_page->SetKeyAt(i, internal_page->KeyAt(i + first_size - 1));
        new_internal_page->SetValueAt(i, internal_page->ValueAt(i + first_size - 1));
      }
      // Update insert_key for propagation
      insert_key = tmp_key;
    }
    // Update page ID to propagate up
    second_split_page_id = new_internal_id;
    // Release guard for new split node
    ctx.write_set_.pop_back();

    // Update context
    ctx.write_set_.pop_back();
    ctx.index_set_.pop_back();
  }

  // Create new root when necessary
  if (new_root_flag) {
    page_id_t new_root_id = bpm_->NewPage();
    WritePageGuard new_root_guard = bpm_->WritePage(new_root_id);
    auto new_root_page = new_root_guard.AsMut<InternalPage>();
    ctx.write_set_.push_back(std::move(new_root_guard));

    new_root_page->Init(internal_max_size_);
    // Size should be 2 (number of values, which is number of keys + 1)
    new_root_page->SetSize(2);
    new_root_page->SetKeyAt(1, insert_key);
    new_root_page->SetValueAt(0, first_split_page_id);
    new_root_page->SetValueAt(1, second_split_page_id);

    auto head_page = ctx.header_page_->AsMut<BPlusTreeHeaderPage>();
    head_page->root_page_id_ = new_root_id;
    ctx.write_set_.clear();
  }

  return true;
}

/*****************************************************************************
 * REMOVE
 *****************************************************************************/
/**
 * Delete key & value pair associated with input key
 * If current tree is empty, return immediately.
 * If not, find the leaf page containing the key, then delete entry from leaf page.
 * Handle redistribution or merge if necessary.
 * @param key The key to delete
 */
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::Remove(const KeyType &key) {
  Context ctx;

  ReadPageGuard read_head_guard = bpm_->ReadPage(header_page_id_);
  ctx.root_page_id_ = read_head_guard.As<BPlusTreeHeaderPage>()->root_page_id_;

  // Case 1: Empty tree
  if (ctx.root_page_id_ == INVALID_PAGE_ID) {
    return;
  }

  // Case 2: Non-empty tree
  // Optimistic locking - find leaf node for deletion
  BPlusTreePage *op_write_page = nullptr;
  ctx.read_set_.push_back(bpm_->ReadPage(ctx.root_page_id_));
  auto op_page = ctx.read_set_.back().As<BPlusTreePage>();
  // If root is leaf, upgrade to write lock
  if (op_page->IsLeafPage()) {
    ctx.read_set_.pop_back();
    ctx.write_set_.push_back(bpm_->WritePage(ctx.root_page_id_));
    op_page = ctx.write_set_.back().As<BPlusTreePage>();
  }
  read_head_guard.Drop();
  page_id_t page_id = ctx.root_page_id_;

  while (!op_page->IsLeafPage()) {
    int index = KeyBinarySearch(op_page, key);
    if (index == -1) {
      return;
    }
    auto internal_page = static_cast<const InternalPage *>(op_page);
    page_id = internal_page->ValueAt(index);
    // Latch crabbing
    ctx.read_set_.push_back(bpm_->ReadPage(page_id));
    op_page = ctx.read_set_.back().As<BPlusTreePage>();
    // If current node is leaf, upgrade read lock to write lock
    if (op_page->IsLeafPage()) {
      ctx.read_set_.pop_back();
      ctx.write_set_.push_back(bpm_->WritePage(page_id));
      op_page = ctx.write_set_.back().As<BPlusTreePage>();
    }
    ctx.read_set_.pop_front();
  }

  op_write_page = ctx.write_set_.back().AsMut<BPlusTreePage>();

  // If leaf node doesn't need merge or borrow, delete directly
  if (op_write_page->GetSize() > op_write_page->GetMinSize()) {
    int delete_index = KeyBinarySearch(op_write_page, key);
    if (delete_index == -1) {
      return;
    }

    int size = op_write_page->GetSize();
    auto leaf_page = static_cast<LeafPage *>(op_write_page);
    for (int i = delete_index; i < size - 1; i++) {
      leaf_page->SetKeyAt(i, leaf_page->KeyAt(i + 1));
      leaf_page->SetValueAt(i, leaf_page->ValueAt(i + 1));
    }
    // Update node size
    leaf_page->SetSize(size - 1);
    return;
  }
  ctx.write_set_.clear();

  // Pessimistic locking - latch crabbing
  // Find leaf node for deletion
  WritePageGuard head_guard = bpm_->WritePage(header_page_id_);
  ctx.header_page_ = std::make_optional(std::move(head_guard));
  // Re-acquire root page ID in case it was modified by other threads
  ctx.root_page_id_ = ctx.header_page_->As<BPlusTreeHeaderPage>()->root_page_id_;

  WritePageGuard write_page_guard = bpm_->WritePage(ctx.root_page_id_);
  auto page = write_page_guard.AsMut<BPlusTreePage>();
  ctx.write_set_.push_back(std::move(write_page_guard));
  // Latch crabbing - root minimum size is 2 (key count > 1)
  if (page->GetSize() > 2) {
    ctx.header_page_ = std::nullopt;
  }

  while (!page->IsLeafPage()) {
    int index = KeyBinarySearch(page, key);
    if (index == -1) {
      return;
    }
    auto internal_page = static_cast<InternalPage *>(page);
    page_id_t page_id = internal_page->ValueAt(index);
    // Maintain context object
    ctx.write_set_.push_back(bpm_->WritePage(page_id));
    ctx.index_set_.push_back(index);
    page = ctx.write_set_.back().AsMut<BPlusTreePage>();
    if (page->GetSize() > page->GetMinSize()) {
      if (ctx.header_page_.has_value()) {
        ctx.header_page_ = std::nullopt;
      }
      while (ctx.write_set_.size() > 1) {
        ctx.write_set_.pop_front();
      }
    }
  }

  // Find deletion position
  int delete_index = KeyBinarySearch(page, key);
  if (delete_index == -1) {
    return;
  }

  // Delete the key-value pair first
  int size = page->GetSize();
  auto leaf_page = static_cast<LeafPage *>(page);
  for (int i = delete_index; i < size - 1; i++) {
    leaf_page->SetKeyAt(i, leaf_page->KeyAt(i + 1));
    leaf_page->SetValueAt(i, leaf_page->ValueAt(i + 1));
  }
  // Update node size
  page->SetSize(size - 1);

  // Current operation node's page ID
  page_id_t now_page_id = INVALID_PAGE_ID;

  // Handle deletion with possible borrowing or merging
  while (!ctx.write_set_.empty()) {
    // If current node is root
    if (ctx.write_set_.size() == 1) {
      auto root_page = ctx.write_set_.back().AsMut<BPlusTreePage>();
      // Handle root leaf node separately
      if (root_page->IsLeafPage()) {
        if (root_page->GetSize() == 0) {
          auto header_page = ctx.header_page_->AsMut<BPlusTreeHeaderPage>();
          header_page->root_page_id_ = INVALID_PAGE_ID;
        }
        return;
      }
      // If root is internal and empty/invalid, delete it and update root
      if (root_page->GetSize() <= 1) {
        ctx.write_set_.pop_back();
        bpm_->DeletePage(ctx.root_page_id_);
        auto header_page = ctx.header_page_->AsMut<BPlusTreeHeaderPage>();
        header_page->root_page_id_ = now_page_id;
      }
      // If root is not empty, no need to check minimum size constraint
      return;
    }

    // If node has sufficient entries after deletion, complete operation
    if (page->GetSize() >= page->GetMinSize()) {
      return;
    }

    // Get parent node (second to last in write_set)
    InternalPage* parent_page = ctx.write_set_[ctx.write_set_.size() - 2].AsMut<InternalPage>();
    int index = ctx.index_set_.back();

    // Try borrowing from left sibling first
    if (index > 0) {
      WritePageGuard left_guard = bpm_->WritePage(parent_page->ValueAt(index - 1));
      auto left_page = left_guard.AsMut<BPlusTreePage>();
      // ctx.write_set_.push_back(std::move(left_guard));
      if (left_page->GetSize() > left_page->GetMinSize()) {
        BorrowFromLeft(page, left_page, parent_page, index);
        return;
      }
      // Release left guard if no borrowing occurred
      // ctx.write_set_.pop_back();
    }

    // Try borrowing from right sibling
    if (index < parent_page->GetSize() - 1) {
      WritePageGuard right_guard = bpm_->WritePage(parent_page->ValueAt(index + 1));
      auto right_page = right_guard.AsMut<BPlusTreePage>();
      // ctx.write_set_.push_back(std::move(right_guard));
      if (right_page->GetSize() > right_page->GetMinSize()) {
        BorrowFromRight(page, right_page, parent_page, index);
        return;
      }
      // Release right guard if no borrowing occurred
      // ctx.write_set_.pop_back();
    }

    // Cannot borrow, try merging with left sibling
    if (index > 0) {
      WritePageGuard left_guard = bpm_->WritePage(parent_page->ValueAt(index - 1));
      auto left_page = left_guard.AsMut<BPlusTreePage>();
      //ctx.write_set_.push_back(std::move(left_guard));
      MergeWithLeft(page, left_page, parent_page, index);
      now_page_id = left_guard.GetPageId();
      // ctx.write_set_.pop_back();
      // Delete the merged page
      // page_id_t page_id = ctx.write_set_.back().GetPageId();
      ctx.write_set_.pop_back();
      // bpm_->DeletePage(page_id);
    } else {
      // If cannot merge left (index is 0), merge with right sibling
      WritePageGuard right_guard = bpm_->WritePage(parent_page->ValueAt(index + 1));
      auto right_page = right_guard.AsMut<BPlusTreePage>();
      //ctx.write_set_.push_back(std::move(right_guard));
      MergeWithRight(page, right_page, parent_page, index);
      // Delete the right merged page
      // page_id_t page_id = ctx.write_set_.back().GetPageId();
      //ctx.write_set_.pop_back();
      now_page_id = ctx.write_set_.back().GetPageId();
      ctx.write_set_.pop_back();
      // bpm_->DeletePage(page_id);
    }

    ctx.index_set_.pop_back();
    page = ctx.write_set_.back().AsMut<BPlusTreePage>();
  }
}

/*****************************************************************************
 * INDEX ITERATOR
 *****************************************************************************/
/*
 * Input parameter is void, find the leftmost leaf page first, then construct
 * index iterator
 * @return : index iterator
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::Begin() -> INDEXITERATOR_TYPE {
  Context ctx;

  ReadPageGuard guard = bpm_->ReadPage(header_page_id_);
  auto head_page = guard.As<BPlusTreeHeaderPage>();
  ctx.root_page_id_ = head_page->root_page_id_;
  guard.Drop();

  if (ctx.root_page_id_ == INVALID_PAGE_ID) {
    return INDEXITERATOR_TYPE(bpm_, ReadPageGuard(), -1);
  }

  ReadPageGuard page_guard = bpm_->ReadPage(ctx.root_page_id_);
  auto page = page_guard.As<BPlusTreePage>();
  while (!page->IsLeafPage()) {
    auto internal_page = static_cast<const InternalPage *>(page);
    page_id_t page_id = internal_page->ValueAt(0);
    page_guard = bpm_->ReadPage(page_id);
    page = page_guard.As<BPlusTreePage>();
  }
  return INDEXITERATOR_TYPE(bpm_, std::move(page_guard), 0);
}

/*
 * Input parameter is low key, find the leaf page that contains the input key
 * first, then construct index iterator
 * @return : index iterator
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::Begin(const KeyType &key) -> INDEXITERATOR_TYPE {
  Context ctx;

  ReadPageGuard guard = bpm_->ReadPage(header_page_id_);
  auto head_page = guard.As<BPlusTreeHeaderPage>();
  ctx.root_page_id_ = head_page->root_page_id_;
  guard.Drop();

  if (ctx.root_page_id_ == INVALID_PAGE_ID) {
    return INDEXITERATOR_TYPE(bpm_, ReadPageGuard(), -1);
  }

  ReadPageGuard page_guard = bpm_->ReadPage(ctx.root_page_id_);
  auto page = page_guard.As<BPlusTreePage>();
  while (!page->IsLeafPage()) {
    int index = KeyBinarySearch(page, key);
    auto internal_page = static_cast<const InternalPage *>(page);
    page_id_t page_id = internal_page->ValueAt(index);
    page_guard = bpm_->ReadPage(page_id);
    page = page_guard.As<BPlusTreePage>();
  }
  // 当前结点为叶子结点时
  int index = KeyBinarySearch(page, key);
  if (index == -1) {
    return INDEXITERATOR_TYPE(bpm_, ReadPageGuard(), -1);
  }
  return INDEXITERATOR_TYPE(bpm_, std::move(page_guard), index);
}

/*
 * Input parameter is void, construct an index iterator representing the end
 * of the key/value pair in the leaf node
 * @return : index iterator
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::End() -> INDEXITERATOR_TYPE { return INDEXITERATOR_TYPE(bpm_, ReadPageGuard(), -1); }

/**
 * @return Page id of the root of this tree
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::GetRootPageId() -> page_id_t {
  ReadPageGuard guard = bpm_->ReadPage(header_page_id_);
  auto head_page = guard.As<BPlusTreeHeaderPage>();
  return head_page->root_page_id_;
}

template class BPlusTree<GenericKey<4>, RID, GenericComparator<4>>;

template class BPlusTree<GenericKey<8>, RID, GenericComparator<8>>;

template class BPlusTree<GenericKey<16>, RID, GenericComparator<16>>;

template class BPlusTree<GenericKey<32>, RID, GenericComparator<32>>;

template class BPlusTree<GenericKey<64>, RID, GenericComparator<64>>;

}  // namespace bustub
