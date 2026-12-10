/**
 * index_iterator.cpp
 */
#include "storage/index/index_iterator.h"

#include <stdexcept>
#include <utility>

#include "buffer/buffer_pool_manager.h"

namespace bustub {

INDEX_TEMPLATE_ARGUMENTS
INDEXITERATOR_TYPE::IndexIterator() = default;

INDEX_TEMPLATE_ARGUMENTS
INDEXITERATOR_TYPE::IndexIterator(BufferPoolManager *bpm, page_id_t page_id, int index) {
  if (page_id == INVALID_PAGE_ID) {
    return;
  }
  if (bpm == nullptr) {
    throw std::invalid_argument("A B+ tree iterator requires a buffer pool");
  }
  bpm_ = bpm;
  auto *leaf = FetchLeaf(page_id);
  if (index < 0 || index >= leaf->GetSize()) {
    bpm_->UnpinPage(page_id, false);
    throw std::out_of_range("B+ tree iterator index is outside the leaf");
  }
  leaf_ = leaf;
  page_id_ = page_id;
  index_ = index;
}

INDEX_TEMPLATE_ARGUMENTS
INDEXITERATOR_TYPE::~IndexIterator() noexcept { Release(); }

INDEX_TEMPLATE_ARGUMENTS
INDEXITERATOR_TYPE::IndexIterator(const IndexIterator &other)
    : IndexIterator(other.bpm_, other.page_id_, other.index_) {}

INDEX_TEMPLATE_ARGUMENTS
auto INDEXITERATOR_TYPE::operator=(const IndexIterator &other) -> IndexIterator & {
  if (this != &other) {
    // Acquire the replacement pin before releasing the current one.
    IndexIterator copy(other);
    *this = std::move(copy);
  }
  return *this;
}

INDEX_TEMPLATE_ARGUMENTS
INDEXITERATOR_TYPE::IndexIterator(IndexIterator &&other) noexcept { *this = std::move(other); }

INDEX_TEMPLATE_ARGUMENTS
auto INDEXITERATOR_TYPE::operator=(IndexIterator &&other) noexcept -> IndexIterator & {
  if (this != &other) {
    Release();
    bpm_ = std::exchange(other.bpm_, nullptr);
    leaf_ = std::exchange(other.leaf_, nullptr);
    page_id_ = std::exchange(other.page_id_, INVALID_PAGE_ID);
    index_ = std::exchange(other.index_, 0);
  }
  return *this;
}

INDEX_TEMPLATE_ARGUMENTS
auto INDEXITERATOR_TYPE::FetchLeaf(page_id_t page_id) const -> const LeafPage * {
  auto *page = bpm_->FetchPage(page_id);
  if (page == nullptr) {
    throw std::runtime_error("Cannot fetch B+ tree iterator leaf");
  }
  auto *leaf = reinterpret_cast<const LeafPage *>(page->GetData());
  if (!leaf->IsLeafPage()) {
    bpm_->UnpinPage(page_id, false);
    throw std::invalid_argument("B+ tree iterator requires a leaf page");
  }
  return leaf;
}

INDEX_TEMPLATE_ARGUMENTS
void INDEXITERATOR_TYPE::Release() noexcept {
  if (!IsEnd()) {
    bpm_->UnpinPage(page_id_, false);
  }
  bpm_ = nullptr;
  leaf_ = nullptr;
  page_id_ = INVALID_PAGE_ID;
  index_ = 0;
}

INDEX_TEMPLATE_ARGUMENTS
auto INDEXITERATOR_TYPE::IsEnd() const -> bool { return page_id_ == INVALID_PAGE_ID; }

INDEX_TEMPLATE_ARGUMENTS
auto INDEXITERATOR_TYPE::operator*() const -> const MappingType & {
  if (IsEnd()) {
    throw std::out_of_range("Cannot dereference the end of a B+ tree");
  }
  return leaf_->GetItem(index_);
}

INDEX_TEMPLATE_ARGUMENTS
auto INDEXITERATOR_TYPE::operator++() -> INDEXITERATOR_TYPE & {
  if (IsEnd()) {
    return *this;
  }
  if (index_ + 1 < leaf_->GetSize()) {
    ++index_;
    return *this;
  }

  // Keep the original pin until a successor is ready, so a failed fetch
  // leaves the iterator at the same position and the caller can retry.
  page_id_t next_id = leaf_->GetNextPageId();
  while (next_id != INVALID_PAGE_ID) {
    auto *next = FetchLeaf(next_id);
    if (next->GetSize() > 0) {
      bpm_->UnpinPage(page_id_, false);
      leaf_ = next;
      page_id_ = next_id;
      index_ = 0;
      return *this;
    }
    page_id_t empty_id = next_id;
    next_id = next->GetNextPageId();
    bpm_->UnpinPage(empty_id, false);
  }
  Release();
  return *this;
}

INDEX_TEMPLATE_ARGUMENTS
auto INDEXITERATOR_TYPE::operator++(int) -> INDEXITERATOR_TYPE {
  IndexIterator previous(*this);
  ++(*this);
  return previous;
}

INDEX_TEMPLATE_ARGUMENTS
auto INDEXITERATOR_TYPE::operator==(const IndexIterator &other) const -> bool {
  return page_id_ == other.page_id_ && index_ == other.index_;
}

INDEX_TEMPLATE_ARGUMENTS
auto INDEXITERATOR_TYPE::operator!=(const IndexIterator &other) const -> bool { return !(*this == other); }

template class IndexIterator<GenericKey<4>, RID, GenericComparator<4>>;

template class IndexIterator<GenericKey<8>, RID, GenericComparator<8>>;

template class IndexIterator<GenericKey<16>, RID, GenericComparator<16>>;

template class IndexIterator<GenericKey<32>, RID, GenericComparator<32>>;

template class IndexIterator<GenericKey<64>, RID, GenericComparator<64>>;

}  // namespace bustub
