//===----------------------------------------------------------------------===//
//
//                         CMU-DB Project (15-445/645)
//                         ***DO NO SHARE PUBLICLY***
//
// Identification: src/include/index/index_iterator.h
//
// Copyright (c) 2018, Carnegie Mellon University Database Group
//
//===----------------------------------------------------------------------===//
/**
 * index_iterator.h
 * For range scan of b+ tree
 */
#pragma once

#include "storage/page/b_plus_tree_leaf_page.h"

namespace bustub {

class BufferPoolManager;

#define INDEXITERATOR_TYPE IndexIterator<KeyType, ValueType, KeyComparator>

INDEX_TEMPLATE_ARGUMENTS
class IndexIterator {
  using LeafPage = BPlusTreeLeafPage<KeyType, ValueType, KeyComparator>;

 public:
  IndexIterator();
  IndexIterator(BufferPoolManager *bpm, page_id_t page_id, int index);
  ~IndexIterator() noexcept;
  IndexIterator(const IndexIterator &other);
  auto operator=(const IndexIterator &other) -> IndexIterator &;
  IndexIterator(IndexIterator &&other) noexcept;
  auto operator=(IndexIterator &&other) noexcept -> IndexIterator &;

  auto IsEnd() const -> bool;
  auto operator*() const -> const MappingType &;
  auto operator++() -> IndexIterator &;
  auto operator++(int) -> IndexIterator;
  auto operator==(const IndexIterator &other) const -> bool;
  auto operator!=(const IndexIterator &other) const -> bool;

 private:
  auto FetchLeaf(page_id_t page_id) const -> const LeafPage *;
  void Release() noexcept;

  BufferPoolManager *bpm_{nullptr};
  const LeafPage *leaf_{nullptr};
  page_id_t page_id_{INVALID_PAGE_ID};
  int index_{0};
};

}  // namespace bustub
