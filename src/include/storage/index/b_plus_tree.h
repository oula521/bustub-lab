//===----------------------------------------------------------------------===//
//
//                         CMU-DB Project (15-445/645)
//                         ***DO NO SHARE PUBLICLY***
//
// Identification: src/include/index/b_plus_tree.h
//
// Copyright (c) 2018, Carnegie Mellon University Database Group
//
//===----------------------------------------------------------------------===//
#pragma once

#include <queue>
#include <string>
#include <vector>

#include "concurrency/transaction.h"
#include "storage/index/index_iterator.h"
#include "storage/page/b_plus_tree_internal_page.h"
#include "storage/page/b_plus_tree_leaf_page.h"

namespace bustub {

#define BPLUSTREE_TYPE BPlusTree<KeyType, ValueType, KeyComparator>

/**
 * Main class providing the API for the Interactive B+ Tree.
 *
 * Implementation of simple b+ tree data structure where internal pages direct
 * the search and leaf pages contain actual data.
 * (1) We only support unique key
 * (2) support insert & remove
 * (3) The structure should shrink and grow dynamically
 * (4) Implement index iterator for range scan
 */
INDEX_TEMPLATE_ARGUMENTS
class BPlusTree {
  using InternalPage = BPlusTreeInternalPage<KeyType, page_id_t, KeyComparator>;
  using LeafPage = BPlusTreeLeafPage<KeyType, ValueType, KeyComparator>;

 public:
  explicit BPlusTree(std::string name, BufferPoolManager *buffer_pool_manager, const KeyComparator &comparator,
                     int leaf_max_size = LEAF_PAGE_SIZE, int internal_max_size = INTERNAL_PAGE_SIZE);

  // Returns true if this B+ tree has no keys and values.
  auto IsEmpty() const -> bool;

  // Insert a key-value pair into this B+ tree.
  auto Insert(const KeyType &key, const ValueType &value, Transaction *transaction = nullptr) -> bool;

  // Remove a key and its value from this B+ tree.
  void Remove(const KeyType &key, Transaction *transaction = nullptr);

  // return the value associated with a given key
  auto GetValue(const KeyType &key, std::vector<ValueType> *result, Transaction *transaction = nullptr) -> bool;

  // return the page id of the root node
  auto GetRootPageId() -> page_id_t;

  // index iterator
  auto Begin() -> INDEXITERATOR_TYPE;
  auto Begin(const KeyType &key) -> INDEXITERATOR_TYPE;
  auto End() -> INDEXITERATOR_TYPE;

  // print the B+ tree
  void Print(BufferPoolManager *bpm);

  // draw the B+ tree
  void Draw(BufferPoolManager *bpm, const std::string &outf);

  // read data from file and insert one by one
  void InsertFromFile(const std::string &file_name, Transaction *transaction = nullptr);

  // read data from file and remove one by one
  void RemoveFromFile(const std::string &file_name, Transaction *transaction = nullptr);

 private:
  // Return the page id of the leaf page that should hold key, or INVALID_PAGE_ID when the tree is empty.
  // The returned page is not pinned: the caller fetches and unpins it.
  auto FindLeafPage(const KeyType &key) -> page_id_t;
  auto FindLeafPage(const KeyType &key, Transaction *txn, bool is_read) -> Page *;
  auto FindLeftmostLeafPage(Transaction *txn, bool is_read) -> Page *;
  // 1. 判断节点是否安全（插入/删除后不会引发分裂/合并）
  auto IsSafe(BPlusTreePage *node) -> bool;
  
  // 2. 遇到安全节点时，释放所有祖先节点的锁
  void UnlockAndUnpinAncestors(Transaction *txn);
  
  // 3. 遍历结束后，释放事务里记录的所有锁
  void UnlockAndUnpinAll(Transaction *txn);

  void UpdateRootPageId(int insert_record = 0);

  auto FetchTreePage(page_id_t page_id) -> BPlusTreePage *;
  auto FindChildSlot(const InternalPage *parent, page_id_t child_id) -> int;
  void RemoveChild(InternalPage *page, int slot);
  auto RemoveAndRebalance(page_id_t node_id, const KeyType *key) -> bool;
  void RedistributeInternal(InternalPage *node, InternalPage *sibling, InternalPage *parent, int separator,
                            bool from_right);
  void MergeInternal(InternalPage *left, const InternalPage *right, const KeyType &separator);
  void ReparentChildren(const std::vector<page_id_t> &children, page_id_t parent_id);
  void AdjustRoot();

  /* Debug Routines for FREE!! */
  void ToGraph(BPlusTreePage *page, BufferPoolManager *bpm, std::ofstream &out) const;

  void ToString(BPlusTreePage *page, BufferPoolManager *bpm) const;

  // member variable
  std::string index_name_;
  page_id_t root_page_id_;
  BufferPoolManager *buffer_pool_manager_;
  KeyComparator comparator_;
  int leaf_max_size_;
  int internal_max_size_;
};

}  // namespace bustub
