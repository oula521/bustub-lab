# bustub-lab · Project 1 / Project 2

本组 BusTub 仓库。代码入口 + 测试截图如下。

仓库：https://github.com/oula521/bustub-lab

---

## Project 1

### 代码

| 模块 | 文件 |
|------|------|
| 可扩展哈希表 | `src/include/container/hash/extendible_hash_table.h` · `src/container/hash/extendible_hash_table.cpp` |
| LRU-K | `src/include/buffer/lru_k_replacer.h` · `src/buffer/lru_k_replacer.cpp` |
| Buffer Pool Manager | `src/include/buffer/buffer_pool_manager_instance.h` · `src/buffer/buffer_pool_manager_instance.cpp` |

日志与原图：[`docs/p1_evidence`](docs/p1_evidence/)

### 测试截图

#### 可扩展哈希表 12/12

![hash_test](docs/p1_evidence/hash_test.png)

#### LRU-K 4/4

![lruk_test](docs/p1_evidence/lruk_test.png)

#### Buffer Pool Manager 13/13

![bpm_test](docs/p1_evidence/bpm_test.png)

### 复现命令

```bash
cd build
cmake ..
make format
make check-lint
make check-clang-tidy-p1
make extendible_hash_table_test lru_k_replacer_test buffer_pool_manager_instance_test
./test/extendible_hash_table_test
./test/lru_k_replacer_test
./test/buffer_pool_manager_instance_test
```

---

## Project 2

### 代码

| 模块 | 文件 |
|------|------|
| B+ 父页 / 叶子页 / 内部页 | `src/include/storage/page/b_plus_tree_*.h` · `src/storage/page/b_plus_tree_*.cpp` |
| B+ 树（插删查 / 并发） | `src/include/storage/index/b_plus_tree.h` · `src/storage/index/b_plus_tree.cpp` |
| Index Iterator | `src/include/storage/index/index_iterator.h` · `src/storage/index/index_iterator.cpp` |

日志与原图：[`docs/p2_evidence`](docs/p2_evidence/)  
并发约定与终测表：[`docs/p2_concurrent_notes.md`](docs/p2_concurrent_notes.md)

### 测试截图

#### Insert 3/3

![insert_test](docs/p2_evidence/insert_test.png)

#### Delete 2/2

![delete_test](docs/p2_evidence/delete_test.png)

#### Concurrent 5/5

![concurrent_test](docs/p2_evidence/concurrent_test.png)

#### Remove Concurrent 4/4

![remove_concurrent_test](docs/p2_evidence/remove_concurrent_test.png)

#### Iterator 6/6

![index_iterator_test](docs/p2_evidence/index_iterator_test.png)

#### Contention 1/1

![contention_test](docs/p2_evidence/contention_test.png)

### 复现命令

```bash
cd build
cmake ..
make format
make b_plus_tree_insert_test b_plus_tree_delete_test b_plus_tree_concurrent_test \
  b_plus_tree_remove_concurrent_test index_iterator_test b_plus_tree_contention_test
./test/b_plus_tree_insert_test
./test/b_plus_tree_delete_test --gtest_also_run_disabled_tests
./test/b_plus_tree_concurrent_test
./test/b_plus_tree_remove_concurrent_test
./test/index_iterator_test
./test/b_plus_tree_contention_test
make submit-p2
```
