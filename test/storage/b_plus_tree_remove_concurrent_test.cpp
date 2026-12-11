#include <array>
#include <atomic>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "buffer/buffer_pool_manager_instance.h"
#include "gtest/gtest.h"
#include "storage/index/b_plus_tree.h"
#include "test_util.h"  // NOLINT

namespace bustub {
namespace {

using Key = GenericKey<8>;
using Comparator = GenericComparator<8>;
using Tree = BPlusTree<Key, RID, Comparator>;

auto MakeKey(int value) -> Key {
  Key key;
  key.SetFromInteger(value);
  return key;
}

template <typename Job>
void RunTogether(int count, Job job) {
  std::atomic<int> ready{0};
  std::vector<std::thread> workers;
  for (int id = 0; id < count; ++id) {
    workers.emplace_back([&, id] {
      ++ready;
      while (ready.load() < count) {
        std::this_thread::yield();
      }
      job(id);
    });
  }
  for (auto &worker : workers) {
    worker.join();
  }
}

class ConcurrentRemoveTest : public testing::Test {
 protected:
  ConcurrentRemoveTest()
      : file_stem_("concurrent_remove_" + std::string(testing::UnitTest::GetInstance()->current_test_info()->name())),
        disk_(file_stem_ + ".db"),
        schema_(ParseCreateStatement("a bigint")),
        comparator_(schema_.get()) {}

  void TearDown() override {
    disk_.ShutDown();
    std::remove((file_stem_ + ".db").c_str());
    std::remove((file_stem_ + ".log").c_str());
  }

  static void InitializeHeader(BufferPoolManagerInstance &bpm) {
    page_id_t id;
    ASSERT_NE(bpm.NewPage(&id), nullptr);
    ASSERT_EQ(id, HEADER_PAGE_ID);
    EXPECT_TRUE(bpm.UnpinPage(id, true));
  }

  static void ExpectNoPins(BufferPoolManagerInstance &bpm) {
    for (size_t i = 0; i < bpm.GetPoolSize(); ++i) {
      EXPECT_EQ(bpm.GetPages()[i].GetPinCount(), 0);
    }
  }

  static void ExpectScan(Tree &tree, const std::vector<int> &expected) {
    std::vector<int> actual;
    for (auto it = tree.Begin(); it != tree.End(); ++it) {
      actual.push_back((*it).first.ToString());
      EXPECT_EQ((*it).second, RID(0, actual.back()));
      ASSERT_LE(actual.size(), expected.size());
    }
    EXPECT_EQ(actual, expected);
  }

  std::string file_stem_;
  DiskManager disk_;
  std::unique_ptr<Schema> schema_;
  Comparator comparator_;
};

TEST_F(ConcurrentRemoveTest, ConcurrentCascadesAndRootRecreation) {
  BufferPoolManagerInstance bpm(32, &disk_);
  InitializeHeader(bpm);
  Tree tree("remove_cascade", &bpm, comparator_, 4, 4);
  constexpr int count = 96;
  for (int round = 0; round < 5; ++round) {
    for (int key = 1; key <= count; ++key) {
      ASSERT_TRUE(tree.Insert(MakeKey(key), RID(0, key)));
    }
    RunTogether(4, [&](int worker) {
      Transaction txn(worker);
      for (int key = worker + 1; key <= count; key += 4) {
        tree.Remove(MakeKey(key), worker % 2 == 0 ? &txn : nullptr);
        tree.Remove(MakeKey(count / 2), &txn);
      }
      EXPECT_TRUE(txn.GetPageSet()->empty());
      EXPECT_TRUE(txn.GetDeletedPageSet()->empty());
    });
    ASSERT_TRUE(tree.IsEmpty());
    EXPECT_TRUE(tree.Begin().IsEnd());
    ExpectNoPins(bpm);
  }

  ASSERT_TRUE(tree.Insert(MakeKey(80), RID(0, 80)));
  Tree reopened("remove_cascade", &bpm, comparator_, 4, 4);
  EXPECT_EQ(reopened.GetRootPageId(), tree.GetRootPageId());
  ExpectScan(reopened, {80});
  ExpectNoPins(bpm);
}

TEST_F(ConcurrentRemoveTest, InsertOverlapsRemoveOnDisjointKeys) {
  BufferPoolManagerInstance bpm(32, &disk_);
  InitializeHeader(bpm);
  Tree tree("remove_mixed", &bpm, comparator_, 4, 4);
  constexpr int count = 80;
  for (int round = 0; round < 5; ++round) {
    for (int key = 1; key <= count; ++key) {
      ASSERT_TRUE(tree.Insert(MakeKey(2 * key), RID(0, 2 * key)));
    }
    RunTogether(4, [&](int worker) {
      for (int key = worker % 2 + 1; key <= count; key += 2) {
        int even = 2 * key;
        if (worker < 2) {
          // Retain an even-key sentinel across all possible interleavings.
          if (even != 2) {
            tree.Remove(MakeKey(even));
          }
        } else {
          EXPECT_TRUE(tree.Insert(MakeKey(even + 1), RID(0, even + 1)));
        }
      }
    });
    std::vector<int> expected{2};
    for (int key = 1; key <= count; ++key) {
      expected.push_back(2 * key + 1);
    }
    ExpectScan(tree, expected);
    for (int key : expected) {
      tree.Remove(MakeKey(key));
    }
    ASSERT_TRUE(tree.IsEmpty());
    ExpectNoPins(bpm);
  }
}

TEST_F(ConcurrentRemoveTest, UnaryParentsAndExistingTransactionEntries) {
  BufferPoolManagerInstance bpm(20, &disk_);
  InitializeHeader(bpm);
  Tree tree("remove_unary", &bpm, comparator_, 4, 3);
  for (int key = 1; key <= 32; ++key) {
    ASSERT_TRUE(tree.Insert(MakeKey(key), RID(0, key)));
  }

  Transaction txn(0);
  page_id_t unrelated_id;
  auto *unrelated = bpm.NewPage(&unrelated_id);
  ASSERT_NE(unrelated, nullptr);
  unrelated->WLatch();
  txn.AddIntoPageSet(unrelated);
  txn.AddIntoDeletedPageSet(unrelated_id);
  for (int key = 1; key <= 32; ++key) {
    tree.Remove(MakeKey(key), &txn);
    EXPECT_EQ(*txn.GetPageSet(), std::deque<Page *>{unrelated});
    EXPECT_EQ(*txn.GetDeletedPageSet(), std::unordered_set<page_id_t>{unrelated_id});
  }
  unrelated->WUnlatch();
  EXPECT_TRUE(bpm.UnpinPage(unrelated_id, false));
  EXPECT_TRUE(tree.IsEmpty());
  ExpectNoPins(bpm);
}

TEST_F(ConcurrentRemoveTest, SmallPoolBorrowMergeAndFetchFailure) {
  BufferPoolManagerInstance bpm(5, &disk_);
  InitializeHeader(bpm);
  Tree tree("remove_small_pool", &bpm, comparator_, 4, 4);
  for (bool borrow_right : {false, true}) {
    for (int key : {10, 20, 30, 40, borrow_right ? 50 : 5}) {
      ASSERT_TRUE(tree.Insert(MakeKey(key), RID(0, key)));
    }
    auto root = tree.GetRootPageId();
    auto *root_frame = bpm.FetchPage(root);
    ASSERT_NE(root_frame, nullptr);
    auto *parent = reinterpret_cast<BPlusTreeInternalPage<Key, page_id_t, Comparator> *>(root_frame->GetData());
    auto target = parent->ValueAt(borrow_right ? 0 : 1);
    ASSERT_NE(bpm.FetchPage(target), nullptr);
    std::array<page_id_t, 3> pinned{};
    for (auto &id : pinned) {
      ASSERT_NE(bpm.NewPage(&id), nullptr);
    }
    ASSERT_TRUE(bpm.UnpinPage(root, false));
    ASSERT_TRUE(bpm.UnpinPage(target, false));

    tree.Remove(MakeKey(borrow_right ? 10 : 40));
    for (auto id : pinned) {
      ASSERT_TRUE(bpm.UnpinPage(id, false));
      ASSERT_TRUE(bpm.DeletePage(id));
    }
    ExpectScan(tree, borrow_right ? std::vector<int>{10, 20, 30, 40, 50} : std::vector<int>{5, 10, 20, 30, 40});

    tree.Remove(MakeKey(borrow_right ? 10 : 40));
    EXPECT_EQ(tree.GetRootPageId(), root);
    ExpectScan(tree, borrow_right ? std::vector<int>{20, 30, 40, 50} : std::vector<int>{5, 10, 20, 30});
    tree.Remove(MakeKey(borrow_right ? 20 : 30));
    EXPECT_NE(tree.GetRootPageId(), root);
    auto remaining = borrow_right ? std::vector<int>{30, 40, 50} : std::vector<int>{5, 10, 20};
    ExpectScan(tree, remaining);
    for (int key : remaining) {
      tree.Remove(MakeKey(key));
    }
    EXPECT_TRUE(tree.IsEmpty());
    ExpectNoPins(bpm);
  }
}

}  // namespace
}  // namespace bustub
