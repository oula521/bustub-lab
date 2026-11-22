# BusTub Lab · Project 1（Buffer Pool Manager）

课程实验仓库。给老师查看请打开本页即可看到 **代码入口** 与 **测试截图**。

- 仓库：https://github.com/oula521/bustub-lab
- 状态：三项实现已合入 `main`；本地 `p1_test`（format / lint / tidy + 三测）已通过

## 代码位置（Project 1）

| 模块 | 文件 |
|------|------|
| 可扩展哈希表 | `src/include/container/hash/extendible_hash_table.h` · `src/container/hash/extendible_hash_table.cpp` |
| LRU-K | `src/include/buffer/lru_k_replacer.h` · `src/buffer/lru_k_replacer.cpp` |
| Buffer Pool Manager | `src/include/buffer/buffer_pool_manager_instance.h` · `src/buffer/buffer_pool_manager_instance.cpp` |

完整测试证据目录：[docs/p1_evidence](docs/p1_evidence/README.md)

## 测试截图

### Extendible Hash Table — PASSED 12/12

![hash_test](docs/p1_evidence/hash_test.png)

### LRU-K Replacer — PASSED 4/4

![lruk_test](docs/p1_evidence/lruk_test.png)

### Buffer Pool Manager Instance — PASSED 13/13

![bpm_test](docs/p1_evidence/bpm_test.png)

## 本地复现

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
