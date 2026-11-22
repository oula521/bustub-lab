# bustub-lab · Project 1

小组 BusTub Project 1 仓库（可扩展哈希表 / LRU-K / Buffer Pool Manager）。

## 代码位置

| 模块 | 文件 |
|------|------|
| 可扩展哈希表 | `src/include/container/hash/extendible_hash_table.h`<br>`src/container/hash/extendible_hash_table.cpp` |
| LRU-K | `src/include/buffer/lru_k_replacer.h`<br>`src/buffer/lru_k_replacer.cpp` |
| Buffer Pool Manager | `src/include/buffer/buffer_pool_manager_instance.h`<br>`src/buffer/buffer_pool_manager_instance.cpp` |

测试日志与截图：[`docs/p1_evidence`](docs/p1_evidence/)

## 测试结果

### 可扩展哈希表 12/12

![hash_test](docs/p1_evidence/hash_test.png)

### LRU-K 4/4

![lruk_test](docs/p1_evidence/lruk_test.png)

### Buffer Pool Manager 13/13

![bpm_test](docs/p1_evidence/bpm_test.png)

## 本地再跑一遍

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
