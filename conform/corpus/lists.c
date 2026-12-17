// Linked structures in a static pool: a singly linked list built, reversed and walked; a binary search
// tree inserted into and walked in order; pointers to members, `offsetof`, and a union holding one of
// two kinds of node, told apart by a tag.

#include "conform.h"
#include <stddef.h>

struct node {
    int16_t value;
    struct node *next;
};

struct tree {
    int16_t key;
    struct tree *left;
    struct tree *right;
};

struct shape {
    uint8_t kind;
    union {
        struct {
            int16_t w;
            int16_t h;
        } rect;
        int16_t radius;
    } u;
};

static struct node pool[16];
static struct tree trees[16];
static int used_trees;
static volatile int seed = 7;

static struct tree *insert(struct tree *t, int16_t key) {
    if (!t) {
        struct tree *n = &trees[used_trees++];
        n->key = key;
        n->left = 0;
        n->right = 0;
        return n;
    }
    if (key < t->key)
        t->left = insert(t->left, key);
    else
        t->right = insert(t->right, key);
    return t;
}

static void in_order(const struct tree *t) {
    if (!t)
        return;
    in_order(t->left);
    put_i32(t->key);
    putchar(' ');
    in_order(t->right);
}

static int depth(const struct tree *t) {
    if (!t)
        return 0;
    int l = depth(t->left);
    int r = depth(t->right);
    return 1 + (l > r ? l : r);
}

static int32_t area(const struct shape *s) {
    return s->kind == 0 ? (int32_t)s->u.rect.w * s->u.rect.h : 3 * (int32_t)s->u.radius * s->u.radius;
}

int main(void) {
    struct node *head = 0;
    for (int i = 0; i < 16; i++) {
        pool[i].value = (int16_t)(i * seed - 50);
        pool[i].next = head;
        head = &pool[i];
    }
    struct node *rev = 0;
    while (head) {
        struct node *n = head->next;
        head->next = rev;
        rev = head;
        head = n;
    }
    for (struct node *n = rev; n; n = n->next) {
        put_i32(n->value);
        putchar(' ');
    }
    put_nl();

    struct tree *root = 0;
    int16_t x = (int16_t)seed;
    for (int i = 0; i < 15; i++) {
        x = (int16_t)((x * 37 + 11) % 101);
        root = insert(root, x);
    }
    in_order(root);
    put_nl();
    show("depth", depth(root));

    int16_t *pv = &pool[3].value;
    show("*pv", *pv);
    show("offsetof next > value", offsetof(struct node, next) > offsetof(struct node, value));
    struct node *back = (struct node *)((char *)pv - offsetof(struct node, value));
    show("back == &pool[3]", back == &pool[3]);

    struct shape shapes[3];
    shapes[0].kind = 0;
    shapes[0].u.rect.w = 30;
    shapes[0].u.rect.h = (int16_t)-seed;
    shapes[1].kind = 1;
    shapes[1].u.radius = 100;
    shapes[2] = shapes[0];
    shapes[2].u.rect.w = 2;
    for (int i = 0; i < 3; i++)
        show("area", area(&shapes[i]));
    return depth(root) * 10 + used_trees;
}
