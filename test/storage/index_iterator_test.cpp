#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "buffer/buffer_pool_manager_instance.h"
#include "gtest/gtest.h"
#include "storage/index/index_iterator.h"
#include "test_util.h"  // NOLINT

namespace bustub {
namespace {

using Key = GenericKey<8>;
using Comparator = GenericComparator<8>;
using Leaf = BPlusTreeLeafPage<Key, RID, Comparator>;
using Iterator = IndexIterator<Key, RID, Comparator>;

class IndexIteratorTest : public testing::Test {
 protected:
  IndexIteratorTest()
      : file_stem_("index_iterator_" + std::string(testing::UnitTest::GetInstance()->current_test_info()->name())),
        disk_(file_stem_ + ".db"),
        bpm_(4, &disk_),
        schema_(ParseCreateStatement("a bigint")),
        comparator_(schema_.get()) {}

  void SetUp() override {
    auto *last = NewLeaf(&last_id_);
    ASSERT_NE(last, nullptr);
    Insert(last, 30);
    ASSERT_TRUE(bpm_.UnpinPage(last_id_, true));

    auto *empty = NewLeaf(&empty_id_);
    ASSERT_NE(empty, nullptr);
    empty->SetNextPageId(last_id_);
    ASSERT_TRUE(bpm_.UnpinPage(empty_id_, true));

    auto *first = NewLeaf(&first_id_);
    ASSERT_NE(first, nullptr);
    Insert(first, 10);
    Insert(first, 20);
    first->SetNextPageId(empty_id_);
    ASSERT_TRUE(bpm_.UnpinPage(first_id_, true));
  }

  void TearDown() override {
    for (size_t i = 0; i < bpm_.GetPoolSize(); ++i) {
      EXPECT_EQ(bpm_.GetPages()[i].GetPinCount(), 0);
    }
    disk_.ShutDown();
    std::remove((file_stem_ + ".db").c_str());
    std::remove((file_stem_ + ".log").c_str());
  }

  auto NewLeaf(page_id_t *id) -> Leaf * {
    auto *frame = bpm_.NewPage(id);
    if (frame == nullptr) {
      return nullptr;
    }
    auto *leaf = reinterpret_cast<Leaf *>(frame->GetData());
    leaf->Init(*id, INVALID_PAGE_ID, 4);
    return leaf;
  }

  void Insert(Leaf *leaf, int value) {
    Key key;
    key.SetFromInteger(value);
    leaf->Insert(key, RID(0, value), comparator_);
  }

  auto PinCount(page_id_t id) -> int {
    for (size_t i = 0; i < bpm_.GetPoolSize(); ++i) {
      auto &page = bpm_.GetPages()[i];
      if (page.GetPageId() == id) {
        return page.GetPinCount();
      }
    }
    return 0;
  }

  std::string file_stem_;
  DiskManager disk_;
  BufferPoolManagerInstance bpm_;
  std::unique_ptr<Schema> schema_;
  Comparator comparator_;
  page_id_t first_id_{INVALID_PAGE_ID};
  page_id_t empty_id_{INVALID_PAGE_ID};
  page_id_t last_id_{INVALID_PAGE_ID};
};

TEST_F(IndexIteratorTest, EndAndPositionComparisons) {
  Iterator end;
  EXPECT_TRUE(end.IsEnd());
  EXPECT_EQ(end, Iterator(&bpm_, INVALID_PAGE_ID, 0));
  EXPECT_EQ(++end, Iterator());
  EXPECT_NE(Iterator(&bpm_, first_id_, 0), Iterator(&bpm_, first_id_, 1));
  EXPECT_NE(Iterator(&bpm_, first_id_, 0), Iterator(&bpm_, last_id_, 0));
  EXPECT_EQ(Iterator(&bpm_, first_id_, 0), Iterator(&bpm_, first_id_, 0));
}

TEST_F(IndexIteratorTest, ScanWithinAndAcrossLeaves) {
  Iterator it(&bpm_, first_id_, 0);
  auto *frame = bpm_.FetchPage(first_id_);
  ASSERT_NE(frame, nullptr);
  auto *leaf = reinterpret_cast<const Leaf *>(frame->GetData());
  EXPECT_EQ(&*it, &leaf->GetItem(0));
  EXPECT_TRUE(bpm_.UnpinPage(first_id_, false));
  EXPECT_EQ((*it).first.ToString(), 10);
  EXPECT_EQ((*it).second, RID(0, 10));

  auto previous = it++;
  EXPECT_EQ((*previous).first.ToString(), 10);
  EXPECT_EQ((*it).first.ToString(), 20);
  EXPECT_EQ(PinCount(first_id_), 2);
  previous = Iterator();

  EXPECT_EQ((*++it).first.ToString(), 30);
  EXPECT_EQ(PinCount(first_id_), 0);
  EXPECT_EQ(PinCount(empty_id_), 0);
  EXPECT_EQ(PinCount(last_id_), 1);

  EXPECT_EQ((*it++).first.ToString(), 30);
  EXPECT_TRUE(it.IsEnd());
  EXPECT_EQ(it, Iterator());
  EXPECT_EQ(PinCount(last_id_), 0);
}

TEST_F(IndexIteratorTest, CopyOwnsIndependentPin) {
  Iterator original(&bpm_, first_id_, 0);
  Iterator assigned(&bpm_, last_id_, 0);
  {
    Iterator copy(original);
    EXPECT_EQ(PinCount(first_id_), 2);
    ++copy;
    EXPECT_NE(copy, original);

    assigned = copy;
    EXPECT_EQ(assigned, copy);
    EXPECT_EQ(PinCount(first_id_), 3);
    EXPECT_EQ(PinCount(last_id_), 0);

    auto &same = assigned;
    assigned = same;
    EXPECT_EQ(PinCount(first_id_), 3);
  }
  EXPECT_EQ(PinCount(first_id_), 2);
  EXPECT_EQ((*assigned).first.ToString(), 20);
  const Iterator end;
  assigned = end;
  EXPECT_EQ(assigned, end);
  EXPECT_EQ(PinCount(first_id_), 1);
}

TEST_F(IndexIteratorTest, MoveTransfersPin) {
  Iterator original(&bpm_, first_id_, 1);
  Iterator moved(std::move(original));
  EXPECT_TRUE(original.IsEnd());
  EXPECT_EQ(PinCount(first_id_), 1);

  Iterator assigned(&bpm_, last_id_, 0);
  assigned = std::move(moved);
  EXPECT_TRUE(moved.IsEnd());
  EXPECT_EQ(PinCount(last_id_), 0);
  EXPECT_EQ(PinCount(first_id_), 1);

  auto &same = assigned;
  assigned = std::move(same);
  EXPECT_EQ((*assigned).first.ToString(), 20);
  EXPECT_EQ(PinCount(first_id_), 1);
}

TEST_F(IndexIteratorTest, InvalidIndexReleasesPin) {
  EXPECT_THROW(Iterator(&bpm_, first_id_, -1), std::out_of_range);
  EXPECT_THROW(Iterator(&bpm_, first_id_, 2), std::out_of_range);
  EXPECT_THROW(Iterator(&bpm_, empty_id_, 0), std::out_of_range);
  EXPECT_EQ(PinCount(first_id_), 0);
  EXPECT_EQ(PinCount(empty_id_), 0);
}

TEST_F(IndexIteratorTest, FailedPageSwitchKeepsCurrentPin) {
  Iterator it(&bpm_, first_id_, 1);
  page_id_t pinned[3];
  for (auto &id : pinned) {
    ASSERT_NE(bpm_.NewPage(&id), nullptr);
  }
  EXPECT_THROW(++it, std::runtime_error);
  EXPECT_EQ((*it).first.ToString(), 20);
  EXPECT_EQ(PinCount(first_id_), 1);
  for (auto id : pinned) {
    EXPECT_TRUE(bpm_.UnpinPage(id, false));
  }
  EXPECT_EQ((*++it).first.ToString(), 30);
}

}  // namespace
}  // namespace bustub
