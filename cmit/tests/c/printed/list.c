typedef signed char int8_t;

typedef unsigned char uint8_t;

typedef int int16_t;

typedef unsigned int uint16_t;

typedef unsigned int size_t;

typedef int ptrdiff_t;

typedef long int32_t;

typedef unsigned long uint32_t;

typedef _Bool bool;

typedef struct node {
    int16_t value;
    struct node *next;
} node_t;

typedef int16_t (*visit_fn)(node_t *n, void *ctx);

static node_t pool[16];

static node_t *free_list = ((void *)0);

static uint8_t pool_ready;

static void pool_init(void) {
    uint8_t i;
    (free_list = ((void *)0));
    for ((i = 0); (i < 16); (i++)) {
        (((pool[i]).next) = free_list);
        (free_list = (&(pool[i])));
    }
    (pool_ready = 1);
}

static node_t *node_alloc(int16_t value) {
    node_t *n;
    if ((!pool_ready))
        (pool_init());
    if ((free_list == ((void *)0)))
        return ((void *)0);
    (n = free_list);
    (free_list = (n->next));
    ((n->value) = value);
    ((n->next) = ((void *)0));
    return n;
}

static void node_free(node_t *n) {
    ((n->next) = free_list);
    (free_list = n);
}

bool list_push(node_t **head, int16_t value) {
    node_t *n = (node_alloc(value));
    if ((!n))
        return 0;
    ((n->next) = (*head));
    ((*head) = n);
    return 1;
}

bool list_pop(node_t **head, int16_t *out) {
    node_t *n = (*head);
    if ((n == ((void *)0)))
        return 0;
    ((*head) = (n->next));
    ((*out) = (n->value));
    (node_free(n));
    return 1;
}

node_t *list_find(node_t *head, int16_t value) {
    while ((head && ((head->value) != value)))
        (head = (head->next));
    return head;
}

node_t *list_reverse(node_t *head) {
    node_t *prev = ((void *)0), *next;
    while ((head != ((void *)0))) {
        (next = (head->next));
        ((head->next) = prev);
        (prev = head);
        (head = next);
    }
    return prev;
}

size_t list_length(const node_t *head) {
    size_t n = 0;
    for (; head; (head = (head->next)))
        (++n);
    return n;
}

node_t *list_sort(node_t *head) {
    node_t *sorted = ((void *)0);
    while (head) {
        node_t *n = head, **at = (&sorted);
        (head = (head->next));
        while (((*at) && (((*at)->value) <= (n->value))))
            (at = (&((*at)->next)));
        ((n->next) = (*at));
        ((*at) = n);
    }
    return sorted;
}

int16_t list_walk(node_t *head, visit_fn visit, void *ctx) {
    int16_t total = 0;
    node_t *n;
    for ((n = head); (n != ((void *)0)); (n = (n->next))) {
        int16_t r = (visit(n, ctx));
        if ((r < 0))
            return r;
        (total += r);
    }
    return total;
}

static int16_t sum_visit(node_t *n, void *ctx) {
    int16_t *acc = ((int16_t *)ctx);
    ((*acc) += (n->value));
    return 1;
}

int16_t list_sum(node_t *head) {
    int16_t acc = 0;
    ((void)(list_walk(head, sum_visit, (&acc))));
    return acc;
}
