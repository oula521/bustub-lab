
//===----------------------------------------------------------------------===//
//
//                         CMU-DB Project (15-445/645)
//                         ***DO NO SHARE PUBLICLY***
//
// Identification: src/page/b_plus_tree_leaf_page.cpp
//
// Copyright (c) 2018, Carnegie Mellon University Database Group
//
//===----------------------------------------------------------------------===//

#include <sstream>

#include "common/exception.h"
#include "common/rid.h"
#include "storage/page/b_plus_tree_leaf_page.h"

namespace bustub {

/*****************************************************************************
 * HELPER METHODS AND UTILITIES
 *****************************************************************************/

/**
 * Initialize a newly allocated leaf page.
 */
INDEX_TEMPLATE_ARGUMENTS
void B_PLUS_TREE_LEAF_PAGE_TYPE::Init(page_id_t page_id, page_id_t parent_id, int max_size) {
  SetPageType(IndexPageType::LEAF_PAGE);
  SetSize(0);
  SetMaxSize(max_size);
  SetPageId(page_id);
  SetParentPageId(parent_id);
  SetLSN(INVALID_LSN);
  SetNextPageId(INVALID_PAGE_ID);
}

/**
 * Helper methods to set/get next page id
 */
INDEX_TEMPLATE_ARGUMENTS
auto B_PLUS_TREE_LEAF_PAGE_TYPE::GetNextPageId() const -> page_id_t { return next_page_id_; }

INDEX_TEMPLATE_ARGUMENTS
void B_PLUS_TREE_LEAF_PAGE_TYPE::SetNextPageId(page_id_t next_page_id) { next_page_id_ = next_page_id; }

/**
 * Return the key stored at the specified index.
 */
INDEX_TEMPLATE_ARGUMENTS
auto B_PLUS_TREE_LEAF_PAGE_TYPE::KeyAt(int index) const -> KeyType {
  assert(index >= 0 && index < GetSize());
  return array_[index].first;
}

/*****************************************************************************
 * SEARCH AND ACCESS
 *****************************************************************************/

// Return the first index whose key is greater than or equal to key.
INDEX_TEMPLATE_ARGUMENTS
auto B_PLUS_TREE_LEAF_PAGE_TYPE::KeyIndex(const KeyType &key, const KeyComparator &comparator) const -> int {
  int left = 0;
  int right = GetSize();

  while (left < right) {
    int mid = left + (right - left) / 2;

    if (comparator(array_[mid].first, key) < 0) {
      left = mid + 1;
    } else {
      right = mid;
    }
  }

  return left;
}

// Find the value associated with a key.
INDEX_TEMPLATE_ARGUMENTS
auto B_PLUS_TREE_LEAF_PAGE_TYPE::Lookup(const KeyType &key, ValueType &value, const KeyComparator &comparator) const
    -> bool {
  int index = KeyIndex(key, comparator);

  if (index >= GetSize() || comparator(array_[index].first, key) != 0) {
    return false;
  }

  value = array_[index].second;
  return true;
}

INDEX_TEMPLATE_ARGUMENTS
auto B_PLUS_TREE_LEAF_PAGE_TYPE::ValueAt(int index) const -> ValueType {
  assert(index >= 0 && index < GetSize());
  return array_[index].second;
}

INDEX_TEMPLATE_ARGUMENTS
auto B_PLUS_TREE_LEAF_PAGE_TYPE::GetItem(int index) const -> const MappingType & {
  assert(index >= 0 && index < GetSize());
  return array_[index];
}

/*****************************************************************************
 * INSERT AND REMOVE
 *****************************************************************************/

// Insert a unique key and return the resulting page size.
INDEX_TEMPLATE_ARGUMENTS
auto B_PLUS_TREE_LEAF_PAGE_TYPE::Insert(const KeyType &key, const ValueType &value, const KeyComparator &comparator)
    -> int {
  int index = KeyIndex(key, comparator);
  int size = GetSize();

  // Reject duplicate keys without modifying existing values.
  if (index < size && comparator(array_[index].first, key) == 0) {
    return size;
  }

  // Prevent writes beyond the configured or physical capacity.
  if (size >= GetMaxSize() || size >= static_cast<int>(LEAF_PAGE_SIZE)) {
    return size;
  }

  // Shift existing entries to make room.
  for (int i = size; i > index; --i) {
    array_[i] = array_[i - 1];
  }

  array_[index] = MappingType(key, value);
  IncreaseSize(1);

  return GetSize();
}

// Remove a key if it exists and return the resulting page size.
INDEX_TEMPLATE_ARGUMENTS
auto B_PLUS_TREE_LEAF_PAGE_TYPE::RemoveAndDeleteRecord(const KeyType &key, const KeyComparator &comparator) -> int {
  int index = KeyIndex(key, comparator);
  int size = GetSize();

  if (index >= size || comparator(array_[index].first, key) != 0) {
    return size;
  }

  for (int i = index; i < size - 1; ++i) {
    array_[i] = array_[i + 1];
  }

  IncreaseSize(-1);
  return GetSize();
}

/*****************************************************************************
 * SPLIT, MERGE AND REDISTRIBUTION
 *****************************************************************************/

// Move the upper half into a newly initialized right sibling.
INDEX_TEMPLATE_ARGUMENTS
void B_PLUS_TREE_LEAF_PAGE_TYPE::MoveHalfTo(BPlusTreeLeafPage *recipient) {
  assert(recipient != nullptr && recipient != this);
  assert(recipient->GetSize() == 0);

  int size = GetSize();
  int start = size / 2;
  int count = size - start;

  assert(count <= recipient->GetMaxSize());
  assert(count <= static_cast<int>(LEAF_PAGE_SIZE));

  for (int i = 0; i < count; ++i) {
    recipient->array_[i] = array_[start + i];
  }

  recipient->SetSize(count);
  SetSize(start);

  // Maintain the leaf linked list.
  recipient->SetNextPageId(GetNextPageId());
  SetNextPageId(recipient->GetPageId());
}

// Move all entries from this right sibling into its left sibling.
INDEX_TEMPLATE_ARGUMENTS
void B_PLUS_TREE_LEAF_PAGE_TYPE::MoveAllTo(BPlusTreeLeafPage *recipient) {
  assert(recipient != nullptr && recipient != this);

  int offset = recipient->GetSize();
  int count = GetSize();

  assert(offset + count <= recipient->GetMaxSize());
  assert(offset + count <= static_cast<int>(LEAF_PAGE_SIZE));

  for (int i = 0; i < count; ++i) {
    recipient->array_[offset + i] = array_[i];
  }

  recipient->IncreaseSize(count);
  recipient->SetNextPageId(GetNextPageId());

  SetSize(0);
  SetNextPageId(INVALID_PAGE_ID);
}

// Move the smallest entry to the end of the left sibling.
INDEX_TEMPLATE_ARGUMENTS
void B_PLUS_TREE_LEAF_PAGE_TYPE::MoveFirstToEndOf(BPlusTreeLeafPage *recipient) {
  assert(recipient != nullptr && recipient != this);
  assert(GetSize() > 0);

  int offset = recipient->GetSize();

  assert(offset < recipient->GetMaxSize());
  assert(offset < static_cast<int>(LEAF_PAGE_SIZE));

  recipient->array_[offset] = array_[0];
  recipient->IncreaseSize(1);

  for (int i = 0; i < GetSize() - 1; ++i) {
    array_[i] = array_[i + 1];
  }

  IncreaseSize(-1);
}

// Move the largest entry to the front of the right sibling.
INDEX_TEMPLATE_ARGUMENTS
void B_PLUS_TREE_LEAF_PAGE_TYPE::MoveLastToFrontOf(BPlusTreeLeafPage *recipient) {
  assert(recipient != nullptr && recipient != this);
  assert(GetSize() > 0);

  int size = recipient->GetSize();

  assert(size < recipient->GetMaxSize());
  assert(size < static_cast<int>(LEAF_PAGE_SIZE));

  for (int i = size; i > 0; --i) {
    recipient->array_[i] = recipient->array_[i - 1];
  }

  recipient->array_[0] = array_[GetSize() - 1];

  recipient->IncreaseSize(1);
  IncreaseSize(-1);
}

template class BPlusTreeLeafPage<GenericKey<4>, RID, GenericComparator<4>>;
template class BPlusTreeLeafPage<GenericKey<8>, RID, GenericComparator<8>>;
template class BPlusTreeLeafPage<GenericKey<16>, RID, GenericComparator<16>>;
template class BPlusTreeLeafPage<GenericKey<32>, RID, GenericComparator<32>>;
template class BPlusTreeLeafPage<GenericKey<64>, RID, GenericComparator<64>>;

}  // namespace bustub
