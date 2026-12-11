# Project 2（B+ 树）并发约定、坑点与对测说明

> 维护：马华敏（C2）｜配合：陈思彤（C1）｜分支：`feat/bpt-conc-马华敏`

---

## 一、并发加锁与资源释放约定

1. **锁粒度与位置**
   - 严禁使用整树全局大锁；所有锁均加在缓冲池返回的 `Page *` 上（`RLatch()` / `WLatch()`），不能加在 `BPlusTreePage` 节点本身。
   - 不修改 `page.h` / `rwlatch.h`，仅使用框架提供的阻塞版 `RLatch` / `WLatch`（整个 P2 不做 `TryLatch`）。
   - 必须通过 `BufferPoolManager`（`FetchPage` / `NewPage` / `UnpinPage` / `DeletePage`）管理页面，严禁 `new`/`malloc` 在堆上建树。

2. **Latch Crabbing（锁耦合）基本顺序**
   - 始终**自顶向下**获取锁：先锁父页，再 `FetchPage` 并锁子页；确认子页已加锁后，再按安全节点判定决定是否释放祖先页锁并 `UnpinPage(parent_id, false)`。
   - 释放顺序约定：**先 `Unlatch`，再 `UnpinPage`**，避免页面被换出后才解锁引发未定义行为。

3. **查找接口的持锁责任划分**
   - `FindLeafPage(key, txn, is_read)` 与 `FindLeftmostLeafPage(txn, is_read)`：
     - 成功时返回**已加锁且已 Pin** 的叶子页 `Page *`（`is_read == true` 持读锁，否则持写锁）；
     - 树为空或 `FetchPage` 失败时返回 `nullptr`（不遗留任何未释放的锁或 Pin）。
   - 调用方（`GetValue`、`Insert`、`Remove`、`Begin`）：
     - 负责在使用完返回的叶子页后手动调用 `RUnlatch()` / `WUnlatch()` 和 `UnpinPage(leaf_id, is_dirty)`。

4. **写操作与 `Transaction` 配合（CP2）**
   - 插入/删除路径上需要跨层持锁时，使用 `transaction->AddIntoPageSet(page)` 记录已加锁的祖先页，遇到安全节点或操作结束时统一**从上到下**依次 `WUnlatch` + `UnpinPage`。
   - 删除节点合并后需回收的页加入 `transaction->AddIntoDeletedPageSet(page_id)`，在放锁后统一 `DeletePage`。

---

## 二、常见并发坑点与修复记录

### 1. 读 `root_page_id_` 到加锁之间的根分裂竞态（已修复）
- **现象**：6 线程并发插入偶发 `GetValue` 丢键；2 线程奇偶并发插入（`InsertTest2`）稳定复现丢键。
- **原因**：原先 `FindLeafPage` 先读取 `root_page_id_`，再 `FetchPage` 并加锁。在这两步之间，若其他线程触发根节点分裂并更新了 `root_page_id_`，当前线程会拿着**旧根**向下下降，最终把键插到错误的叶子页。
- **修法**：在 `FindLeafPage` 和 `FindLeftmostLeafPage` 外层包裹 `while (true)`：拿到根页并加锁后，立刻校验 `if (root_id != root_page_id_)`；若不一致，则立即 `RUnlatch/WUnlatch` + `UnpinPage(root_id, false)` 并 `continue` 重试。

### 2. 空指针与异常路径泄漏 Pin / Latch
- `GetValue` 需先判断 `result == nullptr` 再查树。
- `FindLeafPage` / `FindLeftmostLeafPage` 中若下层 `FetchPage(next_id)` 返回 `nullptr`，必须先释放当前页的锁并 `UnpinPage(current_id, false)` 再返回，防止缓冲池 Pin 泄漏。

### 3. 代码格式规范（`make check-format`）
- BusTub 使用 Google C++ 风格（2 空格缩进、行尾无多余空格）。提交前需执行：
  ```bash
  clang-format -i --style=file src/storage/index/b_plus_tree.cpp
  ```

### 4. 与 B 组合并分工约定
- C 组修复集中在 `FindLeafPage`、`FindLeftmostLeafPage`、`GetValue`，不改 B1 的 `Insert` 区域与 B2 的 `Remove` / `IndexIterator` 文件，确保各分支无冲突合入 `main`。

---

## 三、全套联调对测结果

### 终测记录（基于 `main` `62d1ada`，2026-12-11）

已合入全部 CP1 + CP2 代码（A1/A2 三种 Page、B1 并发 `Insert` + `Begin/End`、B2 `IndexIterator` + 并发 `Remove`、C1/C2 并发查找与根分裂重试），在 Debug + AddressSanitizer 模式下全量实测：

- **格式检查**：`run_clang_format.py` 校验 `src/storage/index` 与 `src/include/storage/index` **全部通过**。
- **总计**：6 个测试套件共 **21/21 全部 PASS**。

| 测试套件 | 测试用例 | 结果 | 耗时 |
| :--- | :--- | :--- | :--- |
| `b_plus_tree_insert_test` | `BPlusTreeConcurrentTestC1.InsertTest1` | PASS | 4 ms |
| `b_plus_tree_insert_test` | `BPlusTreeConcurrentTestC1.InsertTest2` | PASS | 3 ms |
| `b_plus_tree_insert_test` | `BPlusTreeConcurrentTestC1.ScaleTestC1` | PASS | 2427 ms |
| `b_plus_tree_delete_test`（含 DISABLED） | `BPlusTreeTests.DISABLED_DeleteTest1` | PASS | 58 ms |
| `b_plus_tree_delete_test`（含 DISABLED） | `BPlusTreeTests.DISABLED_DeleteTest2` | PASS | 4 ms |
| `b_plus_tree_concurrent_test` | `BPlusTreeConcurrentTest.InsertTest1` | PASS | 425 ms |
| `b_plus_tree_concurrent_test` | `BPlusTreeConcurrentTest.InsertTest2` | PASS | 87 ms |
| `b_plus_tree_concurrent_test` | `BPlusTreeConcurrentTest.DeleteTest1` | PASS | 4 ms |
| `b_plus_tree_concurrent_test` | `BPlusTreeConcurrentTest.DeleteTest2` | PASS | 3 ms |
| `b_plus_tree_concurrent_test` | `BPlusTreeConcurrentTest.MixTest` | PASS | 4 ms |
| `b_plus_tree_remove_concurrent_test` | `ConcurrentRemoveTest.ConcurrentCascadesAndRootRecreation` | PASS | 442 ms |
| `b_plus_tree_remove_concurrent_test` | `ConcurrentRemoveTest.InsertOverlapsRemoveOnDisjointKeys` | PASS | 567 ms |
| `b_plus_tree_remove_concurrent_test` | `ConcurrentRemoveTest.UnaryParentsAndExistingTransactionEntries` | PASS | 31 ms |
| `b_plus_tree_remove_concurrent_test` | `ConcurrentRemoveTest.SmallPoolBorrowMergeAndFetchFailure` | PASS | 2 ms |
| `index_iterator_test` | `IndexIteratorTest.EndAndPositionComparisons` | PASS | 2 ms |
| `index_iterator_test` | `IndexIteratorTest.ScanWithinAndAcrossLeaves` | PASS | 1 ms |
| `index_iterator_test` | `IndexIteratorTest.CopyOwnsIndependentPin` | PASS | 1 ms |
| `index_iterator_test` | `IndexIteratorTest.MoveTransfersPin` | PASS | 1 ms |
| `index_iterator_test` | `IndexIteratorTest.InvalidIndexReleasesPin` | PASS | 1 ms |
| `index_iterator_test` | `IndexIteratorTest.FailedPageSwitchKeepsCurrentPin` | PASS | 1 ms |
| `b_plus_tree_contention_test` | `BPlusTreeTest.BPlusTreeContentionBenchmark`（Ratio: `2.25124`） | PASS | 45982 ms |
