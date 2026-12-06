/* A singly linked list over a fixed pool of nodes: push, pop, find, reverse, sort, and a walk with a
   callback. */
#include "b8types.h"

#define POOL_SIZE 16

typedef struct node {
    int16_t value;
    struct node *next;
} node_t;

typedef int16_t (*visit_fn)(node_t *n, void *ctx);

static node_t pool[POOL_SIZE];
static node_t *free_list = NULL;
static uint8_t pool_ready;

static void pool_init(void)
{
    uint8_t i;
    free_list = NULL;
    for (i = 0; i < POOL_SIZE; i++) {
        pool[i].next = free_list;
        free_list = &pool[i];
    }
    pool_ready = 1;
}

static node_t *node_alloc(int16_t value)
{
    node_t *n;
    if (!pool_ready)
        pool_init();
    if (free_list == NULL)
        return NULL;
    n = free_list;
    free_list = n->next;
    n->value = value;
    n->next = NULL;
    return n;
}

static void node_free(node_t *n)
{
    n->next = free_list;
    free_list = n;
}

bool list_push(node_t **head, int16_t value)
{
    node_t *n = node_alloc(value);
    if (!n)
        return false;
    n->next = *head;
    *head = n;
    return true;
}

bool list_pop(node_t **head, int16_t *out)
{
    node_t *n = *head;
    if (n == NULL)
        return false;
    *head = n->next;
    *out = n->value;
    node_free(n);
    return true;
}

node_t *list_find(node_t *head, int16_t value)
{
    while (head && head->value != value)
        head = head->next;
    return head;
}

node_t *list_reverse(node_t *head)
{
    node_t *prev = NULL, *next;
    while (head != NULL) {
        next = head->next;
        head->next = prev;
        prev = head;
        head = next;
    }
    return prev;
}

size_t list_length(const node_t *head)
{
    size_t n = 0;
    for (; head; head = head->next)
        ++n;
    return n;
}

/* Insertion sort, stable, ascending. */
node_t *list_sort(node_t *head)
{
    node_t *sorted = NULL;
    while (head) {
        node_t *n = head, **at = &sorted;
        head = head->next;
        while (*at && (*at)->value <= n->value)
            at = &(*at)->next;
        n->next = *at;
        *at = n;
    }
    return sorted;
}

int16_t list_walk(node_t *head, visit_fn visit, void *ctx)
{
    int16_t total = 0;
    node_t *n;
    for (n = head; n != NULL; n = n->next) {
        int16_t r = visit(n, ctx);
        if (r < 0)
            return r;
        total += r;
    }
    return total;
}

static int16_t sum_visit(node_t *n, void *ctx)
{
    int16_t *acc = (int16_t *)ctx;
    *acc += n->value;
    return 1;
}

int16_t list_sum(node_t *head)
{
    int16_t acc = 0;
    (void)list_walk(head, sum_visit, &acc);
    return acc;
}
