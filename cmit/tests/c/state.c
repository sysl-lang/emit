/* A tokenizer for `key = value;` lines, as a state machine over one character at a time. */
#include "b8types.h"

enum state { START, KEY, BEFORE_EQ, BEFORE_VALUE, VALUE, COMMENT, ERROR, STATE_COUNT };

typedef enum event { EV_NONE, EV_PAIR, EV_ERROR } event_t;

#define IS_ALPHA(c) (((c) >= 'a' && (c) <= 'z') || ((c) >= 'A' && (c) <= 'Z') || (c) == '_')
#define IS_DIGIT(c) ((c) >= '0' && (c) <= '9')
#define IS_SPACE(c) ((c) == ' ' || (c) == '\t')
#define KEY_MAX 8

struct machine {
    enum state state;
    char key[KEY_MAX + 1];
    uint8_t key_len;
    int16_t value;
    uint16_t line;
    uint16_t pairs;
};

static const char *const state_names[STATE_COUNT] = {
    [START] = "start", [KEY] = "key", [BEFORE_EQ] = "before =",
    [BEFORE_VALUE] = "before value", [VALUE] = "value", [COMMENT] = "comment", [ERROR] = "error",
};

void machine_reset(struct machine *m)
{
    *m = (struct machine){ .state = START, .line = 1 };
}

const char *state_name(enum state s)
{
    return s < STATE_COUNT ? state_names[s] : "?";
}

event_t machine_step(struct machine *m, char c)
{
    event_t ev = EV_NONE;
    if (c == '\n')
        m->line++;
    switch (m->state) {
    case START:
        if (IS_ALPHA(c)) {
            m->key[0] = c;
            m->key_len = 1;
            m->state = KEY;
        } else if (c == '#') {
            m->state = COMMENT;
        } else if (!IS_SPACE(c) && c != '\n') {
            m->state = ERROR;
        }
        break;
    case KEY:
        if (IS_ALPHA(c) || IS_DIGIT(c)) {
            if (m->key_len == KEY_MAX)
                goto fail;
            m->key[m->key_len++] = c;
            break;
        }
        m->key[m->key_len] = '\0';
        m->state = BEFORE_EQ;
        /* fall through: the character after the key is looked at again */
    case BEFORE_EQ:
        if (c == '=')
            m->state = BEFORE_VALUE;
        else if (!IS_SPACE(c))
            goto fail;
        break;
    case BEFORE_VALUE:
        if (IS_SPACE(c))
            break;
        if (!IS_DIGIT(c))
            goto fail;
        m->value = 0;
        m->state = VALUE;
        /* fall through */
    case VALUE:
        if (IS_DIGIT(c)) {
            m->value = m->value * 10 + (c - '0');
        } else if (c == ';') {
            m->pairs++;
            ev = EV_PAIR;
            m->state = START;
        } else if (!IS_SPACE(c)) {
            goto fail;
        }
        break;
    case COMMENT:
        if (c == '\n')
            m->state = START;
        break;
    case ERROR:
    default:
        if (c == '\n')
            m->state = START;
        break;
    }
    return ev;
fail:
    m->state = ERROR;
    return EV_ERROR;
}

uint16_t machine_run(struct machine *m, const char *text, uint16_t *errors)
{
    *errors = 0;
    machine_reset(m);
    while (*text) {
        switch (machine_step(m, *text++)) {
        case EV_ERROR:
            ++*errors;
            break;
        case EV_PAIR:
        case EV_NONE:
            break;
        }
    }
    return m->pairs;
}
