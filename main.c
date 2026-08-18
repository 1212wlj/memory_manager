#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ID_LEN 16

typedef struct Block {
    int start;
    int size;
    char id[MAX_ID_LEN];
    struct Block* next;
} Block;

Block* allocated = NULL;  // 已分配链表（按 start 升序）
Block* free_list = NULL;  // 空闲链表（按 start 升序）

// 创建节点
Block* create_node(int start, int size, const char* id) {
    Block* p = (Block*)malloc(sizeof(Block));
    p->start = start;
    p->size = size;
    strcpy(p->id, id);
    p->next = NULL;
    return p;
}

// 按 start 升序插入已分配链表
void insert_allocated(Block* node) {
    if (!allocated || node->start < allocated->start) {
        node->next = allocated;
        allocated = node;
        return;
    }
    Block* cur = allocated;
    while (cur->next && cur->next->start < node->start) {
        cur = cur->next;
    }
    node->next = cur->next;
    cur->next = node;
}

// 按 start 升序插入空闲链表
void insert_free(Block* node) {
    if (!free_list || node->start < free_list->start) {
        node->next = free_list;
        free_list = node;
        return;
    }
    Block* cur = free_list;
    while (cur->next && cur->next->start < node->start) {
        cur = cur->next;
    }
    node->next = cur->next;
    cur->next = node;
}

// 合并相邻空闲块（从新插入的节点开始向前向后合并）
void merge_free() {
    if (!free_list) return;
    // 先按 start 排序（插入时已保证，但释放后插入可能破坏顺序？实际上插入函数已保证）
    // 合并相邻块
    Block* cur = free_list;
    while (cur && cur->next) {
        if (cur->start + cur->size == cur->next->start) {
            cur->size += cur->next->size;
            Block* tmp = cur->next;
            cur->next = tmp->next;
            free(tmp);
        } else {
            cur = cur->next;
        }
    }
}

// 从空闲链表中移除指定节点（用于分配）
void remove_free_node(Block* target) {
    if (!free_list) return;
    if (free_list == target) {
        free_list = free_list->next;
        return;
    }
    Block* cur = free_list;
    while (cur->next && cur->next != target) {
        cur = cur->next;
    }
    if (cur->next == target) {
        cur->next = target->next;
    }
}

// 从已分配链表中移除指定节点（用于释放）
Block* remove_allocated_node(const char* id) {
    if (!allocated) return NULL;
    Block* cur = allocated;
    Block* prev = NULL;
    while (cur && strcmp(cur->id, id) != 0) {
        prev = cur;
        cur = cur->next;
    }
    if (!cur) return NULL;
    if (prev) {
        prev->next = cur->next;
    } else {
        allocated = cur->next;
    }
    cur->next = NULL;
    return cur;
}

// 查找已分配块
Block* find_allocated(const char* id) {
    Block* cur = allocated;
    while (cur) {
        if (strcmp(cur->id, id) == 0) return cur;
        cur = cur->next;
    }
    return NULL;
}

// ALLOC 命令
void alloc(const char* id, int size) {
    // 检查重复
    if (find_allocated(id)) {
        printf("ALLOC_FAILED %s DUPLICATE\n", id);
        return;
    }

    // Best Fit
    Block* best = NULL;
    Block* cur = free_list;
    while (cur) {
        if (cur->size >= size) {
            if (!best || cur->size < best->size || 
                (cur->size == best->size && cur->start < best->start)) {
                best = cur;
            }
        }
        cur = cur->next;
    }

    if (!best) {
        printf("ALLOC_FAILED %s NO_SPACE\n", id);
        return;
    }

    // 分配
    int allocated_start = best->start;
    // 移除或修改空闲块
    if (best->size == size) {
        remove_free_node(best);
        free(best);
    } else {
        best->start += size;
        best->size -= size;
    }

    // 插入已分配链表
    Block* new_block = create_node(allocated_start, size, id);
    insert_allocated(new_block);

    printf("ALLOCATED %s %d\n", id, allocated_start);
}

// FREE 命令
void free_block(const char* id) {
    Block* target = remove_allocated_node(id);
    if (!target) {
        printf("FREE_FAILED %s NOT_FOUND\n", id);
        return;
    }

    printf("FREED %s %d %d\n", id, target->start, target->size);

    // 插入空闲链表并合并
    target->id[0] = '\0';  // 清空 id
    insert_free(target);
    merge_free();
}

// QUERY 命令
void query(const char* id) {
    Block* p = find_allocated(id);
    if (p) {
        printf("BLOCK %s %d %d\n", id, p->start, p->size);
    } else {
        printf("BLOCK_NOT_FOUND %s\n", id);
    }
}

// COMPACT 命令
void compact() {
    // 统计已分配块数量
    int count = 0;
    Block* cur = allocated;
    while (cur) { count++; cur = cur->next; }

    if (count == 0) {
        printf("COMPACTED 0\n");
        // 空闲链表只剩一个大块
        // 释放原有空闲链表
        while (free_list) {
            Block* tmp = free_list;
            free_list = free_list->next;
            free(tmp);
        }
        free_list = create_node(0, 0, ""); // 先占位，实际逻辑会处理
        free(free_list);
        free_list = create_node(0, 30, ""); // 但不知道 M，需要传参
        return;
    }

    // 收集所有已分配块（按原顺序）
    Block** arr = (Block**)malloc(count * sizeof(Block*));
    cur = allocated;
    for (int i = 0; i < count; i++) {
        arr[i] = cur;
        cur = cur->next;
    }

    // 计算移动信息
    int moved = 0;
    int current_addr = 0;
    for (int i = 0; i < count; i++) {
        if (arr[i]->start != current_addr) {
            moved++;
        }
        current_addr += arr[i]->size;
    }

    printf("COMPACTED %d\n", moved);

    // 输出移动详情（先收集再输出，题目要求先输出移动的块信息？格式是：COMPACTED k 然后每个移动块信息）
    // 但根据样例，先输出 COMPACTED 3，再分行输出移动信息
    // 如果需要输出移动信息，需要第二次遍历
    // 为了输出移动信息，先记录移动详情
    if (moved > 0) {
        // 重新计算并输出
        current_addr = 0;
        for (int i = 0; i < count; i++) {
            if (arr[i]->start != current_addr) {
                int old_start = arr[i]->start;
                arr[i]->start = current_addr;
                printf("%s %d %d\n", arr[i]->id, old_start, current_addr);
            }
            current_addr += arr[i]->size;
        }
    }

    // 重建空闲链表：只有一个大块
    // 先释放所有空闲节点
    while (free_list) {
        Block* tmp = free_list;
        free_list = free_list->next;
        free(tmp);
    }
    // 计算总已用空间
    int total_used = 0;
    cur = allocated;
    while (cur) {
        total_used += cur->size;
        cur = cur->next;
    }
    // 需要知道 M，用全局变量
    // 暂时用一个全局变量 M 存储

    free(arr);
}

// 全局 M
int M;

// 修正 compact 需要使用 M
void compact_with_M() {
    // 统计已分配块数量
    int count = 0;
    Block* cur = allocated;
    while (cur) { count++; cur = cur->next; }

    if (count == 0) {
        printf("COMPACTED 0\n");
        while (free_list) {
            Block* tmp = free_list;
            free_list = free_list->next;
            free(tmp);
        }
        free_list = create_node(0, M, "");
        return;
    }

    Block** arr = (Block**)malloc(count * sizeof(Block*));
    cur = allocated;
    for (int i = 0; i < count; i++) {
        arr[i] = cur;
        cur = cur->next;
    }

    int moved = 0;
    int current_addr = 0;
    for (int i = 0; i < count; i++) {
        if (arr[i]->start != current_addr) {
            moved++;
        }
        current_addr += arr[i]->size;
    }

    printf("COMPACTED %d\n", moved);

    if (moved > 0) {
        current_addr = 0;
        for (int i = 0; i < count; i++) {
            if (arr[i]->start != current_addr) {
                int old_start = arr[i]->start;
                arr[i]->start = current_addr;
                printf("%s %d %d\n", arr[i]->id, old_start, current_addr);
            }
            current_addr += arr[i]->size;
        }
    }

    // 重建空闲链表
    while (free_list) {
        Block* tmp = free_list;
        free_list = free_list->next;
        free(tmp);
    }
    int total_used = 0;
    cur = allocated;
    while (cur) {
        total_used += cur->size;
        cur = cur->next;
    }
    if (total_used < M) {
        free_list = create_node(total_used, M - total_used, "");
    }

    free(arr);
}

// DUMP 命令
void dump() {
    // 已分配块
    int count = 0;
    Block* cur = allocated;
    while (cur) { count++; cur = cur->next; }
    printf("ALLOCATED_BLOCKS %d\n", count);
    cur = allocated;
    while (cur) {
        printf("%s %d %d\n", cur->id, cur->start, cur->size);
        cur = cur->next;
    }

    // 空闲块
    count = 0;
    cur = free_list;
    while (cur) { count++; cur = cur->next; }
    printf("FREE_BLOCKS %d\n", count);
    cur = free_list;
    while (cur) {
        printf("%d %d\n", cur->start, cur->size);
        cur = cur->next;
    }
}

// 释放所有链表
void free_all() {
    while (allocated) {
        Block* tmp = allocated;
        allocated = allocated->next;
        free(tmp);
    }
    while (free_list) {
        Block* tmp = free_list;
        free_list = free_list->next;
        free(tmp);
    }
}

int main() {
    int Q;
    scanf("%d %d", &M, &Q);

    // 初始空闲块
    free_list = create_node(0, M, "");

    char cmd[20];
    char id[16];
    int size;

    for (int i = 0; i < Q; i++) {
        scanf("%s", cmd);
        if (strcmp(cmd, "ALLOC") == 0) {
            scanf("%s %d", id, &size);
            alloc(id, size);
        } else if (strcmp(cmd, "FREE") == 0) {
            scanf("%s", id);
            free_block(id);
        } else if (strcmp(cmd, "QUERY") == 0) {
            scanf("%s", id);
            query(id);
        } else if (strcmp(cmd, "COMPACT") == 0) {
            compact_with_M();
        } else if (strcmp(cmd, "DUMP") == 0) {
            dump();
        }
    }

    free_all();
    return 0;
}
