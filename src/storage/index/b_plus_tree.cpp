#include <algorithm>
#include <fstream>
#include <functional>
#include <mutex>  // NOLINT
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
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
  (void)txn;
  while (true) {
    page_id_t root_id = root_page_id_;
    if (root_id == INVALID_PAGE_ID) {
      return nullptr;
    }

    Page *frame = buffer_pool_manager_->FetchPage(root_id);
    if (frame == nullptr) {
      return nullptr;
    }

    if (is_read) {
      frame->RLatch();
    } else {
      frame->WLatch();
    }

    if (root_id != root_page_id_) {
      if (is_read) {
        frame->RUnlatch();
      } else {
        frame->WUnlatch();
      }
      buffer_pool_manager_->UnpinPage(root_id, false);
      continue;
    }

    page_id_t current_id = root_id;
    while (current_id != INVALID_PAGE_ID) {
      auto *base = reinterpret_cast<BPlusTreePage *>(frame->GetData());
      if (base->IsLeafPage()) {
        return frame;
      }

      page_id_t next_id = reinterpret_cast<InternalPage *>(base)->Lookup(key, comparator_);
      Page *next_frame = buffer_pool_manager_->FetchPage(next_id);
      if (next_frame == nullptr) {
        if (is_read) {
          frame->RUnlatch();
        } else {
          frame->WUnlatch();
        }
        buffer_pool_manager_->UnpinPage(current_id, false);
        return nullptr;
      }

      if (is_read) {
        next_frame->RLatch();
      } else {
        next_frame->WLatch();
      }

      if (is_read) {
        frame->RUnlatch();
      } else {
        frame->WUnlatch();
      }
      buffer_pool_manager_->UnpinPage(current_id, false);

      frame = next_frame;
      current_id = next_id;
    }

    return nullptr;
  }
}

INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::FindLeftmostLeafPage(Transaction *txn, bool is_read) -> Page * {
  (void)txn;
  while (true) {
    page_id_t root_id = root_page_id_;
    if (root_id == INVALID_PAGE_ID) {
      return nullptr;
    }

    Page *frame = buffer_pool_manager_->FetchPage(root_id);
    if (frame == nullptr) {
      return nullptr;
    }

    if (is_read) {
      frame->RLatch();
    } else {
      frame->WLatch();
    }

    if (root_id != root_page_id_) {
      if (is_read) {
        frame->RUnlatch();
      } else {
        frame->WUnlatch();
      }
      buffer_pool_manager_->UnpinPage(root_id, false);
      continue;
    }

    page_id_t current_id = root_id;
    while (current_id != INVALID_PAGE_ID) {
      auto *base = reinterpret_cast<BPlusTreePage *>(frame->GetData());
      if (base->IsLeafPage()) {
        return frame;
      }

      page_id_t next_id = reinterpret_cast<InternalPage *>(base)->ValueAt(0);
      Page *next_frame = buffer_pool_manager_->FetchPage(next_id);
      if (next_frame == nullptr) {
        if (is_read) {
          frame->RUnlatch();
        } else {
          frame->WUnlatch();
        }
        buffer_pool_manager_->UnpinPage(current_id, false);
        return nullptr;
      }

      if (is_read) {
        next_frame->RLatch();
      } else {
        next_frame->WLatch();
      }

      if (is_read) {
        frame->RUnlatch();
      } else {
        frame->WUnlatch();
      }
      buffer_pool_manager_->UnpinPage(current_id, false);

      frame = next_frame;
      current_id = next_id;
    }

    return nullptr;
  }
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
  if (result == nullptr) {
    return false;
  }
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

// Owns just this operation's suffix of the transaction page set.
INDEX_TEMPLATE_ARGUMENTS
class BPLUSTREE_TYPE::DeleteContext {
 public:
  DeleteContext(BufferPoolManager *bpm, Transaction *txn)
      : bpm_(bpm),
        txn_(txn == nullptr ? &local_txn_.emplace(INVALID_TXN_ID) : txn),
        path_(*txn_->GetPageSet()),
        start_(path_.size()) {}

  ~DeleteContext() {
    ReleasePath();
    while (!held_.empty()) {
      Release(held_.begin()->second.page);
    }
    // A traversal can have pinned the former root before noticing its replacement.
    // Those traversals can finish now that all our latches have been released.
    for (auto id : retired_) {
      while (!bpm_->DeletePage(id)) {
        std::this_thread::yield();
      }
      txn_->GetDeletedPageSet()->erase(id);
    }
  }

  auto Lock(page_id_t id) -> Page * {
    auto it = held_.find(id);
    if (it != held_.end()) {
      return it->second.page;
    }
    auto *page = bpm_->FetchPage(id);
    if (page != nullptr) {
      page->WLatch();
      held_.emplace(id, HeldPage{page, false});
    }
    return page;
  }

  // A structural repair can use the buffer space returned by a lower merge.
  auto LockAfterMerge(page_id_t id) -> Page * {
    auto *page = Lock(id);
    while (page == nullptr) {
      std::this_thread::yield();
      page = Lock(id);
    }
    return page;
  }

  void Release(Page *page) {
    auto id = page->GetPageId();
    bool dirty = held_.at(id).dirty;
    held_.erase(id);
    page->WUnlatch();
    bpm_->UnpinPage(id, dirty);
  }

  void Dirty(Page *page) { held_.at(page->GetPageId()).dirty = true; }

  void Retire(Page *page) {
    auto id = page->GetPageId();
    if (txn_->GetDeletedPageSet()->count(id) == 0) {
      txn_->AddIntoDeletedPageSet(id);
      retired_.push_back(id);
    }
    Release(page);
  }

  void Push(Page *page) { txn_->AddIntoPageSet(page); }
  void Pop() { path_.pop_back(); }
  auto Size() const -> size_t { return path_.size() - start_; }
  auto At(size_t level) -> Page *& { return path_.at(start_ + level); }
  auto Level(Page *page) -> size_t {
    size_t level = 0;
    while (At(level) != page) {
      ++level;
    }
    return level;
  }

  void DropRoot() {
    auto *root = At(0);
    path_.erase(path_.begin() + start_);
    Retire(root);
  }

  void ReleasePath() {
    for (size_t i = 0; i < Size(); ++i) {
      Release(At(i));
    }
    path_.erase(path_.begin() + start_, path_.end());
  }

  static auto Node(Page *page) -> BPlusTreePage * { return reinterpret_cast<BPlusTreePage *>(page->GetData()); }
  static auto Internal(Page *page) -> InternalPage * { return reinterpret_cast<InternalPage *>(page->GetData()); }

  // Moved children can include a still-latched page on a unary descent.
  void Reparent(page_id_t id, page_id_t parent_id) {
    bool already_held = held_.count(id) != 0;
    auto *page = LockAfterMerge(id);
    Node(page)->SetParentPageId(parent_id);
    Dirty(page);
    if (!already_held) {
      Release(page);
    }
  }

 private:
  struct HeldPage {
    Page *page;
    bool dirty;
  };
  BufferPoolManager *bpm_;
  std::optional<Transaction> local_txn_;
  Transaction *txn_;
  std::deque<Page *> &path_;
  size_t start_;
  std::unordered_map<page_id_t, HeldPage> held_;
  std::vector<page_id_t> retired_;
};

INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::FindDeleteLeaf(const KeyType &key, DeleteContext &ctx) -> Page * {
  Page *page;
  while (true) {
    page_id_t root_id = root_page_id_;
    if (root_id == INVALID_PAGE_ID || (page = ctx.Lock(root_id)) == nullptr) {
      return nullptr;
    }
    if (root_id == root_page_id_) {
      break;
    }
    ctx.Release(page);
  }

  while (!DeleteContext::Node(page)->IsLeafPage()) {
    ctx.Push(page);
    auto *child = ctx.Lock(DeleteContext::Internal(page)->Lookup(key, comparator_));
    if (child == nullptr) {
      return nullptr;
    }
    auto *node = DeleteContext::Node(child);
    if (node->GetSize() > node->GetMinSize()) {
      ctx.ReleasePath();
    }
    page = child;
  }
  ctx.Push(page);
  return page;
}

// Examine the right sibling first, then the left, retaining only the selected latch.
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::ChooseDeleteSibling(DeleteContext &ctx, size_t level, bool after_merge) -> DeleteRepair {
  auto *parent = DeleteContext::Internal(ctx.At(level - 1));
  int slot = FindChildSlot(parent, ctx.At(level)->GetPageId());
  int merge_slot = -1;
  auto lock_sibling = [&](int index) {
    auto id = parent->ValueAt(index);
    return after_merge ? ctx.LockAfterMerge(id) : ctx.Lock(id);
  };
  for (int candidate : {slot + 1, slot - 1}) {
    if (candidate < 0 || candidate >= parent->GetSize()) {
      continue;
    }
    auto *sibling = lock_sibling(candidate);
    if (sibling == nullptr) {
      return {};
    }
    auto *node = DeleteContext::Node(sibling);
    if (node->GetSize() > node->GetMinSize()) {
      return {sibling, std::max(slot, candidate), candidate > slot, true};
    }
    if (merge_slot < 0) {
      merge_slot = candidate;
    }
    ctx.Release(sibling);
  }
  if (merge_slot < 0) {
    return {};
  }
  return {lock_sibling(merge_slot), std::max(slot, merge_slot), merge_slot > slot, false};
}

INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::ApplyDeleteRepair(DeleteContext &ctx, size_t level, const DeleteRepair &repair) -> Page * {
  auto *page = ctx.At(level);
  auto *parent_page = ctx.At(level - 1);
  auto *parent = DeleteContext::Internal(parent_page);
  auto *sibling = repair.sibling;
  bool leaf = DeleteContext::Node(page)->IsLeafPage();
  ctx.Dirty(parent_page);
  if (repair.borrow) {
    ctx.Dirty(page);
    ctx.Dirty(sibling);
    if (leaf) {
      auto *recipient = reinterpret_cast<LeafPage *>(page->GetData());
      auto *donor = reinterpret_cast<LeafPage *>(sibling->GetData());
      if (repair.from_right) {
        donor->MoveFirstToEndOf(recipient);
        parent->SetKeyAt(repair.separator, donor->KeyAt(0));
      } else {
        donor->MoveLastToFrontOf(recipient);
        parent->SetKeyAt(repair.separator, recipient->KeyAt(0));
      }
    } else {
      auto *donor = DeleteContext::Internal(sibling);
      auto moved = donor->ValueAt(repair.from_right ? 0 : donor->GetSize() - 1);
      RedistributeInternal(DeleteContext::Internal(page), donor, parent, repair.separator, repair.from_right);
      ctx.Reparent(moved, page->GetPageId());
    }
    ctx.Release(sibling);
    return page;
  }

  auto *left = repair.from_right ? page : sibling;
  auto *right = repair.from_right ? sibling : page;
  int moved_start = DeleteContext::Node(left)->GetSize();
  ctx.Dirty(left);
  if (leaf) {
    ctx.Dirty(right);
    reinterpret_cast<LeafPage *>(right->GetData())->MoveAllTo(reinterpret_cast<LeafPage *>(left->GetData()));
  } else {
    MergeInternal(DeleteContext::Internal(left), DeleteContext::Internal(right), parent->KeyAt(repair.separator));
  }
  RemoveChild(parent, repair.separator);
  ctx.At(level) = left;
  ctx.Retire(right);
  if (!leaf) {
    auto *survivor = DeleteContext::Internal(left);
    for (int i = moved_start; i < survivor->GetSize(); ++i) {
      ctx.Reparent(survivor->ValueAt(i), left->GetPageId());
    }
  }
  return left;
}

// A legal unary internal page has a minimum of one child. Expand it from
// above before repairing its child; this preserves even a nonempty leaf.
INDEX_TEMPLATE_ARGUMENTS
auto BPLUSTREE_TYPE::ExpandDeleteParent(DeleteContext &ctx, Page *child) -> bool {
  size_t level = ctx.Level(child);
  auto *parent = ctx.At(level - 1);
  if (DeleteContext::Node(parent)->GetSize() > 1) {
    return true;
  }
  if (!ExpandDeleteParent(ctx, parent)) {
    return false;
  }
  level = ctx.Level(child) - 1;
  auto repair = ChooseDeleteSibling(ctx, level, false);
  if (repair.sibling == nullptr) {
    return false;
  }

  auto *grandparent = ctx.At(level - 1);
  bool shrink =
      !repair.borrow && grandparent->GetPageId() == root_page_id_ && DeleteContext::Node(grandparent)->GetSize() == 2;
  // A unary expansion still has its lower path pinned. Reserve the borrowed
  // child before changing any slots, even with a small buffer pool.
  Page *borrowed = nullptr;
  if (repair.borrow) {
    auto *donor = DeleteContext::Internal(repair.sibling);
    borrowed = ctx.Lock(donor->ValueAt(repair.from_right ? 0 : donor->GetSize() - 1));
    if (borrowed == nullptr) {
      return false;
    }
  }

  auto *survivor = ApplyDeleteRepair(ctx, level, repair);
  if (borrowed != nullptr) {
    ctx.Release(borrowed);
  }
  if (shrink) {
    AdjustRoot(ctx, ctx.LockAfterMerge(HEADER_PAGE_ID), survivor);
  }
  return true;
}

INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::Remove(const KeyType &key, Transaction *transaction) {
  DeleteContext ctx(buffer_pool_manager_, transaction);
  auto *page = FindDeleteLeaf(key, ctx);
  if (page == nullptr) {
    return;
  }
  auto *leaf = reinterpret_cast<LeafPage *>(page->GetData());
  ValueType value;
  if (!leaf->Lookup(key, value, comparator_)) {
    return;
  }

  bool underflow = page->GetPageId() != root_page_id_ && leaf->GetSize() <= leaf->GetMinSize();
  if (underflow && !ExpandDeleteParent(ctx, page)) {
    return;
  }
  if (page->GetPageId() == root_page_id_ && leaf->GetSize() == 1) {
    auto *header = ctx.Lock(HEADER_PAGE_ID);
    if (header == nullptr) {
      return;
    }
    leaf->RemoveAndDeleteRecord(key, comparator_);
    ctx.Dirty(page);
    AdjustRoot(ctx, header, nullptr);
    return;
  }

  DeleteRepair repair;
  if (underflow) {
    repair = ChooseDeleteSibling(ctx, ctx.Size() - 1, false);
    if (repair.sibling == nullptr) {
      return;
    }
  }
  leaf->RemoveAndDeleteRecord(key, comparator_);
  ctx.Dirty(page);
  if (!underflow) {
    return;
  }

  while (true) {
    auto *survivor = ApplyDeleteRepair(ctx, ctx.Size() - 1, repair);
    ctx.Pop();
    auto *parent = ctx.At(ctx.Size() - 1);
    auto *parent_node = DeleteContext::Node(parent);
    if (parent->GetPageId() == root_page_id_ && parent_node->GetSize() == 1) {
      AdjustRoot(ctx, ctx.LockAfterMerge(HEADER_PAGE_ID), survivor);
      ctx.Release(survivor);
      return;
    }
    ctx.Release(survivor);
    if (repair.borrow || parent->GetPageId() == root_page_id_ || parent_node->GetSize() >= parent_node->GetMinSize()) {
      return;
    }
    repair = ChooseDeleteSibling(ctx, ctx.Size() - 1, true);
  }
}

INDEX_TEMPLATE_ARGUMENTS
void BPLUSTREE_TYPE::AdjustRoot(DeleteContext &ctx, Page *header, Page *child) {
  // Insert publishes while holding the old root page latch, then root_latch_.
  // Match that order and publish only once the header and child are updated.
  {
    std::lock_guard<std::mutex> root_guard(root_latch_);
    auto *record = reinterpret_cast<HeaderPage *>(header->GetData());
    if (child == nullptr) {
      page_id_t old_id;
      if (record->GetRootId(index_name_, &old_id)) {
        record->DeleteRecord(index_name_);
        ctx.Dirty(header);
      }
      root_page_id_ = INVALID_PAGE_ID;
    } else {
      DeleteContext::Node(child)->SetParentPageId(INVALID_PAGE_ID);
      ctx.Dirty(child);
      if (record->UpdateRecord(index_name_, child->GetPageId())) {
        ctx.Dirty(header);
      }
      root_page_id_ = child->GetPageId();
    }
  }
  ctx.Release(header);
  ctx.DropRoot();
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
