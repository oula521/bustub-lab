#include <fstream>
#include <functional>
#include <mutex>  // NOLINT
#include <string>
#include <vector>

#include "common/exception.h"
#include "common/logger.h"
#include "common/macros.h"
#include "common/rid.h"
#include "storage/index/b_plus_tree.h"
#include "storage/page/header_page.h"

namespace bustub {
INDEX_TEMPLATE_ARGUMENTS
BPLUSTREE_TYPE::BPlusTree(std::string name, BufferPoolManager *buffer_pool_manager, const KeyComparator &comparator,
                          int leaf_max_size, int internal_max_size)
    : index_name_(std::move(name)),
      root_page_id_(INVALID_PAGE_ID),
      buffer_pool_manager_(buffer_pool_manager),
      comparator_(comparator),
      leaf_max_size_(leaf_max_size),
      internal_max_size_(internal_max_size) {
  // Restore the root page id recorded by a previous run. A tree that has never been
  // persisted keeps INVALID_PAGE_ID; the caller is expected to have created the header page.
  auto *header_frame = buffer_pool_manager_->FetchPage(HEADER_PAGE_ID);
  if (header_frame == nullptr) {
    return;
  }
  auto *header_page = reinterpret_cast<HeaderPage *>(header_frame);
  page_id_t stored_root_id = INVALID_PAGE_ID;
  if (header_page->GetRootId(index_name_, &stored_root_id)) {
    root_page_id_ = stored_root_id;
  }
  buffer_pool_manager_->UnpinPage(HEADER_PAGE_ID, false);
}

/*
 * Helper function to decide whether current b+tree is empty
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::IsEmpty() const -> bool { return root_page_id_ == INVALID_PAGE_ID; }

/*
 * Descend from the root to the leaf page that should hold key. Internal pages on the
 * path follow the agreed rule: slot 0 has no valid separator, and a key equal to a
 * separator KeyAt(i) descends into the right subtree ValueAt(i).
 * Returns INVALID_PAGE_ID for an empty tree; the returned leaf page is NOT pinned, so
 * the caller has to fetch and unpin it itself.
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::FindLeafPage(const KeyType &key) -> page_id_t {
  page_id_t current_id = root_page_id_;
  while (current_id != INVALID_PAGE_ID) {
    auto *frame = buffer_pool_manager_->FetchPage(current_id);
    if (frame == nullptr) {
      return INVALID_PAGE_ID;
    }
    auto *base = reinterpret_cast<BPlusTreePage *>(frame->GetData());
    if (base->IsLeafPage()) {
      buffer_pool_manager_->UnpinPage(current_id, false);
      return current_id;
    }
    page_id_t next_id = reinterpret_cast<InternalPage *>(base)->Lookup(key, comparator_);
    buffer_pool_manager_->UnpinPage(current_id, false);
    current_id = next_id;
  }
  return INVALID_PAGE_ID;
}

INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::FindLeafPage(const KeyType &key, Transaction *txn, bool is_read) -> Page * {
    // 1. 树是空的
    if (root_page_id_ == INVALID_PAGE_ID) {
        return nullptr;
    }

    page_id_t current_id = root_page_id_;
    Page *frame = buffer_pool_manager_->FetchPage(current_id);
    if (frame == nullptr) {
        return nullptr;
    }

    // 2. 给根节点加锁
    if (is_read) {
        frame->RLatch();
    } else {
        frame->WLatch();
    }

    while (current_id != INVALID_PAGE_ID) {
        auto *base = reinterpret_cast<BPlusTreePage *>(frame->GetData());

        // 3. 如果到了叶子节点，直接返回这个带着锁的页面
        if (base->IsLeafPage()) {
            // 注意：这里千万不要 UnpinPage！把带锁的 page 交给上层去处理
            return frame;
        }

        // 4. 如果是内部节点，找下一层的 page_id
        page_id_t next_id = reinterpret_cast<InternalPage *>(base)->Lookup(key, comparator_);
        
        Page *next_frame = buffer_pool_manager_->FetchPage(next_id);
        if (next_frame == nullptr) {
            // 如果没拿到，释放当前锁并 Unpin
            if (is_read) { frame->RUnlatch(); } else { frame->WUnlatch(); }
            buffer_pool_manager_->UnpinPage(current_id, false);
            return nullptr;
        }

        // 5. 给子节点加锁
        if (is_read) {
            next_frame->RLatch();
        } else {
            next_frame->WLatch();
        }

        // 6. 释放父节点的锁（Latch Crabbing 精髓：拿到子节点锁后，就可以放掉父节点的锁了）
        if (is_read) { 
            frame->RUnlatch(); 
        } else { 
            // 提示：严格的写锁并发需要判断“安全节点”，但为了你第一版能先跑通，这里先用读锁的逻辑释放父节点。后续再跟马华敏优化。
            frame->WUnlatch(); 
        }
        
        // 7. 父节点释放锁后，可以 Unpin 了
        buffer_pool_manager_->UnpinPage(current_id, false);

        // 8. 继续往下走
        frame = next_frame;
        current_id = next_id;
    }

    return nullptr;
}

INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::FindLeftmostLeafPage(Transaction *txn, bool is_read) -> Page * {
    // 空树直接返回 nullptr
    if (root_page_id_ == INVALID_PAGE_ID) {
        return nullptr;
    }

    page_id_t current_id = root_page_id_;
    Page *frame = buffer_pool_manager_->FetchPage(current_id);
    if (frame == nullptr) {
        return nullptr;
    }

    // 给根节点加锁
    if (is_read) {
        frame->RLatch();
    } else {
        frame->WLatch();
    }

    while (current_id != INVALID_PAGE_ID) {
        auto *base = reinterpret_cast<BPlusTreePage *>(frame->GetData());

        // 如果到了叶子节点，直接返回
        if (base->IsLeafPage()) {
            return frame;
        }

        // 如果是内部节点，永远找 0 号槽位的子节点（也就是最左边的子节点）
        page_id_t next_id = reinterpret_cast<InternalPage *>(base)->ValueAt(0);
        
        Page *next_frame = buffer_pool_manager_->FetchPage(next_id);
        if (next_frame == nullptr) {
            if (is_read) { frame->RUnlatch(); } else { frame->WUnlatch(); }
            buffer_pool_manager_->UnpinPage(current_id, false);
            return nullptr;
        }

        // 给子节点加锁
        if (is_read) {
            next_frame->RLatch();
        } else {
            next_frame->WLatch();
        }

        // 释放父节点的锁，并 Unpin 父节点
        if (is_read) { frame->RUnlatch(); } else { frame->WUnlatch(); }
        buffer_pool_manager_->UnpinPage(current_id, false);

        // 继续往下走
        frame = next_frame;
        current_id = next_id;
    }

    return nullptr;
}

/*****************************************************************************
 * SEARCH
 *****************************************************************************/
/*
 * Return the only value that associated with input key
 * This method is used for point query
 * @return : true means key exists
 */

/*****************************************************************************
 * INSERTION
 *****************************************************************************/
/*
 * Insert constant key & value pair into b+ tree
 * if current tree is empty, start new tree, update root page id and insert
 * entry, otherwise insert into leaf page.
 * @return: since we only support unique key, if user try to insert duplicate
 * keys return false, otherwise return true.
 */
 INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::GetValue(const KeyType &key, std::vector<ValueType> *result, Transaction *transaction) -> bool {
    // 调用你的并发查找接口 (is_read = true)
    Page *leaf_frame = FindLeafPage(key, transaction, true);
    if (leaf_frame == nullptr) {
        return false; 
    }

    auto *leaf = reinterpret_cast<LeafPage *>(leaf_frame->GetData());
    ValueType value;
    bool found = leaf->Lookup(key, value, comparator_);
    if (found) {
        result->push_back(value);
    }

    // 重要：用完必须解锁并 Unpin
    leaf_frame->RUnlatch(); 
    buffer_pool_manager_->UnpinPage(leaf_frame->GetPageId(), false); 

    return found;
}
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::Insert(const KeyType &key, const ValueType &value, Transaction *transaction) -> bool {
  (void)transaction;

  // Fast path: write-latch only the leaf. An insertion that does not split the leaf
  // changes nothing above it, so the ancestors visited during the descent can be released.
  while (true) {
    page_id_t root_before = root_page_id_;
    Page *leaf_page = FindLeafPage(key, transaction, false);
    if (leaf_page == nullptr) {
      if (!IsEmpty()) {
        return false;  // The root page exists but could not be fetched.
      }
      // No root yet: serialise root creation, then let the next iteration use it.
      std::lock_guard<std::mutex> root_guard(root_latch_);
      if (!IsEmpty()) {
        continue;  // Another thread published a root in the meantime.
      }
      page_id_t root_id = INVALID_PAGE_ID;
      auto *root_frame = buffer_pool_manager_->NewPage(&root_id);
      if (root_frame == nullptr) {
        return false;
      }
      auto *root = reinterpret_cast<LeafPage *>(root_frame->GetData());
      page_id_t parent_id = INVALID_PAGE_ID;
      root->Init(root_id, parent_id, leaf_max_size_);
      root->Insert(key, value, comparator_);
      root_page_id_ = root_id;
      buffer_pool_manager_->UnpinPage(root_id, true);
      UpdateRootPageId(1);
      return true;
    }

    auto *leaf = reinterpret_cast<LeafPage *>(leaf_page->GetData());
    page_id_t leaf_id = leaf_page->GetPageId();
    if (leaf->GetSize() + 1 >= leaf->GetMaxSize()) {
      // Splitting is needed, so release the leaf and use the latched slow path below.
      leaf_page->WUnlatch();
      buffer_pool_manager_->UnpinPage(leaf_id, false);
      break;
    }
    int size_before = leaf->GetSize();
    int size_after = leaf->Insert(key, value, comparator_);
    if (root_before != root_page_id_) {
      // The root was replaced while the leaf was located, so the descent may have
      // started from a stale root: undo and retry from the current root.
      if (size_after != size_before) {
        leaf->RemoveAndDeleteRecord(key, comparator_);
      }
      leaf_page->WUnlatch();
      buffer_pool_manager_->UnpinPage(leaf_id, size_after != size_before);
      continue;
    }
    leaf_page->WUnlatch();
    buffer_pool_manager_->UnpinPage(leaf_id, size_after > size_before);
    return size_after > size_before;
  }

  // Slow path: the leaf will overflow, so the separator may travel up to the root.
  // Latch the whole root-to-leaf path; latches are only ever taken top-down, which
  // rules out deadlocks with the leaf-only fast path.

  std::vector<Page *> path;  // Latched ancestors, root first.
  Page *page = nullptr;
  while (true) {
    page_id_t root_id = root_page_id_;
    page = buffer_pool_manager_->FetchPage(root_id);
    if (page == nullptr) {
      return false;
    }
    page->WLatch();
    if (root_id == root_page_id_) {
      break;
    }
    // The root was replaced while it was being fetched: retry from the new root.
    page->WUnlatch();
    buffer_pool_manager_->UnpinPage(root_id, false);
  }
  auto release_path = [&](bool dirty) {
    if (page != nullptr) {
      page->WUnlatch();
      buffer_pool_manager_->UnpinPage(page->GetPageId(), dirty);
      page = nullptr;
    }
    for (auto it = path.rbegin(); it != path.rend(); ++it) {
      (*it)->WUnlatch();
      buffer_pool_manager_->UnpinPage((*it)->GetPageId(), dirty);
    }
    path.clear();
  };

  while (!reinterpret_cast<BPlusTreePage *>(page->GetData())->IsLeafPage()) {
    page_id_t next_id = reinterpret_cast<InternalPage *>(page->GetData())->Lookup(key, comparator_);
    Page *next = buffer_pool_manager_->FetchPage(next_id);
    if (next == nullptr) {
      release_path(false);
      return false;
    }
    next->WLatch();
    path.push_back(page);
    page = next;
  }

  auto *target = reinterpret_cast<LeafPage *>(page->GetData());
  int size_before = target->GetSize();
  int size_after = target->Insert(key, value, comparator_);
  if (size_after == size_before) {
    release_path(false);
    return false;
  }
  if (size_after < target->GetMaxSize()) {
    // The leaf stopped being full between the two descents; nothing to split.
    release_path(true);
    return true;
  }

  bool ok = true;
  page_id_t right_id = INVALID_PAGE_ID;
  auto *right_frame = buffer_pool_manager_->NewPage(&right_id);
  if (right_frame == nullptr) {
    target->RemoveAndDeleteRecord(key, comparator_);
    release_path(true);
    return false;
  }
  auto *right_leaf = reinterpret_cast<LeafPage *>(right_frame->GetData());
  right_leaf->Init(right_id, target->GetParentPageId(), leaf_max_size_);
  target->MoveHalfTo(right_leaf);
  KeyType separator = right_leaf->KeyAt(0);
  buffer_pool_manager_->UnpinPage(right_id, true);
  page_id_t left_id = page->GetPageId();
  page_id_t sibling_id = right_id;

  int level = static_cast<int>(path.size()) - 1;
  while (true) {
    if (level < 0) {
      // left_id was the root: grow the tree by one level.
      page_id_t new_root_id = INVALID_PAGE_ID;
      auto *new_root_frame = buffer_pool_manager_->NewPage(&new_root_id);
      if (new_root_frame == nullptr) {
        ok = false;
        break;
      }
      auto *new_root = reinterpret_cast<InternalPage *>(new_root_frame->GetData());
      page_id_t parent_id = INVALID_PAGE_ID;
      new_root->Init(new_root_id, parent_id, internal_max_size_);
      new_root->SetSize(2);
      new_root->SetKeyAt(0, KeyType{});  // Slot 0 has no separator.
      new_root->SetValueAt(0, left_id);
      new_root->SetKeyAt(1, separator);
      new_root->SetValueAt(1, sibling_id);
      for (page_id_t child_id : {left_id, sibling_id}) {
        auto *child_frame = buffer_pool_manager_->FetchPage(child_id);
        if (child_frame != nullptr) {
          reinterpret_cast<BPlusTreePage *>(child_frame->GetData())->SetParentPageId(new_root_id);
          buffer_pool_manager_->UnpinPage(child_id, true);
        }
      }
      {
        std::lock_guard<std::mutex> root_guard(root_latch_);
        root_page_id_ = new_root_id;
        UpdateRootPageId(0);
      }
      buffer_pool_manager_->UnpinPage(new_root_id, true);
      break;
    }

    auto *parent = reinterpret_cast<InternalPage *>(path[level]->GetData());
    int parent_size = parent->GetSize();
    int slot = -1;
    for (int i = 0; i < parent_size; ++i) {
      if (parent->ValueAt(i) == left_id) {
        slot = i;
        break;
      }
    }
    BUSTUB_ASSERT(slot >= 0, "the latched parent must still reference the split child");
    if (slot < 0) {
      ok = false;
      break;
    }

    // Insert (separator, sibling_id) right after left_id.
    parent->SetSize(parent_size + 1);
    for (int i = parent_size; i > slot + 1; --i) {
      parent->SetKeyAt(i, parent->KeyAt(i - 1));
      parent->SetValueAt(i, parent->ValueAt(i - 1));
    }
    parent->SetKeyAt(slot + 1, separator);
    parent->SetValueAt(slot + 1, sibling_id);
    auto *sibling_frame = buffer_pool_manager_->FetchPage(sibling_id);
    if (sibling_frame != nullptr) {
      reinterpret_cast<BPlusTreePage *>(sibling_frame->GetData())->SetParentPageId(path[level]->GetPageId());
      buffer_pool_manager_->UnpinPage(sibling_id, true);
    }
    if (parent->GetSize() < parent->GetMaxSize()) {
      break;
    }

    // The parent overflowed as well: split it and promote its middle separator.
    page_id_t new_internal_id = INVALID_PAGE_ID;
    auto *new_frame = buffer_pool_manager_->NewPage(&new_internal_id);
    if (new_frame == nullptr) {
      ok = false;
      break;
    }
    auto *new_internal = reinterpret_cast<InternalPage *>(new_frame->GetData());
    new_internal->Init(new_internal_id, parent->GetParentPageId(), internal_max_size_);
    int total = parent->GetSize();
    int middle = total / 2;
    int moved = total - middle;
    separator = parent->KeyAt(middle);
    new_internal->SetSize(moved);
    new_internal->SetKeyAt(0, KeyType{});  // Slot 0 takes its bound from the promoted key.
    for (int i = 0; i < moved; ++i) {
      new_internal->SetValueAt(i, parent->ValueAt(middle + i));
      if (i > 0) {
        new_internal->SetKeyAt(i, parent->KeyAt(middle + i));
      }
    }
    parent->SetSize(middle);
    for (int i = 0; i < moved; ++i) {
      page_id_t child_id = new_internal->ValueAt(i);
      auto *child_frame = buffer_pool_manager_->FetchPage(child_id);
      if (child_frame != nullptr) {
        reinterpret_cast<BPlusTreePage *>(child_frame->GetData())->SetParentPageId(new_internal_id);
        buffer_pool_manager_->UnpinPage(child_id, true);
      }
    }
    buffer_pool_manager_->UnpinPage(new_internal_id, true);
    left_id = path[level]->GetPageId();
    sibling_id = new_internal_id;
    --level;
  }

  release_path(true);
  return ok;
}

/*****************************************************************************
 * REMOVE
 *****************************************************************************/
// Close a gap in an internal page, keeping the first slot's key invalid.
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::RemoveChild(InternalPage *page, int slot) {
  for (int i = slot; i + 1 < page->GetSize(); ++i) {
    page->SetValueAt(i, page->ValueAt(i + 1));
    page->SetKeyAt(i, i == 0 ? KeyType{} : page->KeyAt(i + 1));
  }
  page->IncreaseSize(-1);
}

INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::FetchTreePage(page_id_t page_id) -> BPlusTreePage * {
  auto *frame = buffer_pool_manager_->FetchPage(page_id);
  return frame == nullptr ? nullptr : reinterpret_cast<BPlusTreePage *>(frame->GetData());
}

INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::FindChildSlot(const InternalPage *parent, page_id_t child_id) -> int {
  for (int i = 0; i < parent->GetSize(); ++i) {
    if (parent->ValueAt(i) == child_id) {
      return i;
    }
  }
  BUSTUB_ASSERT(false, "B+ tree parent does not reference its child");
  return -1;
}

INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::RedistributeInternal(InternalPage *node, InternalPage *sibling, InternalPage *parent,
                                          int separator, bool from_right) {
  int size = node->GetSize();
  node->IncreaseSize(1);
  if (from_right) {
    node->SetValueAt(size, sibling->ValueAt(0));
    node->SetKeyAt(size, parent->KeyAt(separator));
    parent->SetKeyAt(separator, sibling->KeyAt(1));
    RemoveChild(sibling, 0);
    return;
  }

  int last = sibling->GetSize() - 1;
  for (int i = size; i > 0; --i) {
    node->SetValueAt(i, node->ValueAt(i - 1));
    node->SetKeyAt(i, i == 1 ? parent->KeyAt(separator) : node->KeyAt(i - 1));
  }
  node->SetValueAt(0, sibling->ValueAt(last));
  node->SetKeyAt(0, KeyType{});
  parent->SetKeyAt(separator, sibling->KeyAt(last));
  sibling->IncreaseSize(-1);
}

INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::MergeInternal(InternalPage *left, const InternalPage *right, const KeyType &separator) {
  int offset = left->GetSize();
  left->IncreaseSize(right->GetSize());
  for (int i = 0; i < right->GetSize(); ++i) {
    left->SetValueAt(offset + i, right->ValueAt(i));
    left->SetKeyAt(offset + i, i > 0 ? right->KeyAt(i) : separator);
  }
}

// The caller releases the rebalanced pages before fetching their moved children.
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::ReparentChildren(const std::vector<page_id_t> &children, page_id_t parent_id) {
  for (page_id_t child_id : children) {
    auto *child = FetchTreePage(child_id);
    if (child == nullptr) {
      throw Exception("Cannot fetch a moved B+ tree child");
    }
    child->SetParentPageId(parent_id);
    buffer_pool_manager_->UnpinPage(child_id, true);
  }
}

INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::Remove(const KeyType &key, Transaction *transaction) {
  (void)transaction;
  page_id_t leaf_id = FindLeafPage(key);
  if (leaf_id != INVALID_PAGE_ID) {
    RemoveAndRebalance(leaf_id, &key);
  }
}

INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::RemoveAndRebalance(page_id_t node_id, const KeyType *key) -> bool {
  bool expand_unary = key == nullptr;
  auto *node = FetchTreePage(node_id);
  if (node == nullptr) {
    return false;
  }
  auto *leaf = key == nullptr ? nullptr : static_cast<LeafPage *>(node);
  ValueType value;
  if (leaf != nullptr && !leaf->Lookup(*key, value, comparator_)) {
    buffer_pool_manager_->UnpinPage(node_id, false);
    return false;
  }

  // Delay removing the record until the first repair has its pages pinned.
  // Each merge then frees a frame before the next level needs one.
  while (true) {
    int remaining = node->GetSize() - (leaf != nullptr ? 1 : 0);
    if (node->IsRootPage() || (!expand_unary && remaining >= node->GetMinSize())) {
      if (leaf != nullptr) {
        leaf->RemoveAndDeleteRecord(*key, comparator_);
      }
      bool adjust_root = node->IsRootPage() && remaining <= (node->IsLeafPage() ? 0 : 1);
      buffer_pool_manager_->UnpinPage(node_id, leaf != nullptr);
      if (adjust_root) {
        AdjustRoot();
      }
      return true;
    }

    page_id_t parent_id = node->GetParentPageId();
    auto *parent = static_cast<InternalPage *>(FetchTreePage(parent_id));
    if (parent == nullptr) {
      buffer_pool_manager_->UnpinPage(node_id, false);
      return false;
    }

    if (parent->GetSize() == 1) {
      // A small internal page can legally have one child. Expand it first
      // so the node can borrow or merge without dropping a nonempty subtree.
      buffer_pool_manager_->UnpinPage(parent_id, false);
      buffer_pool_manager_->UnpinPage(node_id, false);
      if (!RemoveAndRebalance(parent_id, nullptr)) {
        return false;
      }
      node = FetchTreePage(node_id);
      if (node == nullptr) {
        return false;
      }
      if (leaf != nullptr) {
        leaf = static_cast<LeafPage *>(node);
      }
      continue;
    }

    int slot = FindChildSlot(parent, node_id);
    int sibling_slot = -1;
    BPlusTreePage *sibling = nullptr;
    bool borrow = false;
    for (int candidate : {slot + 1, slot - 1}) {
      if (candidate < 0 || candidate >= parent->GetSize()) {
        continue;
      }
      auto *page = FetchTreePage(parent->ValueAt(candidate));
      if (page == nullptr) {
        buffer_pool_manager_->UnpinPage(parent_id, false);
        buffer_pool_manager_->UnpinPage(node_id, false);
        return false;
      }
      borrow = page->GetSize() > page->GetMinSize();
      if (borrow || sibling_slot < 0) {
        sibling_slot = candidate;
      }
      if (borrow) {
        sibling = page;
        break;
      }
      buffer_pool_manager_->UnpinPage(page->GetPageId(), false);
    }

    if (sibling_slot >= 0 && sibling == nullptr) {
      sibling = FetchTreePage(parent->ValueAt(sibling_slot));
      if (sibling == nullptr) {
        buffer_pool_manager_->UnpinPage(parent_id, false);
        buffer_pool_manager_->UnpinPage(node_id, false);
        return false;
      }
    }

    if (leaf != nullptr) {
      leaf->RemoveAndDeleteRecord(*key, comparator_);
    }
    bool sibling_on_right = sibling_slot > slot;
    int separator = sibling_on_right ? sibling_slot : slot;
    page_id_t sibling_id = sibling->GetPageId();
    page_id_t survivor_id = node_id;
    page_id_t removed_id = INVALID_PAGE_ID;
    std::vector<page_id_t> moved_children;

    if (borrow) {
      if (leaf != nullptr) {
        auto *donor = static_cast<LeafPage *>(sibling);
        if (sibling_on_right) {
          donor->MoveFirstToEndOf(leaf);
          parent->SetKeyAt(separator, donor->KeyAt(0));
        } else {
          donor->MoveLastToFrontOf(leaf);
          parent->SetKeyAt(separator, leaf->KeyAt(0));
        }
      } else {
        auto *recipient = static_cast<InternalPage *>(node);
        auto *donor = static_cast<InternalPage *>(sibling);
        moved_children.push_back(donor->ValueAt(sibling_on_right ? 0 : donor->GetSize() - 1));
        RedistributeInternal(recipient, donor, parent, separator, sibling_on_right);
      }
    } else {
      auto *left = sibling_on_right ? node : sibling;
      auto *right = sibling_on_right ? sibling : node;
      survivor_id = left->GetPageId();
      removed_id = right->GetPageId();
      if (leaf != nullptr) {
        static_cast<LeafPage *>(right)->MoveAllTo(static_cast<LeafPage *>(left));
      } else {
        auto *source = static_cast<InternalPage *>(right);
        moved_children.reserve(source->GetSize());
        for (int i = 0; i < source->GetSize(); ++i) {
          moved_children.push_back(source->ValueAt(i));
        }
        MergeInternal(static_cast<InternalPage *>(left), source, parent->KeyAt(separator));
      }
      RemoveChild(parent, separator);
    }

    buffer_pool_manager_->UnpinPage(node_id, borrow || node_id == survivor_id || leaf != nullptr);
    buffer_pool_manager_->UnpinPage(sibling_id, borrow || sibling_id == survivor_id || leaf != nullptr);
    buffer_pool_manager_->UnpinPage(parent_id, true);
    if (!borrow) {
      buffer_pool_manager_->DeletePage(removed_id);
    }
    ReparentChildren(moved_children, survivor_id);
    if (borrow) {
      return true;
    }

    leaf = nullptr;
    expand_unary = false;
    node_id = parent_id;
    node = FetchTreePage(node_id);
    if (node == nullptr) {
      return false;
    }
  }
}

INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::AdjustRoot() {
  while (auto *root = FetchTreePage(root_page_id_)) {
    page_id_t old_root_id = root_page_id_;
    int size = root->GetSize();
    bool is_leaf = root->IsLeafPage();
    page_id_t child_id = !is_leaf && size == 1 ? static_cast<InternalPage *>(root)->ValueAt(0) : INVALID_PAGE_ID;
    buffer_pool_manager_->UnpinPage(old_root_id, false);
    if (size > (is_leaf ? 0 : 1)) {
      return;
    }
    if (child_id != INVALID_PAGE_ID) {
      ReparentChildren({child_id}, INVALID_PAGE_ID);
    }
    root_page_id_ = child_id;
    UpdateRootPageId(0);
    if (IsEmpty()) {
      // Insert creates a header record when starting an empty tree. Remove the
      // invalid record so the next first insertion can persist its new root.
      auto *frame = buffer_pool_manager_->FetchPage(HEADER_PAGE_ID);
      if (frame != nullptr) {
        auto *header = reinterpret_cast<HeaderPage *>(frame->GetData());
        page_id_t stored_root;
        bool dirty = header->GetRootId(index_name_, &stored_root) && header->DeleteRecord(index_name_);
        buffer_pool_manager_->UnpinPage(HEADER_PAGE_ID, dirty);
      }
    }
    buffer_pool_manager_->DeletePage(old_root_id);
    if (IsEmpty()) {
      return;
    }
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
  // The leftmost leaf is reached by following the first child of every internal page.
  page_id_t current_id = root_page_id_;
  while (current_id != INVALID_PAGE_ID) {
    auto *frame = buffer_pool_manager_->FetchPage(current_id);
    if (frame == nullptr) {
      return End();
    }
    auto *base = reinterpret_cast<BPlusTreePage *>(frame->GetData());
    if (base->IsLeafPage()) {
      buffer_pool_manager_->UnpinPage(current_id, false);
      return INDEXITERATOR_TYPE(buffer_pool_manager_, current_id, 0);
    }
    page_id_t next_id = reinterpret_cast<InternalPage *>(base)->ValueAt(0);
    buffer_pool_manager_->UnpinPage(current_id, false);
    current_id = next_id;
  }
  return End();  // Empty tree.
}

/*
 * Input parameter is low key, find the leaf page that contains the input key
 * first, then construct index iterator
 * @return : index iterator
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::Begin(const KeyType &key) -> INDEXITERATOR_TYPE {
  page_id_t leaf_id = FindLeafPage(key);
  if (leaf_id == INVALID_PAGE_ID) {
    return End();  // Empty tree.
  }
  auto *leaf_frame = buffer_pool_manager_->FetchPage(leaf_id);
  if (leaf_frame == nullptr) {
    return End();
  }
  auto *leaf = reinterpret_cast<LeafPage *>(leaf_frame->GetData());
  int index = leaf->KeyIndex(key, comparator_);  // First entry that is greater than or equal to key.
  page_id_t next_id = leaf->GetNextPageId();
  int leaf_size = leaf->GetSize();
  buffer_pool_manager_->UnpinPage(leaf_id, false);
  if (index < leaf_size) {
    return INDEXITERATOR_TYPE(buffer_pool_manager_, leaf_id, index);
  }
  // Every key of this leaf is smaller than key, so the answer is the first entry of the next leaf.
  if (next_id == INVALID_PAGE_ID) {
    return End();
  }
  return INDEXITERATOR_TYPE(buffer_pool_manager_, next_id, 0);
}

/*
 * Input parameter is void, construct an index iterator representing the end
 * of the key/value pair in the leaf node
 * @return : index iterator
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::End() -> INDEXITERATOR_TYPE {
  // A default constructed iterator is the end position (agreed interface: IndexIterator() == End).
  return INDEXITERATOR_TYPE();
}

/**
 * @return Page id of the root of this tree
 */
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::GetRootPageId() -> page_id_t { return root_page_id_; }

/*****************************************************************************
 * UTILITIES AND DEBUG
 *****************************************************************************/
/*
 * Update/Insert root page id in header page(where page_id = 0, header_page is
 * defined under include/page/header_page.h)
 * Call this method everytime root page id is changed.
 * @parameter: insert_record      default value is false. When set to true,
 * insert a record <index_name, root_page_id> into header page instead of
 * updating it.
 */
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::UpdateRootPageId(int insert_record) {
  auto *header_frame = buffer_pool_manager_->FetchPage(HEADER_PAGE_ID);
  if (header_frame == nullptr) {
    return;
  }
  auto *header_page = reinterpret_cast<HeaderPage *>(header_frame);
  if (insert_record != 0) {
    // create a new record<index_name + root_page_id> in header_page
    header_page->InsertRecord(index_name_, root_page_id_);
  } else {
    // update root_page_id in header_page
    header_page->UpdateRecord(index_name_, root_page_id_);
  }
  buffer_pool_manager_->UnpinPage(HEADER_PAGE_ID, true);
}

/*
 * This method is used for test only
 * Read data from file and insert one by one
 */
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::InsertFromFile(const std::string &file_name, Transaction *transaction) {
  int64_t key;
  std::ifstream input(file_name);
  while (input) {
    input >> key;

    KeyType index_key;
    index_key.SetFromInteger(key);
    RID rid(key);
    Insert(index_key, rid, transaction);
  }
}
/*
 * This method is used for test only
 * Read data from file and remove one by one
 */
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::RemoveFromFile(const std::string &file_name, Transaction *transaction) {
  int64_t key;
  std::ifstream input(file_name);
  while (input) {
    input >> key;
    KeyType index_key;
    index_key.SetFromInteger(key);
    Remove(index_key, transaction);
  }
}

/**
 * This method is used for debug only, You don't need to modify
 */
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::Draw(BufferPoolManager *bpm, const std::string &outf) {
  if (IsEmpty()) {
    LOG_WARN("Draw an empty tree");
    return;
  }
  std::ofstream out(outf);
  out << "digraph G {" << std::endl;
  ToGraph(reinterpret_cast<BPlusTreePage *>(bpm->FetchPage(root_page_id_)->GetData()), bpm, out);
  out << "}" << std::endl;
  out.flush();
  out.close();
}

/**
 * This method is used for debug only, You don't need to modify
 */
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::Print(BufferPoolManager *bpm) {
  if (IsEmpty()) {
    LOG_WARN("Print an empty tree");
    return;
  }
  ToString(reinterpret_cast<BPlusTreePage *>(bpm->FetchPage(root_page_id_)->GetData()), bpm);
}

/**
 * This method is used for debug only, You don't need to modify
 * @tparam KeyType
 * @tparam ValueType
 * @tparam KeyComparator
 * @param page
 * @param bpm
 * @param out
 */
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::ToGraph(BPlusTreePage *page, BufferPoolManager *bpm, std::ofstream &out) const {
  std::string leaf_prefix("LEAF_");
  std::string internal_prefix("INT_");
  if (page->IsLeafPage()) {
    auto *leaf = reinterpret_cast<LeafPage *>(page);
    // Print node name
    out << leaf_prefix << leaf->GetPageId();
    // Print node properties
    out << "[shape=plain color=green ";
    // Print data of the node
    out << "label=<<TABLE BORDER=\"0\" CELLBORDER=\"1\" CELLSPACING=\"0\" CELLPADDING=\"4\">\n";
    // Print data
    out << "<TR><TD COLSPAN=\"" << leaf->GetSize() << "\">P=" << leaf->GetPageId() << "</TD></TR>\n";
    out << "<TR><TD COLSPAN=\"" << leaf->GetSize() << "\">"
        << "max_size=" << leaf->GetMaxSize() << ",min_size=" << leaf->GetMinSize() << ",size=" << leaf->GetSize()
        << "</TD></TR>\n";
    out << "<TR>";
    for (int i = 0; i < leaf->GetSize(); i++) {
      out << "<TD>" << leaf->KeyAt(i) << "</TD>\n";
    }
    out << "</TR>";
    // Print table end
    out << "</TABLE>>];\n";
    // Print Leaf node link if there is a next page
    if (leaf->GetNextPageId() != INVALID_PAGE_ID) {
      out << leaf_prefix << leaf->GetPageId() << " -> " << leaf_prefix << leaf->GetNextPageId() << ";\n";
      out << "{rank=same " << leaf_prefix << leaf->GetPageId() << " " << leaf_prefix << leaf->GetNextPageId() << "};\n";
    }

    // Print parent links if there is a parent
    if (leaf->GetParentPageId() != INVALID_PAGE_ID) {
      out << internal_prefix << leaf->GetParentPageId() << ":p" << leaf->GetPageId() << " -> " << leaf_prefix
          << leaf->GetPageId() << ";\n";
    }
  } else {
    auto *inner = reinterpret_cast<InternalPage *>(page);
    // Print node name
    out << internal_prefix << inner->GetPageId();
    // Print node properties
    out << "[shape=plain color=pink ";  // why not?
    // Print data of the node
    out << "label=<<TABLE BORDER=\"0\" CELLBORDER=\"1\" CELLSPACING=\"0\" CELLPADDING=\"4\">\n";
    // Print data
    out << "<TR><TD COLSPAN=\"" << inner->GetSize() << "\">P=" << inner->GetPageId() << "</TD></TR>\n";
    out << "<TR><TD COLSPAN=\"" << inner->GetSize() << "\">"
        << "max_size=" << inner->GetMaxSize() << ",min_size=" << inner->GetMinSize() << ",size=" << inner->GetSize()
        << "</TD></TR>\n";
    out << "<TR>";
    for (int i = 0; i < inner->GetSize(); i++) {
      out << "<TD PORT=\"p" << inner->ValueAt(i) << "\">";
      if (i > 0) {
        out << inner->KeyAt(i);
      } else {
        out << " ";
      }
      out << "</TD>\n";
    }
    out << "</TR>";
    // Print table end
    out << "</TABLE>>];\n";
    // Print Parent link
    if (inner->GetParentPageId() != INVALID_PAGE_ID) {
      out << internal_prefix << inner->GetParentPageId() << ":p" << inner->GetPageId() << " -> " << internal_prefix
          << inner->GetPageId() << ";\n";
    }
    // Print leaves
    for (int i = 0; i < inner->GetSize(); i++) {
      auto child_page = reinterpret_cast<BPlusTreePage *>(bpm->FetchPage(inner->ValueAt(i))->GetData());
      ToGraph(child_page, bpm, out);
      if (i > 0) {
        auto sibling_page = reinterpret_cast<BPlusTreePage *>(bpm->FetchPage(inner->ValueAt(i - 1))->GetData());
        if (!sibling_page->IsLeafPage() && !child_page->IsLeafPage()) {
          out << "{rank=same " << internal_prefix << sibling_page->GetPageId() << " " << internal_prefix
              << child_page->GetPageId() << "};\n";
        }
        bpm->UnpinPage(sibling_page->GetPageId(), false);
      }
    }
  }
  bpm->UnpinPage(page->GetPageId(), false);
}

/**
 * This function is for debug only, you don't need to modify
 * @tparam KeyType
 * @tparam ValueType
 * @tparam KeyComparator
 * @param page
 * @param bpm
 */
INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::ToString(BPlusTreePage *page, BufferPoolManager *bpm) const {
  if (page->IsLeafPage()) {
    auto *leaf = reinterpret_cast<LeafPage *>(page);
    std::cout << "Leaf Page: " << leaf->GetPageId() << " parent: " << leaf->GetParentPageId()
              << " next: " << leaf->GetNextPageId() << std::endl;
    for (int i = 0; i < leaf->GetSize(); i++) {
      std::cout << leaf->KeyAt(i) << ",";
    }
    std::cout << std::endl;
    std::cout << std::endl;
  } else {
    auto *internal = reinterpret_cast<InternalPage *>(page);
    std::cout << "Internal Page: " << internal->GetPageId() << " parent: " << internal->GetParentPageId() << std::endl;
    for (int i = 0; i < internal->GetSize(); i++) {
      std::cout << internal->KeyAt(i) << ": " << internal->ValueAt(i) << ",";
    }
    std::cout << std::endl;
    std::cout << std::endl;
    for (int i = 0; i < internal->GetSize(); i++) {
      ToString(reinterpret_cast<BPlusTreePage *>(bpm->FetchPage(internal->ValueAt(i))->GetData()), bpm);
    }
  }
  bpm->UnpinPage(page->GetPageId(), false);
}

template class BPlusTree<GenericKey<4>, RID, GenericComparator<4>>;
template class BPlusTree<GenericKey<8>, RID, GenericComparator<8>>;
template class BPlusTree<GenericKey<16>, RID, GenericComparator<16>>;
template class BPlusTree<GenericKey<32>, RID, GenericComparator<32>>;
template class BPlusTree<GenericKey<64>, RID, GenericComparator<64>>;

}  // namespace bustub
