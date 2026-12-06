typedef signed char int8_t;

typedef unsigned char uint8_t;

typedef int int16_t;

typedef unsigned int uint16_t;

typedef unsigned int size_t;

typedef int ptrdiff_t;

typedef long int32_t;

typedef unsigned long uint32_t;

typedef _Bool bool;

enum state { START, KEY, BEFORE_EQ, BEFORE_VALUE, VALUE, COMMENT, ERROR, STATE_COUNT };

typedef enum event { EV_NONE, EV_PAIR, EV_ERROR } event_t;

struct machine {
    enum state state;
    char key[(8 + 1)];
    uint8_t key_len;
    int16_t value;
    uint16_t line;
    uint16_t pairs;
};

static const char *const state_names[STATE_COUNT] = { [START] = "start", [KEY] = "key", [BEFORE_EQ] = "before =", [BEFORE_VALUE] = "before value", [VALUE] = "value", [COMMENT] = "comment", [ERROR] = "error" };

void machine_reset(struct machine *m) {
    ((*m) = ((struct machine){ .state = START, .line = 1 }));
}

const char *state_name(enum state s) {
    return ((s < STATE_COUNT) ? (state_names[s]) : "\077");
}

event_t machine_step(struct machine *m, char c) {
    event_t ev = EV_NONE;
    if ((c == '\n'))
        ((m->line)++);
    switch ((m->state)) {
        case START:
        if (((((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z'))) || (c == '_'))) {
            (((m->key)[0]) = c);
            ((m->key_len) = 1);
            ((m->state) = KEY);
        }
        else if ((c == '#')) {
            ((m->state) = COMMENT);
        }
        else if (((!((c == ' ') || (c == '\t'))) && (c != '\n'))) {
            ((m->state) = ERROR);
        }
        break;
        case KEY:
        if ((((((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z'))) || (c == '_')) || ((c >= '0') && (c <= '9')))) {
            if (((m->key_len) == 8))
                goto fail;
            (((m->key)[((m->key_len)++)]) = c);
            break;
        }
        (((m->key)[(m->key_len)]) = '\0');
        ((m->state) = BEFORE_EQ);
        case BEFORE_EQ:
        if ((c == '='))
            ((m->state) = BEFORE_VALUE);
        else if ((!((c == ' ') || (c == '\t'))))
            goto fail;
        break;
        case BEFORE_VALUE:
        if (((c == ' ') || (c == '\t')))
            break;
        if ((!((c >= '0') && (c <= '9'))))
            goto fail;
        ((m->value) = 0);
        ((m->state) = VALUE);
        case VALUE:
        if (((c >= '0') && (c <= '9'))) {
            ((m->value) = (((m->value) * 10) + (c - '0')));
        }
        else if ((c == ';')) {
            ((m->pairs)++);
            (ev = EV_PAIR);
            ((m->state) = START);
        }
        else if ((!((c == ' ') || (c == '\t')))) {
            goto fail;
        }
        break;
        case COMMENT:
        if ((c == '\n'))
            ((m->state) = START);
        break;
        case ERROR:
        default:
        if ((c == '\n'))
            ((m->state) = START);
        break;
    }
    return ev;
    fail:
    ((m->state) = ERROR);
    return EV_ERROR;
}

uint16_t machine_run(struct machine *m, const char *text, uint16_t *errors) {
    ((*errors) = 0);
    (machine_reset(m));
    while ((*text)) {
        switch ((machine_step(m, (*(text++))))) {
            case EV_ERROR:
            (++(*errors));
            break;
            case EV_PAIR:
            case EV_NONE:
            break;
        }
    }
    return (m->pairs);
}
